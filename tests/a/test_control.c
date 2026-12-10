/* Host execution of production A control, communication, input and fault code.
 * HAL, physical PWM and B's frozen interfaces are explicit test doubles.
 * No test is a Keil, Flash durability, RF timing or electrical bench test. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "main.h"
#include "vehicle_control.h"
#include "motor_control.h"
#include "bsp_input.h"
#include "bsp_fault.h"
#include "fault_manager.h"
#include "communication.h"
#include "nrf24l01.h"
#include "car_telemetry.h"

uint32_t host_primask,host_tick;
GPIO_TypeDef host_gpio={UINT32_MAX};
UART_HandleTypeDef huart1={USART1};
SPI_HandleTypeDef hspi2;
static V17ConfigStatus config;
static int16_t pwm[2];
static uint8_t fault_between_writes, nonzero_second, stop_on_save;
static int32_t raw_count[2];
static uint8_t *uart_byte;
static uint8_t radio_packet[4],radio_pending,reply[4];
static char uart_log[2048];
static size_t uart_used;
void HAL_UART_TxCpltCallback(UART_HandleTypeDef *);

void BspMotor_Init(void) { pwm[0]=pwm[1]=0; }
void BspMotor_SetOutput(MotorId_t i,int16_t v)
{
    assert(host_primask);
    assert(i<2 && v>=-500 && v<=500);
    pwm[i]=v;
    if(i==1 && v) nonzero_second=1;
    if(i==0 && fault_between_writes && v) {
        host_gpio.IDR&=~NFAULT2_Pin; fault_between_writes=0;
    }
}
void BspMotor_Stop(MotorId_t i) { pwm[i]=0; }
void BspMotor_StopAll(void) { pwm[0]=pwm[1]=0; }
void BspMotor_EmergencyStop(void) { BspMotor_StopAll(); }
int16_t BspMotor_GetOutput(MotorId_t i) { return pwm[i]; }
uint8_t BspFault_ReadActive(void)
{
    return (uint8_t)((host_gpio.IDR&NFAULT1_Pin?0:BSP_FAULT_MOTOR1) |
        (host_gpio.IDR&NFAULT2_Pin?0:BSP_FAULT_MOTOR2));
}
uint8_t BspBuzzer_Beep(uint16_t ms) { (void)ms; return 1; }
uint16_t BspBuzzer_RemainingMs(void) { return 0; }
void V17_DataDefaults(V17Config *v)
{
    memset(v,0,sizeof(*v));
    v->remote_limit=300;
    v->wheel[0].drive_polarity=v->wheel[1].drive_polarity=1;
    v->wheel[0].encoder_sign=v->wheel[1].encoder_sign=1;
    v->wheel[1].motor_id=v->wheel[1].encoder_id=1;
}
void V17_GetConfig(V17ConfigStatus *v) { *v=config; }
V17Result V17_DataApply(const V17Config *v)
{
    assert(host_primask);
    config.active=*v; ++config.generation; config.dirty=1; return V17_OK;
}
V17Result V17_DataSave(void)
{
    V17ControlStatus v;
    V17_GetControl(&v);
    assert(!host_primask && v.permit==V17_NONE && !pwm[0] && !pwm[1]);
    if(stop_on_save) {
        V17_StopFromISR(V17_STOP_KEY);
        VehicleControl_SetRemoteCommand(1000,0);
    }
    config.dirty=0; return V17_OK;
}
void V17_DataTick10ms(uint32_t now) { (void)now; }
void V17_GetEncoder(V17EncoderStatus *v) { memset(v,0,sizeof(*v)); }
void V17_GetPower(V17PowerStatus *v) { memset(v,0,sizeof(*v)); }
void V17_EncoderRawCounts(int32_t v[2]) { memcpy(v,raw_count,sizeof(raw_count)); }
V17Result V17_EncoderCandidate(const int32_t start[2],const int32_t end[2],
                              uint8_t turns,uint8_t other,V17Wheel *w)
{
    int32_t d[2]={end[0]-start[0],end[1]-start[1]},n;
    unsigned i=d[1]!=0;
    if(!turns || (!!d[0]+!!d[1])!=1 || i==other) return V17_INVALID;
    n=d[i]<0?-d[i]:d[i];
    w->encoder_id=(uint8_t)i; w->encoder_sign=d[i]<0?-1:1;
    w->cpr=(uint16_t)(n/turns); return w->cpr?V17_OK:V17_INVALID;
}
HAL_StatusTypeDef HAL_UART_Receive_IT(UART_HandleTypeDef *u,uint8_t *b,uint16_t n)
{ (void)u; assert(n==1); uart_byte=b; return HAL_OK; }
HAL_StatusTypeDef HAL_UART_Transmit_IT(UART_HandleTypeDef *u,uint8_t *b,uint16_t n)
{
    if(uart_used+n<sizeof(uart_log)) { memcpy(uart_log+uart_used,b,n); uart_used+=n; uart_log[uart_used]=0; }
    HAL_UART_TxCpltCallback(u);
    return HAL_OK;
}
HAL_StatusTypeDef Nrf24_Init(SPI_HandleTypeDef *s) { (void)s; return HAL_OK; }
uint8_t Nrf24_Receive(uint8_t *p,uint8_t n)
{
    if(!radio_pending) return 0;
    assert(n>=4); memcpy(p,radio_packet,4); radio_pending=0; return 4;
}
HAL_StatusTypeDef Nrf24_SendTelemetry(const uint8_t *p,uint8_t n)
{ assert(n==4); memcpy(reply,p,n); return HAL_OK; }

static V17ControlStatus state(void) { V17ControlStatus v; V17_GetControl(&v); return v; }
static V17Result request(V17Action a,int32_t v) { return V17_Request(a,v,state().context); }
static void zero(void) { V17ControlStatus v=state(); assert(!pwm[0]&&!pwm[1]&&!v.applied_lr[0]&&!v.applied_lr[1]); }
static void tick(unsigned n,uint8_t foreground,uint8_t keepalive)
{
    while(n--) {
        ++host_tick;
        BspInput_Service1ms(); VehicleControl_SafetyTick1ms();
        if(foreground && host_tick%10U==0) {
            FaultManager_Task10ms(); VehicleControl_Task10ms();
        }
        if(keepalive && host_tick%25U==0) VehicleControl_SetRemoteCommand(1000,0);
        assert(!host_primask);
    }
}
static void init(uint8_t verified)
{
    V17_DataDefaults(&config.active);
    config.active.wheel_verified=verified?3:0;
    BspInput_Init(); MotorControl_Init(); FaultManager_Init(); VehicleControl_Init(); Communication_Init();
}
static void center_frames(unsigned n)
{
    while(n--) { tick(25,1,0); VehicleControl_SetRemoteCommand(0,0); }
}
static void arm(void)
{
    center_frames(1);
    assert(state().mode==V17_REMOTE && state().permit==V17_REMOTE_DRIVE);
    zero();
}
static void drive(void)
{
    arm(); VehicleControl_SetRemoteCommand(1000,0); tick(320,1,1);
    assert(pwm[0]==300 && pwm[1]==300);
}
static void boot(void)
{
    init(1);
    tick(700,1,1); zero();
    assert(state().mode==V17_STANDBY);
    MotorControl_Run(MOTOR_1); MotorControl_CommandSigned(MOTOR_2,500);
    MotorControl_Task10ms(); zero();
}
static void boot_key(void)
{
    host_gpio.IDR&=~KEY4_Pin; init(1);
    assert(state().mode==V17_LOCKED && (state().stop_reasons&V17_STOP_KEY)); zero();
}
static void arm_reject(void)
{
    init(0); assert(request(V17_ARM,1)==V17_REJECTED);
    VehicleControl_InvalidFrame();
    VehicleControl_SetRemoteCommand(200,0); tick(50,1,0);
    assert(state().mode==V17_STANDBY); zero();
    center_frames(1); assert(state().mode==V17_REMOTE); zero();
    VehicleControl_SetRemoteCommand(1000,0); tick(320,1,1);
    assert(pwm[0]==300 && pwm[1]==300);
}
static void link(void)
{
    init(1); drive(); tick(500,1,0);
    assert(state().mode==V17_STANDBY && !state().stop_reasons); zero();
    tick(100,1,1); zero();
    center_frames(1); zero();
    VehicleControl_SetRemoteCommand(1000,0); tick(320,1,1);
    assert(state().mode==V17_REMOTE && pwm[0]==300 && pwm[1]==300);
}
static void key_overflow(void)
{
    unsigned i;
    init(1); drive();
    for(i=0;i<12;i++) {
        host_gpio.IDR&=~KEY1_Pin; tick(35,1,1);
        host_gpio.IDR|=KEY1_Pin; tick(35,1,1);
    }
    assert(state().mode==V17_REMOTE);
    host_gpio.IDR&=~(KEY1_Pin|KEY4_Pin); tick(30,1,1); zero();
    assert(state().mode==V17_LOCKED && (state().stop_reasons&V17_STOP_KEY));
}
static void fault_between(void)
{
    init(1); arm();
    fault_between_writes=1; nonzero_second=0;
    VehicleControl_SetRemoteCommand(1000,0); tick(10,1,0);
    zero(); assert(!nonzero_second);
    assert(state().stop_reasons&V17_STOP_DRIVER);
    FaultManager_OnInterrupt(NFAULT2_Pin); tick(10,1,0);
    assert(request(V17_FAULT_CLEAR,1)==V17_FAULT_ACTIVE);
    host_gpio.IDR|=NFAULT2_Pin; tick(10,1,0);
    assert(request(V17_FAULT_CLEAR,1)==V17_OK); assert(state().mode==V17_LOCKED);
    tick(200,1,1); zero();
}
static void limits(void)
{
    init(1); drive();
    assert(request(V17_LIMIT,150)==V17_OK);
    assert(pwm[0]==150 && pwm[1]==150);
    assert(request(V17_LIMIT,500)==V17_NOT_CENTERED);
    assert(request(V17_LIMIT,501)==V17_INVALID);
    assert(request(V17_LIMIT,-1)==V17_INVALID);
    assert(request(V17_LIMIT,0)==V17_OK); zero(); assert(state().mode==V17_STANDBY);
    assert(request(V17_ARM,1)==V17_REJECTED);
    tick(60,1,1); zero();
    center_frames(9);
    assert(request(V17_LIMIT,500)==V17_OK); zero();
    assert(state().mode==V17_STANDBY);
}
static int32_t abs32(int32_t x) { return x<0?-x:x; }
static void mix_test(void)
{
    int t,a; V17ControlStatus v;
    init(1); arm();
    for(t=-1000;t<=1000;t+=100) for(a=-1000;a<=1000;a+=100) {
        int32_t l=t+a,r=t-a,peak=1000;
        if(abs32(l)>peak) peak=abs32(l);
        if(abs32(r)>peak) peak=abs32(r);
        VehicleControl_SetRemoteCommand((int16_t)t,(int16_t)a);
        v=state(); assert(v.target_lr[0]==l*1000/peak*300/1000);
        assert(v.target_lr[1]==r*1000/peak*300/1000);
    }
}
static void reverse_test(void)
{
    init(1); drive();
    VehicleControl_SetRemoteCommand(-1000,0); tick(10,1,0); zero();
    VehicleControl_SetRemoteCommand(0,0); tick(30,1,0);
    VehicleControl_SetRemoteCommand(-1000,0); tick(60,1,0);
    assert(!pwm[0]&&!pwm[1]);
    tick(20,1,0); assert(pwm[0]<0&&pwm[1]<0);
}
static void overrun(void)
{
    init(1); drive(); tick(APP_V17_CONTROL_DEADLINE_MS+10,0,0);
    assert(state().mode==V17_REMOTE && !state().stop_reasons);
    tick(500,0,0); zero();
    assert(state().mode==V17_STANDBY && !state().stop_reasons);
    tick(100,1,1); zero();
}
static void calibration_case(uint8_t later)
{
    uint32_t old;
    init(0); assert(request(V17_ARM,1)==V17_REJECTED);
    assert(request(V17_CAL_BEGIN,1)==V17_OK);
    old=state().context;
    assert(request(V17_CAL_CONFIRM_SAFE,1)==V17_OK);
    assert(V17_Request(V17_CAL_TEST,1,old)==V17_STALE);
#if APP_V17_ENABLE_CAL_PULSE
    for(unsigned attempt=0;attempt<4;attempt++) {
        assert(request(V17_CAL_TEST,1)==V17_OK);
        tick(490,1,0);
        assert((pwm[0]!=0)+(pwm[1]!=0)==1);
        tick(10,0,0); zero(); /* deadline independent of foreground */
        tick(110,1,0);
        assert(request(V17_CAL_SETTLED,1)==V17_OK);
        if(attempt==0) {
            assert(request(V17_CAL_WHICH,V17_WHICH_RIGHT)==V17_OK);
            assert(state().candidate.wheel[0].motor_id==1);
        } else {
            assert(request(V17_CAL_WHICH,attempt==3?V17_WHICH_RIGHT:V17_WHICH_LEFT)==V17_OK);
            assert(request(V17_CAL_DIR,attempt==1?V17_DIR_REVERSE:V17_DIR_FORWARD)==V17_OK);
        }
        zero();
    }
    assert(state().cal_step==V17_CAL_REVIEW_MAP && state().cal_passed==3);
    assert(config.active.wheel_verified==0);
    assert(request(V17_CAL_ENC_SELECT,1)==V17_OK);
    assert(request(V17_CAL_ENC_START,5)==V17_OK);
    raw_count[1]=-6500;
    assert(request(V17_CAL_ENC_FINISH,1)==V17_OK);
    assert(request(V17_CAL_ENC_START,5)==V17_OK);
    raw_count[0]=5000;
    assert(request(V17_CAL_ENC_FINISH,1)==V17_OK);
    assert(request(V17_CAL_APPLY,1)==V17_OK);
    assert(config.active.wheel[0].motor_id==1 && config.active.wheel[0].drive_polarity==-1);
    assert(config.active.wheel[0].encoder_id==1 && config.active.wheel[0].cpr==1300);
    assert(config.active.encoder_verified==3 && config.active.wheel_verified==3);
    if(later) {
        assert(request(V17_CAL_CANCEL,1)==V17_OK);
        assert(state().mode==V17_MAINT && state().cal_step==V17_CAL_DONE && !state().stop_reasons);
        assert(config.dirty && config.active.wheel[0].cpr==1300); zero();
        VehicleControl_SetRemoteCommand(0,0); VehicleControl_SetRemoteCommand(1000,0);
        tick(50,1,0); zero();
        assert(request(V17_LEAVE_MAINT,1)==V17_OK);
        VehicleControl_SetRemoteCommand(1000,0); tick(50,1,0); zero();
        VehicleControl_SetRemoteCommand(0,0); zero();
        assert(state().mode==V17_REMOTE);
    } else {
        stop_on_save=1;
        assert(request(V17_SAVE,1)==V17_LOCKED_RESULT);
        assert(state().mode==V17_LOCKED); zero();
    }
