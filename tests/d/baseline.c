#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include "vehicle_control.h"
#include "app_config.h"
#include "bsp_motor.h"
#include "Rocker.h"
#include "adc.h"
static uint32_t tick;
static int16_t cmd[2];
static uint16_t *dma;
ADC_HandleTypeDef hadc1;
uint32_t HAL_GetTick(void){return tick;}
void MotorControl_CommandSigned(MotorId_t id,int16_t v){if((unsigned)id>=2)abort();cmd[id]=v;}
void MotorControl_StopAllImmediate(void){cmd[0]=cmd[1]=0;}
void MotorControl_RestoreLocalPresets(void){}
void MotorControl_SetSafetyInhibit(uint8_t v){if(v)MotorControl_StopAllImmediate();}
int HAL_ADCEx_Calibration_Start(ADC_HandleTypeDef *a){(void)a;return HAL_OK;}
int HAL_ADC_Start_DMA(ADC_HandleTypeDef *a,uint32_t *p,uint32_t n){(void)a;if(n!=2)abort();dma=(uint16_t *)(void *)p;return HAL_OK;}
int HAL_ADC_Stop_DMA(ADC_HandleTypeDef *a){(void)a;return HAL_OK;}
void HAL_ADC_ConvCpltCallback(ADC_HandleTypeDef *);
static int failures,checks;
#define CHECK(x) do{++checks;if(!(x)){++failures;fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#x);}}while(0)
static int valid(unsigned v){return v<=5||(v>=17&&v<=21);}
static int decode(unsigned v){return v<=5?(int)v*200:-(int)(v-16)*200;}
static void reset(void){tick=0;cmd[0]=cmd[1]=0;VehicleControl_Init();}
int main(void){
    VehicleStatus_t st;uint8_t p[4]={0,0,0,0};int16_t t,s;
    for(unsigned a=0;a<256;a++)for(unsigned b=0;b<256;b++){
        p[0]=(uint8_t)a;p[1]=(uint8_t)b;p[2]=0xee;p[3]=0xff;
        int ok=VehicleControl_DecodeJoystick(p,4,&t,&s);
        CHECK(!!ok==(valid(a)&&valid(b)));
        if(ok){CHECK(t==decode(p[APP_RC_THROTTLE_BYTE])*APP_RC_THROTTLE_SIGN);CHECK(s==decode(p[APP_RC_STEERING_BYTE])*APP_RC_STEERING_SIGN);}
    }
    for(unsigned n=0;n<8;n++)if(n!=4)CHECK(!VehicleControl_DecodeJoystick(p,n,&t,&s));
    CHECK(!VehicleControl_DecodeJoystick(NULL,4,&t,&s));
    Rocker_Init();
    const uint16_t sample[]={0,351,851,1251,1551,2000,2151,2551,3001,3451,3851};
    const uint8_t codes[]={5,4,3,2,1,0,17,18,19,20,21};
    for(unsigned a=0;a<11;a++)for(unsigned b=0;b<11;b++){
        dma[0]=sample[a];dma[1]=sample[b];HAL_ADC_ConvCpltCallback(&hadc1);
        p[2]=0xd3;p[3]=0x7a;Rocker_ReadPacket(p);
        CHECK(p[0]==codes[a]&&p[1]==codes[b]&&p[2]==0xd3&&p[3]==0x7a);
        CHECK(VehicleControl_DecodeJoystick(p,4,&t,&s));
        CHECK(t==decode(p[APP_RC_THROTTLE_BYTE])*APP_RC_THROTTLE_SIGN&&s==decode(p[APP_RC_STEERING_BYTE])*APP_RC_STEERING_SIGN);
    }
    reset();CHECK(!VehicleControl_SetRemoteCommand(1000,0));CHECK(cmd[0]==0&&cmd[1]==0);
    CHECK(VehicleControl_SetRemoteCommand(0,0));VehicleControl_GetStatus(&st);
    CHECK(st.mode==VEHICLE_MODE_REMOTE);puts("KNOWN GAP S01/S02: v1.6 automatically acquires REMOTE on one neutral packet");
    CHECK(VehicleControl_SetRemoteCommand(1000,0));CHECK(cmd[0]==300&&cmd[1]==300);
    tick=500;VehicleControl_Task10ms();CHECK(cmd[0]==0&&cmd[1]==0);CHECK(!VehicleControl_SetRemoteCommand(1000,0));
    CHECK(VehicleControl_SetRemoteCommand(0,0));CHECK(VehicleControl_SetRemoteCommand(1000,0));CHECK(cmd[0]==300&&cmd[1]==300);puts("KNOWN GAP S07: neutral then throttle resumes after timeout without ARM");
    VehicleControl_SetSpeedLimit(500);CHECK(cmd[0]==500&&cmd[1]==500);puts("KNOWN GAP S12: raising limit while driving accepted at target layer");
    VehicleControl_SetSpeedLimit(300);
    for(int a=-1000;a<=1000;a+=200)for(int b=-1000;b<=1000;b+=200){int l=a+b,r=a-b,peak=abs(l)>abs(r)?abs(l):abs(r);if(peak<1000)peak=1000;CHECK(VehicleControl_SetRemoteCommand(a,b));CHECK(cmd[APP_VEHICLE_LEFT_MOTOR]==(l*1000/peak)*300/1000);CHECK(cmd[APP_VEHICLE_RIGHT_MOTOR]==(r*1000/peak)*300/1000);}
    reset();tick=UINT32_MAX-249;CHECK(VehicleControl_SetRemoteCommand(0,0));CHECK(VehicleControl_SetRemoteCommand(1000,0));tick+=499;VehicleControl_Task10ms();CHECK(cmd[0]==300);tick++;VehicleControl_Task10ms();CHECK(cmd[0]==0&&cmd[1]==0);
    printf("BASELINE checks=%d failures=%d (targets only, no physical PWM)\n",checks,failures);return failures?1:0;
}
