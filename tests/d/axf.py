"""Rev.2 checks on real linked vehicle AXF, with peripheral emulation.
Not a timing or physical safety certification. Requires debug symbols.
Missing fixture prerequisites are BLOCKED, never PASS.
"""
import argparse
import json
from pathlib import Path
import struct
import sys
ROOT=Path(__file__).resolve().parents[2]
sys.path.insert(0,str(ROOT/"车载电驱_v1.6.0_Keil5"/"tools"))
from test_panel import Board,A,B,C,T2,T3,T4,K1,K2,K3,K4,EC,SCRATCH,RETURN
from test_panel import Uc,UC_ARCH_ARM,UC_MODE_THUMB,UC_MODE_MCLASS,ELFFile

BOOT,STANDBY,ARM_WAIT,REMOTE,MAINT,CAL,LOCKED=range(7)
NONE,DRIVE,PULSE=range(3)
ARM,DISARM,LIMIT=range(3)
CAL_TEST,SAVE,FAULT_CLEAR,UNLOCK=7,17,19,20

class Blocked(Exception): pass
def check(condition, message):
    if not condition: raise AssertionError(message)

class V17Board(Board):
    # Same peripheral memory map as legacy harness; do not assume old s_panel layout.
    def __init__(self, axf, width, initial=0):
        self.uc=Uc(UC_ARCH_ARM,UC_MODE_THUMB|UC_MODE_MCLASS)
        self.time=initial
        self.sound_edges=[];self.serial=[];self.rf=[]
        self.width=width
        for addr,size in [(0x08000000,0x10000),(0x20000000,0x5000),(0x40000000,0x24000),(RETURN,0x1000)]:
            self.uc.mem_map(addr,size)
        self.uc.mem_write(0x08000000,b'\xff'*65536)
        with axf.open('rb') as stream:
            elf=ELFFile(stream)
            table=elf.get_section_by_name('.symtab')
            if table is None: raise Blocked("no ELF symbol table")
            self.symbol={s.name:s['st_value'] for s in table.iter_symbols()}
            for sec in elf.iter_sections():
                if sec['sh_type']=='SHT_PROGBITS' and sec['sh_flags']&2:
                    self.uc.mem_write(sec['sh_addr'],sec.data())
        required=('App_Init','App_Run','App_1msTick','V17_Request','V17_GetControl',
                  'V17_DataDefaults','V17_DataApply','V17_GetConfig','uwTick','htim2','htim3','htim4')
        missing=[s for s in required if s not in self.symbol]
        if missing: raise Blocked("missing v1.7 symbols: "+", ".join(missing))
        for name,dev in [('htim2',T2),('htim3',T3),('htim4',T4)]:
            self.word(self.symbol[name],dev)
        self.word(T2+0x2c,999)
        for port in (A,B,C):
            self.word(port+8,0xffff);self.word(port+12,0xffff)
        for name in ('HAL_TIM_Encoder_Start','HAL_TIM_PWM_Start','HAL_UART_Receive_IT',
                     'HAL_UART_Transmit_IT','Oled_Init','Oled_Update','Nrf24_Init',
                     'Nrf24_SendTelemetry','HAL_FLASH_Unlock','HAL_FLASH_Lock'):
            if name in self.symbol:self.hook(name,lambda *_:0)
        for name,fn in [('HAL_I2C_IsDeviceReady',lambda *_:1),('HAL_GPIO_WritePin',self.gpio_write),
                        ('Nrf24_Receive',self.receive),('Communication_SendText',self.text),
                        ('HAL_FLASHEx_Erase',self.erase),('HAL_FLASH_Program',self.program)]:
            if name in self.symbol:self.hook(name,fn)
        self.word(self.symbol['uwTick'],self.time)
        if 'BspBuzzer_Init' in self.symbol:self.call('BspBuzzer_Init')
        self.call('App_Init')
        self.run(300)
        self.snap() # reject wrong ABI before using context

    def snap(self):
        self.call('V17_GetControl',SCRATCH)
        data=bytes(self.uc.mem_read(SCRATCH,80))
        if self.width==4:
            mode,permit=struct.unpack_from('<II',data)
            off=8
        else:
            mode,permit=data[:2]
            off=4
        reasons,epoch,ctx,rxage,driveage,sample=struct.unpack_from('<6I',data,off)
        target=struct.unpack_from('<2h',data,off+30)
        applied=struct.unpack_from('<2h',data,off+34)
        if mode>LOCKED or permit>PULSE or any(abs(x)>1000 for x in target+applied):
            raise Blocked("control snapshot ABI mismatch")
        return dict(mode=mode,permit=permit,reasons=reasons,epoch=epoch,context=ctx,
                    rxage=rxage,driveage=driveage,sample=sample,target=target,applied=applied,
                    pwm=self.pwm())

    def pwm(self): return (self.word(T2+0x34),self.word(T2+0x38))
    def request(self,action,value=1,context=None):
        return self.call('V17_Request',action,value,self.snap()['context'] if context is None else context)
    def packet(self,s=0,t=0,field=0,token=0):
        self.rf.append(bytes([s,t,field,token]));self.run(10)
    def zero(self):
        s=self.snap()
        check(s['pwm']==(0,0) and s['applied']==(0,0),"output not zero: "+str(s))
    def stopped(self):
        self.zero()
        check(self.snap()['permit']==NONE,"permit remains active")
    def verified(self):
        # Test-only fixture seeds a known-good config, not a production bypass.
        self.call('V17_DataDefaults',SCRATCH)
        raw=bytearray(self.uc.mem_read(SCRATCH,16))
        struct.pack_into('<H',raw,12,300)
        raw[14]=3;raw[15]=0
        self.uc.mem_write(SCRATCH,bytes(raw))
        if self.call('V17_DataApply',SCRATCH)!=0:
            raise Blocked("cannot seed verified mapping via real data API")
        self.call('V17_GetConfig',SCRATCH)
        if self.uc.mem_read(SCRATCH+14,1)[0]!=3:
            raise Blocked("verified mapping fixture not applied")

    def arm(self):
        self.verified()
        for _ in range(15):self.packet();self.run(10)
        if self.request(ARM)!=0:
            raise Blocked("ARM fixture rejected with neutral/link/config setup: "+str(self.snap()))
        for _ in range(16):self.packet();self.run(10)
        check(self.snap()['mode']==REMOTE and self.snap()['permit']==DRIVE,"no REMOTE after stable neutral")
        self.zero()
    def drive(self):
        self.arm()
        for _ in range(40):self.packet(t=5)
        check(all(x>0 for x in self.pwm()),"fixture has no actual motor output")
    def keep(self,n,s=0,t=5):
        for _ in range(n):self.packet(s=s,t=t)

