#define _GNU_SOURCE
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include "stm32f1xx_hal.h"
#include "adc.h"
#include "Menu.h"
#include "Dashboard.h"
#include "vehicle_control.h"
#include "parameters.h"
#include "bsp_motor.h"
#include "bsp_input.h"
#include "app_config.h"
#define CHECK(x) do {if(!(x)){fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#x);return 1;}}while(0)
#define REQUIRE(x) do {if(!(x)){fprintf(stderr,"fixture failure line %d: %s\n",__LINE__,#x);exit(2);}}while(0)
#define A 0x0800F800UL
#define B 0x0800FC00UL
#define SIZE_REG 0x1FFFF7E0UL
ADC_HandleTypeDef hadc1;
uint8_t NRF24L01_TxPacket[4],NRF24L01_RxPacket[4];
static uint32_t now,irq;
static uint16_t *dma;
static int cal_fail,dma_fail,sends,neutral,nonneutral,flash_open,op,cut=-1;
static uint8_t held,fault,unlock,inject_between;
static int16_t pwm[2];
static int32_t count[2];
static int bridge=1;
uint32_t HAL_GetTick(void){return now;}
void HAL_Delay(uint32_t ms){(void)ms;}
uint32_t __get_PRIMASK(void){return irq;}
void __disable_irq(void){irq=1;}
void __set_PRIMASK(uint32_t v){irq=v;}
int HAL_ADCEx_Calibration_Start(ADC_HandleTypeDef *a){(void)a;return cal_fail;}
int HAL_ADC_Start_DMA(ADC_HandleTypeDef *a,uint32_t *p,uint32_t n){(void)a;REQUIRE(n==2);dma=(uint16_t *)(void *)p;return dma_fail;}
int HAL_ADC_Stop_DMA(ADC_HandleTypeDef *a){(void)a;return 0;}
uint8_t Key_GetNum(void){return 0;}
uint8_t NRF24L01_Receive(void){return 0;}
uint8_t NRF24L01_Send(void){++sends;if(!NRF24L01_TxPacket[0]&&!NRF24L01_TxPacket[1])++neutral;else ++nonneutral;if(bridge)VehicleControl_SetJoystickPacket(NRF24L01_TxPacket,4);return 1;}
void OLED_UpdateArea(uint8_t x,uint8_t y,uint8_t w,uint8_t h){(void)x;(void)y;(void)w;(void)h;}
void Dashboard_Draw(uint8_t page,int8_t t,int8_t s,uint8_t a,const CarReadings *c,uint32_t n){(void)page;(void)t;(void)s;(void)a;(void)c;(void)n;}
void HAL_ADC_ConvCpltCallback(ADC_HandleTypeDef *);
uint8_t BspInput_GetHeld(void){return held;}
void BspInput_InvalidateConfirmations(void){unlock=0;}
uint8_t BspInput_TakeUnlockGesture(void){uint8_t v=unlock;unlock=0;return v;}
uint8_t BspFault_ReadActive(void){return fault;}
uint8_t FaultManager_InhibitMask(void){return fault;}
uint8_t FaultManager_GetLatched(void){return fault;}
uint8_t FaultManager_Clear(void){return !fault;}
uint8_t Communication_IsRadioReady(void){return 1;}
void BspMotor_EmergencyStop(void){pwm[0]=pwm[1]=0;}
void BspMotor_Stop(MotorId_t id){pwm[id]=0;}
void BspMotor_SetOutput(MotorId_t id,int16_t v){pwm[id]=v;if(id==MOTOR_1&&inject_between){fault=1;inject_between=0;}}
int32_t BspEncoder_GetCount(MotorId_t id){return count[id];}
void PowerMonitor_Service10ms(void){} /* Only hardware-side power service stub in this joint test. */
HAL_StatusTypeDef HAL_FLASH_Unlock(void){flash_open=1;return HAL_OK;}
HAL_StatusTypeDef HAL_FLASH_Lock(void){flash_open=0;return HAL_OK;}
HAL_StatusTypeDef HAL_FLASHEx_Erase(FLASH_EraseInitTypeDef *e,uint32_t *err){(void)err;REQUIRE(flash_open&&e->NbPages==1&&(e->PageAddress==A||e->PageAddress==B));REQUIRE(!pwm[0]&&!pwm[1]);if(op++==cut)return HAL_ERROR;memset((void *)(uintptr_t)e->PageAddress,255,1024);return HAL_OK;}
HAL_StatusTypeDef HAL_FLASH_Program(uint32_t type,uint32_t addr,uint64_t v){uint16_t *p=(uint16_t *)(uintptr_t)addr;REQUIRE(flash_open&&type==FLASH_TYPEPROGRAM_HALFWORD&&!pwm[0]&&!pwm[1]);REQUIRE((addr>=A&&addr<A+28)||(addr>=B&&addr<B+28));if(op++==cut)return HAL_ERROR;REQUIRE((*p&(uint16_t)v)==(uint16_t)v);*p=(uint16_t)v;return HAL_OK;}
static V17ControlStatus snap(void){V17ControlStatus s;V17_GetControl(&s);return s;}
static V17ConfigStatus cfg(void){V17ConfigStatus c;V17_GetConfig(&c);return c;}
static V17Result req(V17Action a,int32_t v){return V17_Request(a,v,snap().context);}
static void run(unsigned ms){for(unsigned i=0;i<ms;i++){++now;VehicleControl_SafetyTick1ms();if(now%10==0)VehicleControl_Task10ms();}}
static void frame(uint8_t steer,uint8_t throttle){uint8_t f[4]={steer,throttle,0,0};REQUIRE(VehicleControl_SetJoystickPacket(f,4));}
static void arm(void){REQUIRE(req(V17_ARM,1)==V17_OK);for(unsigned i=0;i<10;i++){frame(0,0);run(25);}REQUIRE(snap().permit==V17_REMOTE_DRIVE);}
static void drive(void){arm();for(unsigned i=0;i<14;i++){frame(0,5);run(25);}REQUIRE(pwm[0]==300&&pwm[1]==300);}
static void init(int verified){
    REQUIRE(mmap((void *)0x0800f000,4096,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS|MAP_FIXED_NOREPLACE,-1,0)!=(void *)-1);
    REQUIRE(mmap((void *)0x1ffff000,4096,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS|MAP_FIXED_NOREPLACE,-1,0)!=(void *)-1);
    memset((void *)A,255,2048);*(uint16_t *)(uintptr_t)SIZE_REG=64;Parameters_Init();
    if(verified){V17Config c=cfg().active;c.wheel_verified=3;REQUIRE(V17_DataApply(&c)==V17_OK);}
    VehicleControl_Init();
}
static int adc_case(const char *mode){
    init(1);cal_fail=!strcmp(mode,"cal_fail");dma_fail=!strcmp(mode,"dma_fail");int recovery=!strcmp(mode,"recover"),valid=!strcmp(mode,"valid");
    REQUIRE(req(V17_ARM,1)==V17_OK);Handset_Init();
    for(unsigned i=0;i<12;i++){
        if((recovery&&i>=10)||valid){REQUIRE(dma);dma[0]=2000;dma[1]=0;HAL_ADC_ConvCpltCallback(&hadc1);}
        Handset_Task();run(25);
    }
    V17ControlStatus s=snap();printf("%s sends=%d neutral=%d nonneutral=%d mode=%d permit=%d target=%d,%d pwm_stub=%d,%d\n",mode,sends,neutral,nonneutral,s.mode,s.permit,s.target_lr[0],s.target_lr[1],pwm[0],pwm[1]);
    CHECK(s.permit==V17_NONE&&pwm[0]==0&&pwm[1]==0);return 0;
}
static int safety(void){
    init(1);for(int i=0;i<30;i++){frame(0,0);run(25);}CHECK(snap().mode==V17_STANDBY&&snap().permit==V17_NONE);frame(0,5);run(25);CHECK(!pwm[0]&&!pwm[1]);
    drive();CHECK(req(V17_LIMIT,500)!=V17_OK&&cfg().active.remote_limit==300);CHECK(req(V17_LIMIT,150)==V17_OK&&pwm[0]==150&&pwm[1]==150&&cfg().active.remote_limit==150);
    CHECK(req(V17_SAVE,1)!=V17_OK);uint32_t old=snap().context;held=BSP_INPUT_KEY4;VehicleControl_SafetyTick1ms();CHECK(snap().mode==V17_LOCKED&&!pwm[0]&&!pwm[1]);CHECK(V17_Request(V17_UNLOCK,1,old)==V17_STALE);
    held=0;for(int i=0;i<30;i++){frame(0,0);run(25);}CHECK(snap().mode==V17_LOCKED&&snap().permit==V17_NONE);puts("PASS S01 S03 S05(held bit only) S11 S12 S28(reject) S31(API)");return 0;
}
static int fault_between(void){init(1);arm();inject_between=1;frame(0,5);run(10);CHECK(!pwm[0]&&!pwm[1]&&snap().mode==V17_LOCKED&&(snap().stop_reasons&V17_STOP_DRIVER));puts("PASS S06 raw fault injection after M1 write; IRQ/physical timing not modeled");return 0;}
static int loss(void){init(1);drive();run(500);CHECK(snap().mode==V17_LOCKED&&!pwm[0]&&!pwm[1]);for(int i=0;i<20;i++){frame(0,0);run(25);}frame(0,5);run(25);CHECK(snap().mode==V17_LOCKED&&!pwm[0]&&!pwm[1]);puts("PASS S07 timeout/reconnect");return 0;}
static int flash(void){init(1);CHECK(req(V17_SAVE,1)==V17_OK);CHECK(cfg().storage_valid&&!cfg().dirty);CHECK(req(V17_LIMIT,150)==V17_OK);cut=op+4;CHECK(req(V17_SAVE,1)==V17_IO_ERROR);CHECK(cfg().dirty&&cfg().active.remote_limit==150);Parameters_Init();CHECK(cfg().active.remote_limit==300&&cfg().storage_valid);puts("PASS S24 one failed halfword write + parameter reinit; not electrical power cut");return 0;}
#if APP_V17_ENABLE_CAL_PULSE
static void wheel(unsigned side){REQUIRE(req(V17_CAL_TEST,1)==V17_OK);run(100);REQUIRE(pwm[side]!=0&&pwm[1-side]==0);run(400);REQUIRE(!pwm[0]&&!pwm[1]);REQUIRE(req(V17_CAL_SETTLED,1)==V17_OK);REQUIRE(req(V17_CAL_WHICH,side)==V17_OK);REQUIRE(req(V17_CAL_DIR,V17_DIR_FORWARD)==V17_OK);}
#endif
static int cal(void){init(0);CHECK(req(V17_ARM,1)==V17_NOT_CALIBRATED);CHECK(req(V17_CAL_BEGIN,1)==V17_OK);CHECK(req(V17_CAL_CONFIRM_SAFE,1)==V17_OK);
#if APP_V17_ENABLE_CAL_PULSE
    wheel(0);CHECK(snap().cal_step==V17_CAL_R_READY&&!pwm[1]);uint32_t stale=snap().context-1;CHECK(V17_Request(V17_CAL_TEST,1,stale)==V17_STALE);run(100);wheel(1);CHECK(req(V17_CAL_ENC_SELECT,1)==V17_OK);
    CHECK(req(V17_CAL_ENC_START,5)==V17_OK);count[1]=-6500;CHECK(req(V17_CAL_ENC_FINISH,1)==V17_OK);CHECK(req(V17_CAL_ENC_START,5)==V17_OK);count[0]=10000;CHECK(req(V17_CAL_ENC_FINISH,1)==V17_OK);CHECK(req(V17_CAL_APPLY,1)==V17_OK);CHECK(cfg().active.wheel_verified==3&&cfg().active.encoder_verified==3&&cfg().active.wheel[0].encoder_id==1&&cfg().active.wheel[0].cpr==1300&&cfg().active.wheel[0].encoder_sign==-1&&cfg().active.wheel[1].cpr==2000);CHECK(req(V17_CAL_CANCEL,1)==V17_OK);CHECK(snap().mode==V17_LOCKED&&snap().permit==V17_NONE&&cfg().dirty&&cfg().active.encoder_verified==3);printf("PASS calibration A+B crossed encoders, stale context, skip save retains RAM; terminal=%d\n",snap().cal_step);
#else
    CHECK(req(V17_CAL_TEST,1)!=V17_OK&&!pwm[0]&&!pwm[1]);puts("PASS production calibration pulse disabled");
#endif
    return 0;
}
int main(int argc,char **argv){if(argc!=2)return 2;if(!strcmp(argv[1],"safety"))return safety();if(!strcmp(argv[1],"fault_between"))return fault_between();if(!strcmp(argv[1],"loss"))return loss();if(!strcmp(argv[1],"flash"))return flash();if(!strcmp(argv[1],"cal"))return cal();return adc_case(argv[1]);}