#else
    (void)later;
    assert(request(V17_CAL_TEST,1)==V17_REJECTED);
    assert(state().cal_step==V17_CAL_L_READY);
    tick(600,1,1); zero();
    assert(request(V17_CAL_CANCEL,1)==V17_OK);
    assert(state().mode==V17_MAINT && state().cal_step==V17_CAL_ABORT && !state().stop_reasons);
#endif
}
static void calibration(void) { calibration_case(0); }
static void save_later(void) { calibration_case(1); }
static void cli_send(const char *s)
{
    for(;*s;s++) { *uart_byte=(uint8_t)*s; Communication_UartRxComplete(); }
    for(unsigned i=0;i<6;i++) Communication_Task10ms();
}
static void cli(void)
{
    init(1);
    cli_send("LIMIT 25\n"); assert(config.active.remote_limit==25);
    cli_send("LIMIT abc\nLIMIT 501\nLIMIT -1\nLIMIT 25x\nLIMIT 0  \n");
    assert(config.active.remote_limit==25);
    cli_send("999999999999999999999999999999999999999999999999999999999999999999LIMIT 0\n");
    assert(config.active.remote_limit==25);
    cli_send("DRIVE 1000 0\nM1 RUN\nM2 DUTY 500\nESTOP CLEAR\n"); zero();
    cli_send("LIMIT 500\n"); assert(config.active.remote_limit==500);
    cli_send("LIMIT 0\n"); assert(config.active.remote_limit==0);
    cli_send("ESTOP\n"); assert(state().mode==V17_LOCKED);
    cli_send("ESTOP CLEAR\n"); assert(state().mode==V17_LOCKED); zero();
}
static void packet(uint8_t t,uint8_t field)
{
    radio_packet[0]=0; radio_packet[1]=t; radio_packet[2]=field; radio_packet[3]=17;
    radio_pending=1; Communication_Task10ms();
}
static void radio(void)
{
    init(1);
    for(unsigned i=0;i<9;i++) { tick(25,1,0); packet(0,CAR_TELEM_WHEELS); }
    assert(state().mode==V17_REMOTE); zero();
    packet(5,0xFF); tick(100,1,0); packet(5,CAR_TELEM_WHEELS);
    assert(reply[0]==CAR_TELEM_WHEELS && reply[1]==17 && reply[2]>0 && reply[2]==reply[3]);
    for(unsigned i=0;i<21;i++) { tick(25,1,0); packet(6,CAR_TELEM_WHEELS); }
    assert(state().mode==V17_STANDBY && !state().stop_reasons); zero();
}
static void wrap(void)
{
    host_tick=UINT32_MAX-200U; init(1);
    arm(); assert(state().mode==V17_REMOTE);
    VehicleControl_SetRemoteCommand(1000,0); tick(550,1,0);
    assert(state().mode==V17_STANDBY && !state().stop_reasons); zero();
}
int main(int argc,char **argv)
{
    struct { const char *name; void (*run)(void); } cases[]={
        {"boot",boot},{"boot_key",boot_key},{"arm_reject",arm_reject},{"link",link},
        {"key_overflow",key_overflow},{"fault_between",fault_between},{"limits",limits},
        {"mix",mix_test},{"reverse",reverse_test},{"overrun",overrun},{"calibration",calibration},
        {"cli",cli},{"radio",radio},{"wrap",wrap},{"save_later",save_later}
    };
    assert(argc==2);
    for(unsigned i=0;i<sizeof(cases)/sizeof(cases[0]);i++) if(!strcmp(argv[1],cases[i].name)) {
        cases[i].run(); printf("PASS %s (pulse=%u)\n",argv[1],APP_V17_ENABLE_CAL_PULSE); return 0;
    }
    return 2;
}