def s01(b):
    for _ in range(40):b.packet(t=5);b.stopped()
    for _ in range(30):b.packet();b.stopped()
    for _ in range(10):b.packet(t=5);b.stopped()

def s03(b): b.arm();b.keep(20,t=0);b.zero();check(b.snap()['permit']==DRIVE,"neutral revoked ARM")

def s04(b):
    b.drive()
    for key in (K1,K2,K1,K2):
        b.press(key);b.packet(t=5)
        check(b.snap()['permit']==DRIVE and b.snap()['target']==(300,300),"browse changed control")

def s05(b):
    b.drive()
    b.turn(detents=30,foreground=False)
    b.press(K4,foreground=False)
    b.stopped()
    check(b.snap()['reasons']&1,"KEY4 reason not latched (queue pressure)")
    b.keep(10);b.stopped()

def s06(b):
    b.drive()
    b.pin(B,3,False)
    b.call('App_FaultInputChanged',1<<3)
    b.stopped()
    b.keep(10);b.stopped()
    check(b.snap()['reasons']&4,"driver fault reason not latched")

def s07(b):
    b.drive();b.run(520);b.stopped()
    check(b.snap()['mode']==LOCKED,"timeout not locked")
    b.keep(20);b.stopped()
    b.keep(20,t=0);b.stopped()
    b.keep(20);b.stopped()

def s10(b):
    b.drive();check(b.request(DISARM)==0,"DISARM rejected")
    b.stopped();b.keep(20);b.stopped()

