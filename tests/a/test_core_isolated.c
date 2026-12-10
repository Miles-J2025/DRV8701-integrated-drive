#include "vehicle_v17_contract.h"
#include "vehicle_control.h"
#include "bsp_motor.h"
#include "app_config.h"
#include "stm32f1xx_hal.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
uint32_t host_tick,host_primask;
#define tick host_tick
#define primask host_primask
 static uint8_t fault,held,inject,gesture,save_stop; static int16_t pwm[2]; static V17Config active;
void BspMotor_EmergencyStop(void){pwm[0]=pwm[1]=0;} void BspMotor_SetOutput(MotorId_t m,int16_t v){assert(primask); assert(!fault); pwm[m]=v; if(inject){fault=1;inject=0;}} void BspMotor_Stop(MotorId_t m){pwm[m]=0;}
uint8_t BspFault_ReadActive(void){return fault;} uint8_t FaultManager_InhibitMask(void){return fault;} uint8_t FaultManager_GetLatched(void){return fault;} uint8_t FaultManager_Clear(void){return !fault;}
uint8_t BspInput_GetHeld(void){return held;} void BspInput_InvalidateConfirmations(void){gesture=0;} uint8_t BspInput_TakeUnlockGesture(void){uint8_t x=gesture;gesture=0;return x;} uint8_t Communication_IsRadioReady(void){return 1;}
void V17_DataDefaults(V17Config *v){memset(v,0,sizeof *v);v->wheel[0]=(V17Wheel){0,0,1,1,0};v->wheel[1]=(V17Wheel){1,1,1,1,0};v->remote_limit=300;}
void V17_GetConfig(V17ConfigStatus *s){memset(s,0,sizeof *s);s->active=active;} V17Result V17_DataApply(const V17Config *v){active=*v;return V17_OK;} V17Result V17_DataSave(void){assert(!pwm[0]&&!pwm[1]);if(save_stop)V17_StopFromISR(V17_STOP_KEY);return V17_OK;} void V17_DataTick10ms(uint32_t now){(void)now;}
void V17_EncoderRawCounts(int32_t c[2]){c[0]=c[1]=0;} V17Result V17_EncoderCandidate(const int32_t a[2],const int32_t b[2],uint8_t n,uint8_t other,V17Wheel *w){(void)a;(void)b;(void)n;(void)other;(void)w;return V17_INVALID;}
static V17ControlStatus get(void){V17ControlStatus s;V17_GetControl(&s);return s;}
static V17Result req(V17Action a,int32_t v){return V17_Request(a,v,get().context);}
static void advance(unsigned n){while(n--){++tick;VehicleControl_SafetyTick1ms();if(tick%10==0)VehicleControl_Task10ms();}}
static void arm(void){assert(req(V17_ARM,1)==V17_OK);for(unsigned i=0;i<6;i++){VehicleControl_SetRemoteCommand(0,0);advance(40);}assert(get().mode==V17_REMOTE);}
static void move(void){VehicleControl_SetRemoteCommand(1000,0);advance(300);assert(pwm[0]==300&&pwm[1]==300);}
static void zero(void){assert(!pwm[0]&&!pwm[1]);}
int main(int argc,char **argv){assert(argc==2);V17_DataDefaults(&active);active.wheel_verified=3;VehicleControl_Init();zero();assert(get().mode==V17_STANDBY);
if(!strcmp(argv[1],"boot")){VehicleControl_SetRemoteCommand(1000,0);advance(100);zero();assert(get().mode==V17_STANDBY);}
else if(!strcmp(argv[1],"neutral")){assert(req(V17_ARM,1)==V17_OK);for(unsigned i=0;i<4;i++){VehicleControl_SetRemoteCommand(0,0);advance(40);}VehicleControl_InvalidFrame();for(unsigned i=0;i<4;i++){VehicleControl_SetRemoteCommand(0,0);advance(40);}assert(get().mode==V17_ARM_WAIT);zero();}
else if(!strcmp(argv[1],"mix")){arm();VehicleControl_SetRemoteCommand(1000,1000);advance(300);assert(pwm[0]==300&&pwm[1]==0);assert(req(V17_LIMIT,100)==V17_OK);assert(pwm[0]==100&&pwm[1]==0);assert(req(V17_LIMIT,200)==V17_NOT_CENTERED);}
else if(!strcmp(argv[1],"reverse")){arm();move();VehicleControl_SetRemoteCommand(-1000,0);advance(10);zero();advance(90);zero();advance(10);assert(pwm[0]<0&&pwm[1]<0);}
else if(!strcmp(argv[1],"link")){arm();move();VehicleControl_InvalidFrame();advance(200);zero();assert(get().stop_reasons&V17_STOP_LINK);}
else if(!strcmp(argv[1],"fault")){arm();inject=1;VehicleControl_SetRemoteCommand(1000,0);advance(10);zero();assert(get().stop_reasons&V17_STOP_DRIVER);}
else if(!strcmp(argv[1],"key")){arm();move();held=8;VehicleControl_SafetyTick1ms();zero();assert(get().stop_reasons&V17_STOP_KEY);}
else if(!strcmp(argv[1],"overrun")){arm();move();tick+=40;VehicleControl_SafetyTick1ms();zero();assert(get().stop_reasons&V17_STOP_OVERRUN);}
else if(!strcmp(argv[1],"stale")){uint32_t c=get().context;assert(req(V17_ENTER_MAINT,1)==V17_OK);assert(V17_Request(V17_CAL_BEGIN,1,c)==V17_STALE);zero();}
else if(!strcmp(argv[1],"save")){save_stop=1;assert(req(V17_SAVE,1)==V17_LOCKED_RESULT);zero();assert(get().mode==V17_LOCKED);}
else if(!strcmp(argv[1],"pulse")){assert(req(V17_CAL_BEGIN,1)==V17_OK);assert(req(V17_CAL_CONFIRM_SAFE,1)==V17_OK);if(APP_V17_ENABLE_CAL_PULSE){assert(req(V17_CAL_TEST,1)==V17_OK);advance(100);assert(pwm[0]==100&&!pwm[1]);advance(400);zero();assert(get().cal_step==V17_CAL_L_SETTLE);}else{assert(req(V17_CAL_TEST,1)==V17_REJECTED);advance(500);zero();}}
else {assert(0);}
assert(!primask);printf("PASS %s\n",argv[1]);return 0;}
