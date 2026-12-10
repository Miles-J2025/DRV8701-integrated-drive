#include <assert.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>
#include "panel.h"
#include "ui.h"
#include "ssd1306.h"
#include "main.h"
I2C_HandleTypeDef hi2c1;
static V17ControlStatus ctrl;
static V17ConfigStatus cfg;
static V17PowerStatus power;
static V17EncoderStatus enc;
static PanelState_t panel;
static uint32_t tick;
static int fail_bus, page, tx_calls, ok_count, fail_count, frames;
static uint8_t transmitted[1024];
static int32_t raw[2];
const PanelState_t *Panel_State(void) { return &panel; }
void Panel_DisplayResult(uint32_t g,uint32_t ctx,uint8_t ok) {
    if(ok) { assert(g==panel.generation && ctx==ctrl.context); ++ok_count; }
    else ++fail_count;
}
void V17_GetControl(V17ControlStatus *out) { *out=ctrl; }
void V17_GetConfig(V17ConfigStatus *out) { *out=cfg; }
void V17_GetPower(V17PowerStatus *out) { *out=power; }
void V17_GetEncoder(V17EncoderStatus *out) { *out=enc; }
void V17_EncoderRawCounts(int32_t out[2]) { memcpy(out,raw,sizeof(raw)); }
uint32_t HAL_GetTick(void) { return tick; }
HAL_StatusTypeDef HAL_I2C_Master_Transmit(I2C_HandleTypeDef *h,uint16_t addr,uint8_t *p,uint16_t n,uint32_t timeout) {
    assert(h==&hi2c1 && addr==OLED_I2C_ADDRESS && timeout==5); ++tx_calls;
    if(fail_bus) return HAL_ERROR;
    if(n==4 && p[0]==0 && (p[1]&0xf8)==0xb0) page=p[1]-0xb0;
    if(n==129) {assert(p[0]==0x40 && page>=0 && page<8); memcpy(transmitted+page*128,p+1,128);}
    return HAL_OK;
}
static void service(void) {
    int i;
    for(i=0;i<8;i++){int before=tx_calls; Ui_Service10ms(); assert(tx_calls-before<=2);}
}
static void frame(const char *name,int fresh) {
    char path[256]; FILE *f; int x,y,lit=0,old=ok_count;
    tick+=100; if(fresh) enc.sample_ms=power.sample_ms=tick;
    Ui_Task100ms(); service(); assert(ok_count==old+1);
    assert(memcmp(transmitted,Oled_FrameBuffer(),1024)==0);
    if(!name) return;
    snprintf(path,sizeof(path),"frames/%s.pbm",name); f=fopen(path,"wb"); assert(f);
    fprintf(f,"P4\n128 64\n");
    for(y=0;y<64;y++) for(x=0;x<128;x+=8) {
        unsigned byte=0,k; for(k=0;k<8;k++) {
            unsigned on=(transmitted[(y/8)*128+x+k]>>(y%8))&1U;
            lit+=(int)on; byte|=on<<(7-k);
        } fputc((int)byte,f);
    }
    fclose(f); assert(lit>50 && lit<4096); ++frames;
    printf("%s %d/8192 pixels\n",name,lit);
}
int main(void) {
    unsigned i,j; char name[64]; uint8_t first[1024];
    ctrl.mode=V17_REMOTE; ctrl.permit=V17_REMOTE_DRIVE; ctrl.radio_ready=ctrl.rx_valid=1;
    ctrl.rx_age_ms=25; ctrl.context=1;
    ctrl.applied_lr[0]=250; ctrl.applied_lr[1]=-200;
    cfg.active.remote_limit=300; cfg.active.wheel_verified=cfg.active.encoder_verified=3;
    cfg.active.wheel[0]=(V17Wheel){0,1,1,-1,1300}; cfg.active.wheel[1]=(V17Wheel){1,0,-1,1,1300};
    cfg.storage_valid=1; ctrl.candidate=cfg.active; ctrl.cal_passed=3; ctrl.cal_turns=5;
    power.valid=7; power.calibrated=3;
    power.mv[0]=5020; power.mv[1]=12400; power.mv[2]=12400;
    power.ma[0]=80; power.ma[1]=30; power.ma[2]=120;
    power.mw[0]=402; power.mw[1]=372; power.mw[2]=1488;
    enc.rpm_valid=3; enc.rpm[0]=120; enc.rpm[1]=-105; raw[0]=1234; raw[1]=-3456;
    panel.window_index=panel.draft_window=1; panel.turns=5; panel.generation=1;
    Ui_Init(); assert(Oled_IsReady());
    frame("01-car",1); memcpy(first,Oled_FrameBuffer(),1024);
    ctrl.applied_lr[0]=0; ctrl.applied_lr[1]=500; frame("02-car-change",1); assert(memcmp(first,Oled_FrameBuffer(),1024));
    ctrl.applied_lr[0]=250; ctrl.applied_lr[1]=-200;
    panel.page=PANEL_MOTOR; frame("03-motor",1);
    panel.page=PANEL_PWM;
    for(i=0;i<101;i++) {ctrl.applied_lr[0]=(int16_t)(((i*83U)%1001)-500); ctrl.applied_lr[1]=(int16_t)(((i*47U)%1001)-500); frame(NULL,1);}
    for(i=0;i<4;i++){panel.window_index=(uint8_t)i; snprintf(name,sizeof(name),"04-pwm-%u",i); frame(name,1);}
    panel.page=PANEL_POWER; frame("05-power",1);
    panel.page=PANEL_LINK; frame("06-link",1);
    ctrl.mode=V17_LOCKED; ctrl.stop_reasons=V17_STOP_KEY; ctrl.permit=V17_NONE; ctrl.applied_lr[0]=ctrl.applied_lr[1]=0; ctrl.rx_valid=0;
    power.valid=0; enc.rpm_valid=0; cfg.active.wheel[0].cpr=0;
    for(i=0;i<PANEL_PAGE_COUNT;i++){panel.page=(PanelPage_t)i;snprintf(name,sizeof(name),"07-lock-%u",i);frame(name,1);}
    power.valid=7; power.calibrated=0; enc.rpm_valid=3; cfg.active.wheel[0].cpr=65535;
    for(i=0;i<3;i++){power.mv[i]=INT32_MIN;power.ma[i]=INT32_MIN;power.mw[i]=INT32_MAX;}
    enc.rpm[0]=INT32_MIN;enc.rpm[1]=INT32_MAX;raw[0]=INT32_MIN;raw[1]=INT32_MAX;
    panel.page=PANEL_CAR; frame("08-extreme-car",1); panel.page=PANEL_MOTOR;frame("09-extreme-motor",1);
    panel.page=PANEL_POWER;frame("10-extreme-power",1);
    panel.dialog=PANEL_ENC;frame("11-extreme-encoder",1);panel.dialog=PANEL_BROWSE;
    tick+=600; frame("12-stale-power",0);
    ctrl.mode=V17_CAL; ctrl.stop_reasons=0;
    for(i=V17_CAL_SAFE;i<=V17_CAL_ABORT;i++){
        ctrl.cal_step=(V17CalStep)i; panel.choice=0;
        snprintf(name,sizeof(name),"13-cal-%02u",i);frame(name,1);
        if(i==V17_CAL_L_WHICH||i==V17_CAL_R_WHICH){for(j=1;j<5;j++){panel.choice=(uint8_t)j;frame(NULL,1);}}
        if(i==V17_CAL_L_DIR||i==V17_CAL_R_DIR){for(j=1;j<3;j++){panel.choice=(uint8_t)j;frame(NULL,1);}}
    }
    ctrl.mode=V17_MAINT;ctrl.cal_step=V17_CAL_IDLE;
    for(i=PANEL_SETTINGS_CONFIRM;i<=PANEL_SAVE_CONFIRM;i++){panel.dialog=(PanelDialog)i;snprintf(name,sizeof(name),"14-dialog-%u",i);frame(name,1);}
    panel.dialog=PANEL_BROWSE;panel.page=PANEL_LINK; panel.result=V17_STALE;frame("15-error",1);
    fail_bus=1; Ui_Task100ms(); Ui_Service10ms();assert(fail_count==1&&!Oled_IsReady());
    fail_bus=0;for(i=0;i<10;i++)Ui_Task100ms();assert(Oled_IsReady());
    panel.result=V17_OK; frame("16-recovered",1);
    hi2c1.busy=1;Ui_Task100ms();{int before=tx_calls;Ui_Service10ms();assert(tx_calls==before&&fail_count==2);}
    printf("PASS: %d saved pixel frames, %d completed frames, %d bus failures; actual renderer and driver, mocked HAL/services\n",frames,ok_count,fail_count);
    return 0;
}
