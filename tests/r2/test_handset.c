/* Actual production Rocker.c and Menu.c, hardware stubs only. */
#include "main.h"
#include "adc.h"
#include "Menu.h"
#include "Rocker.h"
#include "Dashboard.h"
#include "NRF24L01.h"
#include <assert.h>
#include <stdio.h>
ADC_HandleTypeDef hadc1;
uint8_t NRF24L01_TxPacket[4], NRF24L01_RxPacket[4];
static uint32_t tick, sends;
static uint16_t *sample;
static uint8_t cal_ok, ack_ok;
static uint8_t tx[4];
static CarReadings view;
void HAL_ADC_ConvCpltCallback(ADC_HandleTypeDef *);
void HAL_ADC_ErrorCallback(ADC_HandleTypeDef *);
uint32_t HAL_GetTick(void){return tick;}
void HAL_Delay(uint32_t n){tick+=n;}
HAL_StatusTypeDef HAL_ADCEx_Calibration_Start(ADC_HandleTypeDef *a){assert(a==&hadc1);return cal_ok?HAL_OK:HAL_ERROR;}
HAL_StatusTypeDef HAL_ADC_Start_DMA(ADC_HandleTypeDef *a,uint32_t *s,uint32_t n){assert(a==&hadc1&&n==2);sample=(uint16_t *)(void *)s;return HAL_OK;}
HAL_StatusTypeDef HAL_ADC_Stop_DMA(ADC_HandleTypeDef *a){assert(a==&hadc1);return HAL_OK;}
uint8_t NRF24L01_Send(void){unsigned i;for(i=0;i<4;i++)tx[i]=NRF24L01_TxPacket[i];++sends;assert(tx[0]!=0xff&&tx[1]!=0xff);return ack_ok;}
uint8_t NRF24L01_Receive(void){return 0;} /* all downlink telemetry lost */
uint8_t Key_GetNum(void){return 0;}
void OLED_UpdateArea(int16_t x,int16_t y,uint8_t w,uint8_t h){(void)x;(void)y;(void)w;(void)h;}
void Dashboard_Draw(uint8_t p,int8_t t,int8_t s,uint8_t a,const CarReadings *c,uint32_t n)
{(void)p;(void)t;(void)s;(void)a;(void)n;view=*c;}
static void task(uint32_t now){tick=now;Handset_Task();}
static void complete(uint32_t now,uint16_t a,uint16_t b)
{assert(sample);tick=now;sample[0]=a;sample[1]=b;HAL_ADC_ConvCpltCallback(&hadc1);}
int main(void)
{
    Handset_Init(); task(0); assert(sends==0&&view.adc_invalid);
    cal_ok=1; task(250); assert(sends==0); /* calibration retried, DMA not completed */
    complete(260,2000,2050); task(275); assert(sends==1&&tx[0]==0&&tx[1]==0);
    task(300); assert(sends==1); /* no completed DMA: no synthesized neutral */
    complete(310,2000,2050); task(500); assert(sends==1); /* stale DMA */
    complete(510,4096,2050); task(525); assert(sends==1); /* invalid ADC range */
    complete(530,2000,2050); HAL_ADC_ErrorCallback(&hadc1); task(550); assert(sends==1);
    for(unsigned i=0;i<20;i++) {
        uint32_t now=575+i*25; complete(now-1,2000,350); task(now);
        assert(tx[0]==0&&tx[1]==5);
    }
    assert(sends==21); /* no telemetry, no ACK, still sends valid control */
    puts("PASS: ADC failure/retry, no DMA, stale DMA, range/error, downlink loss, ACK loss");
    return 0;
}