def s11(b):
    b.drive();check(b.request(LIMIT,150)==0,"limit decrease rejected")
    b.packet(t=5)
    s=b.snap()
    check(max(map(abs,s['target']+s['applied']))<=150,"new limit exceeded: "+str(s))
    check(max(s['pwm'])<=150,"physical compare exceeds 15% on ARR=999")

def s12(b):
    b.drive();check(b.request(LIMIT,500)!=0,"accepted increase while driving")
    b.packet(t=5);check(b.snap()['target']==(300,300),"limit changed despite rejected request")

def s13(b):
    b.drive();check(b.request(LIMIT,0)==0,"limit zero rejected")
    b.stopped();b.keep(10);b.stopped()
    b.keep(20,t=0);b.request(LIMIT,300);b.keep(20);b.stopped()

def s14(b):
    for v in (-1,501,2147483647,-2147483648):
        check(b.request(LIMIT,v)!=0,"invalid limit accepted: "+str(v))
        b.stopped()

def s15(b):
    b.arm()
    for a in (0,1,3,5,17,19,21):
        for c in (0,1,3,5,17,19,21):
            b.packet(s=a,t=c)
            # Frozen protocol's signed axis convention, under default mapping.
            dec=lambda x:x*200 if x<=5 else -(x-16)*200
            l,r=dec(c)+dec(a),dec(c)-dec(a)
            peak=max(abs(l),abs(r),1000)
            expected=tuple(int(int(v*1000/peak)*300/1000) for v in (l,r))
            check(b.snap()['target']==expected,"mix mismatch: "+str(b.snap()))
            check(max(map(abs,b.snap()['applied']))<=300,"applied cap exceeded")

def s27(b):
    b.drive()
    for _ in range(60):b.packet(s=255,t=255,field=0xd0,token=9)
    b.stopped();check(b.snap()['mode']==LOCKED,"invalid axis traffic refreshed driving age")

def s29(b):
    b.arm()
    for field in (0,0xd0,0xd1,0xd2,0xd3,0xd4,0xee):
        b.packet(s=0,t=5,field=field,token=0xff)
        check(b.snap()['target']==(300,300),"telemetry field changed valid drive interpretation")
    # Request-token and response parsing require handset AXF/driver trace.

def s30(b):
    # Board starts just before wrap, then initializes and exercises real timeout path.
    s07(b)

def s31(b):
    b.drive();old=b.snap()['context']
    b.press(K4);b.stopped()
    check(b.snap()['context']!=old,"stop did not invalidate confirmation context")
    check(b.request(UNLOCK,1,old)!=0,"stale context unlocked stop")
    b.stopped()

def s32(b):
    b.verified()
    check(b.request(CAL_TEST)!=0,"forged calibration request accepted")
    for command in ('M1 RUN','M2 RUN','M1 DUTY 300','M2 REV','DRIVE 1000 0'):
        if 's_uart_rx_byte' not in b.symbol:raise Blocked("UART injection symbol absent")
        b.command(command);b.run(100);b.stopped()

CASES={f.__name__.upper():f for f in (s01,s03,s04,s05,s06,s07,s10,s11,s12,s13,s14,s15,s27,s29,s30,s31,s32)}
def main():
    p=argparse.ArgumentParser()
    p.add_argument("axf",type=Path)
    p.add_argument("--enum-width",type=int,choices=(1,4),required=True)
    p.add_argument("--case",choices=sorted(CASES))
    args=p.parse_args()
    results=[]
    for name,fn in CASES.items():
        if args.case and args.case!=name:continue
        b=None
        try:
            b=V17Board(args.axf,args.enum_width,initial=0xffffffff-1500 if name=="S30" else 0)
            fn(b)
            row=dict(id=name,result="PASS_SUBCHECK",snapshot=b.snap())
        except Blocked as exc:row=dict(id=name,result="BLOCKED",detail=str(exc))
        except Exception as exc:row=dict(id=name,result="FAIL",detail=repr(exc))
        results.append(row)
        print(json.dumps(row,ensure_ascii=False),flush=True)
    return int(any(r['result']!="PASS_SUBCHECK" for r in results))
if __name__=="__main__":sys.exit(main())
