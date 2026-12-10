#define _GNU_SOURCE
#include "main.h"
#include "parameters.h"
#include "power_monitor.h"
#include "bsp_encoder.h"
#include "vehicle_v17_contract.h"
#include <assert.h>
#include <limits.h>
#include <setjmp.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>

#define A 0x0800F800UL
#define B 0x0800FC00UL
#define SIZE_REG 0x1FFFF7E0UL
static uint32_t tick,irq;
static int op,cut=-1,after,hard,flash_open;
static jmp_buf power_loss;
static uint16_t regs[16];
static int bus_fail,reads;
TIM_HandleTypeDef htim3,htim4;
I2C_HandleTypeDef hi2c2={HAL_I2C_STATE_READY,0};
uint32_t HAL_GetTick(void){return tick;}
uint32_t __get_PRIMASK(void){return irq;}
void __disable_irq(void){irq=1;}
void __set_PRIMASK(uint32_t x){irq=x;}
void Error_Handler(void){assert(0);}
HAL_StatusTypeDef HAL_TIM_Encoder_Start(TIM_HandleTypeDef *h,uint32_t ch){(void)h;(void)ch;return HAL_OK;}
HAL_StatusTypeDef HAL_FLASH_Unlock(void){flash_open=1;return HAL_OK;}
HAL_StatusTypeDef HAL_FLASH_Lock(void){flash_open=0;return HAL_OK;}
static int fail(int when){
    if(op==cut && after==when){if(hard)longjmp(power_loss,1);return 1;}return 0;
}
HAL_StatusTypeDef HAL_FLASHEx_Erase(FLASH_EraseInitTypeDef *e,uint32_t *err){
    assert(flash_open && e->NbPages==1 && (e->PageAddress==A||e->PageAddress==B));
    (void)err;
    if(fail(0))return HAL_ERROR;
    memset((void *)(uintptr_t)e->PageAddress,255,1024);
    if(fail(1))return HAL_ERROR;
    ++op;return HAL_OK;
}
HAL_StatusTypeDef HAL_FLASH_Program(uint32_t type,uint32_t address,uint64_t value){
    uint16_t *p=(uint16_t *)(uintptr_t)address;
    assert(flash_open && type==FLASH_TYPEPROGRAM_HALFWORD && !(address&1U));
    assert((address>=A&&address<A+28)||(address>=B&&address<B+28));
    if(fail(0))return HAL_ERROR;
    assert((*p & (uint16_t)value)==(uint16_t)value);*p=(uint16_t)value;
    if(fail(1))return HAL_ERROR;
    ++op;return HAL_OK;
}
unsigned HAL_I2C_GetState(I2C_HandleTypeDef *h){return h->state;}
HAL_StatusTypeDef HAL_I2C_Mem_Write(I2C_HandleTypeDef *h,uint16_t addr,uint16_t reg,uint16_t as,uint8_t *d,uint16_t n,uint32_t timeout){
    (void)h;(void)as;assert(addr==0x80 && reg==0 && n==2 && timeout==2);
    if(bus_fail)return HAL_ERROR;
    regs[reg]=(uint16_t)(d[0]<<8|d[1]);return HAL_OK;
}
HAL_StatusTypeDef HAL_I2C_Mem_Read(I2C_HandleTypeDef *h,uint16_t addr,uint16_t reg,uint16_t as,uint8_t *d,uint16_t n,uint32_t timeout){
    (void)h;(void)as;assert(addr==0x80 && reg<16 && n==2 && timeout==2);
    ++reads;if(bus_fail)return HAL_ERROR;
    d[0]=(uint8_t)(regs[reg]>>8);d[1]=(uint8_t)regs[reg];return HAL_OK;
}
static V17ConfigStatus config(void){V17ConfigStatus s;V17_GetConfig(&s);return s;}
static V17EncoderStatus encoder(void){V17EncoderStatus s;V17_GetEncoder(&s);return s;}
static V17PowerStatus power(void){V17PowerStatus s;V17_GetPower(&s);return s;}
static void fresh(void){
    memset((void *)(uintptr_t)A,255,2048);
    *(uint16_t *)(uintptr_t)SIZE_REG=64;
    cut=-1;op=0;hard=0;flash_open=0;tick=0;
    BspEncoder_Init();Parameters_Init();PowerMonitor_Init();
}
static uint16_t crc_legacy(uint16_t seq,uint16_t tag){
    uint32_t bits=((uint32_t)seq<<16)|tag;
    uint16_t crc=0xFFFF;unsigned i;
    for(i=0;i<32;++i){uint32_t f=(bits>>31)^(crc>>15);crc=(uint16_t)(crc<<1);if(f)crc^=0x1021;bits<<=1;}
    return crc;
}
static void legacy(uint32_t page,uint16_t seq,uint16_t setting){
    uint16_t *p=(uint16_t *)(uintptr_t)page;
    p[0]=seq;p[1]=(uint16_t)(0xD170U+setting);p[2]=crc_legacy(p[0],p[1]);p[3]=0x5744;
}
static void test_config(void){
    V17Config p;
    V17ConfigStatus s;
    fresh();s=config();assert(s.active.remote_limit==300 && !s.storage_valid && !s.active.wheel_verified);
    p=s.active;p.remote_limit=501;assert(V17_DataApply(&p)==V17_INVALID && config().generation==0);
    p=s.active;p.wheel[0].encoder_id=p.wheel[1].encoder_id;assert(V17_DataApply(&p)==V17_INVALID);
    p=s.active;p.wheel[0].motor_id=p.wheel[1].motor_id;assert(V17_DataApply(&p)==V17_INVALID);
    p=s.active;p.wheel[0].drive_polarity=0;assert(V17_DataApply(&p)==V17_INVALID);
    p=s.active;p.encoder_verified=1;assert(V17_DataApply(&p)==V17_INVALID);
    p=s.active;p.wheel_verified=4;assert(V17_DataApply(&p)==V17_INVALID);
    p=s.active;p.remote_limit=0;assert(V17_DataApply(&p)==V17_OK && config().dirty);
    p.remote_limit=500;assert(V17_DataApply(&p)==V17_OK && config().generation==2);
    assert(V17_DataSave()==V17_OK && !config().dirty && config().storage_valid);
    p.remote_limit=25;assert(V17_DataApply(&p)==V17_OK);
    Parameters_Init();assert(config().active.remote_limit==500);
    *(uint16_t *)(uintptr_t)SIZE_REG=32;Parameters_Init();assert(!config().storage_valid);
    assert(V17_DataSave()==V17_IO_ERROR);
    *(uint16_t *)(uintptr_t)SIZE_REG=256;Parameters_Init();assert(!config().storage_valid);
    assert(V17_DataSave()==V17_IO_ERROR);
    assert(Parameters_Save()==HAL_ERROR && Parameters_SaveWheelMask(0)==HAL_ERROR);
    puts("S14/S24 configuration validation, generation, unsaved reboot, capacity guard: PASS");
}
static void test_flash(void){
    V17Config p;
    uint8_t saved[2048];
    unsigned i,j,k;
    fresh();legacy(A,65535,3);Parameters_Init();
    assert(config().active.wheel[0].drive_polarity==-1 && config().active.wheel[1].drive_polarity==-1);
    assert(!config().active.wheel_verified && !config().active.encoder_verified && config().dirty);
    assert(V17_DataSave()==V17_OK);Parameters_Init();
    assert(config().storage_valid && !config().dirty && config().active.wheel[0].drive_polarity==-1);
    assert(((uint16_t *)(uintptr_t)B)[3]==0);
    p=config().active;p.remote_limit=100;assert(V17_DataApply(&p)==V17_OK && V17_DataSave()==V17_OK);
    memcpy(saved,(void *)(uintptr_t)A,2048);
    for(i=0;i<15;++i)for(j=0;j<2;++j)for(k=0;k<2;++k){
        memcpy((void *)(uintptr_t)A,saved,2048);Parameters_Init();
        p=config().active;p.remote_limit=200;assert(V17_DataApply(&p)==V17_OK);
        op=0;cut=(int)i;after=(int)j;hard=(int)k;
        if(setjmp(power_loss)==0){
            V17Result result=V17_DataSave();
            if(i==14&&j==1)assert(result==V17_OK);
            else assert(result==V17_IO_ERROR && config().dirty && config().active.remote_limit==200);
        }
        flash_open=0;hard=0;cut=-1;Parameters_Init();
        assert(config().storage_valid);
        assert(config().active.remote_limit==((i==14&&j==1)?200:100));
    }
    for(i=0;i<14;++i)for(j=0;j<16;++j){
        memcpy((void *)(uintptr_t)A,saved,2048);
        ((uint16_t *)(uintptr_t)A)[i]^=(uint16_t)(1U<<j);
        Parameters_Init();assert(config().active.remote_limit==300 && config().storage_valid);
    }
    puts("S24: 60 cut/failure injections, 224 single-bit corruptions, legacy migration and sequence rollover: PASS");
}
static void step(int a,int b,unsigned ms){
    htim3.counter=(uint16_t)(htim3.counter+a);
    htim4.counter=(uint16_t)(htim4.counter+b);
    tick+=ms;BspEncoder_Service1ms();V17_DataTick10ms(tick);
}
static void test_encoder(void){
    V17Config p;V17Wheel w={0,0,1,1,0};
    int32_t start[2]={INT32_MAX-2,0},end[2]={INT32_MIN+2,0};
    int32_t raw[2];unsigned i;EncoderSample_t delta;
    fresh();assert(V17_EncoderCandidate(start,end,1,255,&w)==V17_OK && w.cpr==5 && w.encoder_sign==1);
    end[1]=1;assert(V17_EncoderCandidate(start,end,1,255,&w)==V17_INVALID);
    end[1]=0;assert(V17_EncoderCandidate(start,end,1,0,&w)==V17_INVALID);
    assert(V17_EncoderCandidate(start,end,0,255,&w)==V17_INVALID);
    assert(V17_EncoderCandidate(start,end,11,255,&w)==V17_INVALID);
    assert(V17_EncoderCandidate(start,start,1,255,&w)==V17_INVALID);
    start[0]=end[0]=0;end[1]=-6500;
    assert(V17_EncoderCandidate(start,end,5,255,&w)==V17_OK && w.encoder_id==1 && w.encoder_sign==-1 && w.cpr==1300);
    end[1]=65536;assert(V17_EncoderCandidate(start,end,1,255,&w)==V17_INVALID);
    end[1]=65535;assert(V17_EncoderCandidate(start,end,1,255,&w)==V17_OK && w.cpr==65535);
    end[1]=INT32_MIN;assert(V17_EncoderCandidate(start,end,1,255,&w)==V17_INVALID);
    p=config().active;p.wheel[0].encoder_id=1;p.wheel[1].encoder_id=0;
    p.wheel[0].encoder_sign=-1;p.wheel[0].cpr=p.wheel[1].cpr=1300;p.encoder_verified=3;
    assert(V17_DataApply(&p)==V17_OK);
    V17_DataTick10ms(tick);assert(!encoder().rpm_valid);
    for(i=0;i<10;++i)step(26,-26,10);
    assert(encoder().rpm_valid==3 && encoder().rpm[0]==120 && encoder().rpm[1]==120);
    V17_EncoderRawCounts(raw);assert(raw[0]==260&&raw[1]==-260);
    V17_EncoderRawCounts(raw);assert(raw[0]==260&&raw[1]==-260);
    irq=1;V17_EncoderRawCounts(raw);assert(irq==1);irq=0;
    BspEncoder_Read(MOTOR_1,&delta);assert(delta.delta==260);
    assert(BspEncoder_GetCount((MotorId_t)-1)==0);
    for(i=0;i<10;++i)step(-26,26,10);
    assert(encoder().rpm[0]==-120 && encoder().rpm[1]==-120);
    for(i=0;i<10;++i)step(0,0,10);
    assert(encoder().rpm_valid==3 && encoder().rpm[0]==0);
    tick+=201;assert(!encoder().rpm_valid);
    p.wheel[0].cpr=0;p.encoder_verified=2;assert(V17_DataApply(&p)==V17_OK);
    tick=UINT32_MAX-49;V17_DataTick10ms(tick);
    for(i=0;i<10;++i)step(26,-26,10);
    assert(encoder().rpm_valid==2 && encoder().rpm[1]==120);
    for(i=0;i<5;++i){step(13,-13,5);step(39,-39,15);}
    assert(encoder().rpm_valid==2 && encoder().rpm[1]==120);
    step(26,-26,51);assert(!encoder().rpm_valid);
    fresh();p=config().active;p.wheel[0].cpr=p.wheel[1].cpr=1300;p.encoder_verified=3;
    assert(V17_DataApply(&p)==V17_OK);
    for(i=0;i<65538;++i){htim3.counter=(uint16_t)(htim3.counter+32767U);BspEncoder_Service1ms();}
    V17_EncoderRawCounts(raw);assert(raw[0]==INT32_MAX-1);
    V17_DataTick10ms(tick);
    for(i=0;i<10;++i)step(26,0,10);
    assert(encoder().rpm_valid==3 && encoder().rpm[0]==120 && encoder().count[0]<0);
    puts("S22/S23/S25 cross-map, candidate bounds, signed RPM, warmup, stale, irregular intervals, 16/32-bit counter and tick wrap: PASS");
}
static void sweep(void){
    unsigned i;
    PowerMonitor_Task100ms();
    for(i=0;i<4;++i){int before=reads;tick+=10;V17_DataTick10ms(tick);assert(reads-before<=2);}
}
static void test_power(void){
    V17PowerStatus s;
    fresh();memset(regs,0,sizeof(regs));bus_fail=0;reads=0;
    regs[15]=1;regs[1]=8*20;regs[2]=8*625;
    regs[3]=(uint16_t)(8192-10)*8U;regs[4]=8*1500;
    regs[5]=8*30;regs[6]=8*1500;
    sweep();sweep();s=power();
    assert(s.valid==7 && !s.calibrated && s.mv[0]==5000 && s.ma[0]==80 && s.mw[0]==400);
    assert(s.ma[1]==-40 && s.mw[1]==-480 && s.mw[2]==1440);
    regs[4]=8*3300;sweep();assert(power().valid==5);
    regs[4]=8*1500;regs[15]=0;tick+=301;sweep();assert(!power().valid);
    regs[15]=1;sweep();assert(power().valid==7);
    bus_fail=1;sweep();assert(!power().valid);
    bus_fail=0;sweep();sweep();assert(power().valid==7);
    hi2c2.busy=1;sweep();assert(!power().valid);hi2c2.busy=0;
    puts("S26 signed rail power, per-rail range, readiness, stale, disconnect, recovery: PASS");
}
int main(void){
    assert(mmap((void *)0x0800F000,4096,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS|MAP_FIXED_NOREPLACE,-1,0)!=(void *)-1);
    assert(mmap((void *)0x1FFFF000,4096,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS|MAP_FIXED_NOREPLACE,-1,0)!=(void *)-1);
    test_config();test_flash();test_encoder();test_power();
    puts("B HOST TESTS PASS");return 0;
}
