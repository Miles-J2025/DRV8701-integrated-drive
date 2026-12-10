#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "panel.h"
#include "bsp_input.h"
#include "ui.h"
static V17ControlStatus ctrl;
static V17ConfigStatus cfg;
static InputEvent_t events[32];
static unsigned head,tail,calls;
static uint8_t held;
static V17Action last;
static int32_t val;
static V17Result response=V17_OK;
void V17_GetControl(V17ControlStatus *out) { *out=ctrl; }
void V17_GetConfig(V17ConfigStatus *out) { *out=cfg; }
V17Result V17_Request(V17Action a,int32_t v,uint32_t context) {
    assert(context==ctrl.context); ++calls; last=a; val=v;
    if(response!=V17_OK) return response;
    if(a==V17_LIMIT){cfg.active.remote_limit=(uint16_t)v;++cfg.generation;}
    if(a==V17_ENTER_MAINT){ctrl.mode=V17_MAINT;++ctrl.context;}
    if(a==V17_LEAVE_MAINT){ctrl.mode=V17_STANDBY;++ctrl.context;}
    return V17_OK;
}
void Ui_Service10ms(void) {}
uint8_t BspInput_GetHeld(void) { return held; }
uint8_t BspInput_Pop(InputEvent_t *e) {
    if(head==tail)return 0;
    *e=events[tail++%32];return 1;
}
static void enqueue(InputEventType_t type,uint8_t key,int8_t step) {
    assert(head-tail<32); events[head++%32]=(InputEvent_t){type,key,step};
}
static void send(InputEventType_t type,uint8_t key,int8_t step) {enqueue(type,key,step);Panel_Task();}
static void display(void) {
    Panel_Task();
    Panel_DisplayResult(Panel_State()->generation,Panel_State()->context,1);
    Panel_Task();
}
static void click(uint8_t key) {
    held=key;send(INPUT_DOWN,key,0);
    held=0;send(INPUT_CLICK,key,0);
    display();
}
static void hold(uint8_t key) {
    held=key;send(INPUT_DOWN,key,0);send(INPUT_HOLD,key,0);
    held=0;Panel_Task();display();
}
static void turn(int8_t n) {send(INPUT_TURN,0,n);display();}
static void start(V17Mode m) {
    memset(&ctrl,0,sizeof(ctrl));memset(&cfg,0,sizeof(cfg));
    ctrl.mode=m;ctrl.context=1;cfg.active.remote_limit=300;cfg.generation=1;
    head=tail=calls=held=0;response=V17_OK;Panel_Init();display();
}
static void state(V17Mode mode,V17CalStep step,uint32_t stop) {
    ctrl.mode=mode;ctrl.cal_step=step;ctrl.stop_reasons=stop;++ctrl.context;display();
}
static void expect(V17Action a,int32_t v,unsigned n) {assert(calls==n&&last==a&&val==v);}
int main(void) {
    unsigned i,n;
    start(V17_REMOTE);
    for(i=1;i<=5;i++){click(BSP_INPUT_KEY2);assert(Panel_State()->page==i%5);}
    for(i=1;i<=5;i++){click(BSP_INPUT_KEY1);assert(Panel_State()->page==(5-i)%5);}
    assert(!calls);puts("PASS S04: five-page cyclic navigation while REMOTE, zero requests");
    click(BSP_INPUT_KEY3);assert(Panel_State()->focus==1);turn(-3);assert(Panel_State()->draft_limit==270&&!calls);
    click(BSP_INPUT_EC_KEY);expect(V17_LIMIT,270,1);assert(cfg.active.remote_limit==270);
    click(BSP_INPUT_KEY3);turn(100);assert(Panel_State()->draft_limit==500);hold(BSP_INPUT_EC_KEY);assert(calls==1&&cfg.active.remote_limit==270);
    click(BSP_INPUT_KEY3);turn(-100);assert(Panel_State()->draft_limit==0);click(BSP_INPUT_KEY2);assert(!Panel_State()->editing&&calls==1);
    click(BSP_INPUT_KEY1);click(BSP_INPUT_KEY3);turn(1);++cfg.generation;click(BSP_INPUT_EC_KEY);assert(calls==1&&Panel_State()->result==V17_STALE);
    puts("PASS S05: draft-only changes, clamp 0..500, cancel, page change, stale config generation");
    start(V17_STANDBY);click(BSP_INPUT_KEY3);click(BSP_INPUT_KEY3);assert(Panel_State()->focus==2);
    held=BSP_INPUT_EC_KEY;send(INPUT_DOWN,held,0);ctrl.mode=V17_LOCKED;ctrl.stop_reasons=V17_STOP_KEY;++ctrl.context;
    held=0;send(INPUT_CLICK,BSP_INPUT_EC_KEY,0);display();assert(!calls&&Panel_State()->focus==0);
    click(BSP_INPUT_KEY1);assert(Panel_State()->page==PANEL_LINK);
    for(i=0;i<3;i++)click(BSP_INPUT_KEY3);
    assert(Panel_State()->focus==3);
    click(BSP_INPUT_EC_KEY);assert(Panel_State()->dialog==PANEL_UNLOCK_CONFIRM&&!calls);
    send(INPUT_HOLD,BSP_INPUT_EC_KEY,0);assert(!calls);
    click(BSP_INPUT_EC_KEY);assert(!calls);
    hold(BSP_INPUT_EC_KEY);expect(V17_UNLOCK,1,1);
    puts("PASS S31: old EC click at lock ignored; unlock requires separate short/hold gestures");
    start(V17_STANDBY);click(BSP_INPUT_KEY3);click(BSP_INPUT_KEY3);
    Panel_DisplayResult(Panel_State()->generation,Panel_State()->context,0);
    held=BSP_INPUT_EC_KEY;send(INPUT_DOWN,held,0);held=0;send(INPUT_CLICK,BSP_INPUT_EC_KEY,0);assert(!calls);
    display();click(BSP_INPUT_EC_KEY);expect(V17_ARM,1,1);
    state(V17_REMOTE,V17_CAL_IDLE,0);click(BSP_INPUT_KEY3);click(BSP_INPUT_KEY3);click(BSP_INPUT_EC_KEY);expect(V17_DISARM,1,2);
    puts("PASS: ARM and DISARM request only after a displayed fresh EC press; failed display blocks ARM");
    start(V17_STANDBY);hold(BSP_INPUT_KEY3);assert(Panel_State()->dialog==PANEL_SETTINGS_CONFIRM&&!calls);
    click(BSP_INPUT_EC_KEY);expect(V17_ENTER_MAINT,1,1);assert(Panel_State()->dialog==PANEL_MENU);
    click(BSP_INPUT_EC_KEY);assert(Panel_State()->dialog==PANEL_CONTROL);turn(-1);click(BSP_INPUT_EC_KEY);expect(V17_LIMIT,290,2);
    hold(BSP_INPUT_EC_KEY);assert(Panel_State()->dialog==PANEL_MENU);
    click(BSP_INPUT_KEY1);assert(Panel_State()->menu_item==4);click(BSP_INPUT_EC_KEY);assert(Panel_State()->dialog==PANEL_RESTORE_CONFIRM);
    click(BSP_INPUT_EC_KEY);assert(calls==2);hold(BSP_INPUT_EC_KEY);expect(V17_RESTORE_DEFAULTS,1,3);assert(Panel_State()->dialog==PANEL_MENU);
    click(BSP_INPUT_KEY1);assert(Panel_State()->menu_item==3);click(BSP_INPUT_EC_KEY);click(BSP_INPUT_EC_KEY);expect(V17_SAVE,1,4);
    hold(BSP_INPUT_EC_KEY);expect(V17_LEAVE_MAINT,1,5);
    puts("PASS: settings, limit, restore with dedicated hold, explicit save, leave maintenance requests");
    start(V17_CAL);state(V17_CAL,V17_CAL_SAFE,0);click(BSP_INPUT_EC_KEY);expect(V17_CAL_CONFIRM_SAFE,1,1);
    state(V17_CAL,V17_CAL_L_READY,0);click(BSP_INPUT_EC_KEY);expect(V17_CAL_TEST,1,2);
    state(V17_CAL,V17_CAL_L_PULSE,0);click(BSP_INPUT_EC_KEY);assert(calls==2);
    state(V17_CAL,V17_CAL_L_SETTLE,0);click(BSP_INPUT_EC_KEY);expect(V17_CAL_SETTLED,1,3);
    state(V17_CAL,V17_CAL_L_WHICH,0);assert(Panel_State()->choice==V17_WHICH_UNSURE);
    turn(1);assert(Panel_State()->choice==V17_WHICH_LEFT);click(BSP_INPUT_EC_KEY);expect(V17_CAL_WHICH,V17_WHICH_LEFT,4);
    state(V17_CAL,V17_CAL_L_DIR,0);assert(Panel_State()->choice==V17_DIR_UNSURE);turn(1);click(BSP_INPUT_EC_KEY);expect(V17_CAL_DIR,V17_DIR_FORWARD,5);
    held=BSP_INPUT_EC_KEY;send(INPUT_DOWN,held,0);ctrl.cal_step=V17_CAL_R_READY;++ctrl.context;
    held=0;send(INPUT_CLICK,BSP_INPUT_EC_KEY,0);display();assert(calls==5);
    click(BSP_INPUT_EC_KEY);expect(V17_CAL_TEST,1,6);
    state(V17_CAL,V17_CAL_R_PULSE,0);click(BSP_INPUT_EC_KEY);assert(calls==6);
    state(V17_CAL,V17_CAL_R_SETTLE,0);click(BSP_INPUT_EC_KEY);expect(V17_CAL_SETTLED,1,7);
    state(V17_CAL,V17_CAL_R_WHICH,0);turn(2);click(BSP_INPUT_EC_KEY);expect(V17_CAL_WHICH,V17_WHICH_RIGHT,8);
    state(V17_CAL,V17_CAL_R_DIR,0);turn(1);click(BSP_INPUT_EC_KEY);expect(V17_CAL_DIR,V17_DIR_FORWARD,9);
    state(V17_CAL,V17_CAL_REVIEW_MAP,0);turn(1);click(BSP_INPUT_EC_KEY);expect(V17_CAL_ENC_SELECT,1,10);
    state(V17_CAL,V17_CAL_ENC_L_READY,0);turn(100);click(BSP_INPUT_EC_KEY);expect(V17_CAL_ENC_START,10,11);
    state(V17_CAL,V17_CAL_ENC_L_RECORD,0);click(BSP_INPUT_EC_KEY);expect(V17_CAL_ENC_FINISH,1,12);
    state(V17_CAL,V17_CAL_ENC_R_READY,0);turn(-100);click(BSP_INPUT_EC_KEY);expect(V17_CAL_ENC_START,1,13);
    state(V17_CAL,V17_CAL_ENC_R_RECORD,0);click(BSP_INPUT_EC_KEY);expect(V17_CAL_ENC_FINISH,1,14);
    state(V17_CAL,V17_CAL_REVIEW_ALL,0);turn(1);click(BSP_INPUT_EC_KEY);expect(V17_CAL_APPLY,1,15);
    state(V17_CAL,V17_CAL_SAVE,0);turn(1);click(BSP_INPUT_EC_KEY);expect(V17_SAVE,1,16);
    state(V17_CAL,V17_CAL_CHECK,0);turn(1);click(BSP_INPUT_EC_KEY);expect(V17_CAL_RETRY,1,17);
    state(V17_CAL,V17_CAL_L_READY,0);send(INPUT_RESYNC,0,0);expect(V17_CAL_CANCEL,1,18);display();
    state(V17_LOCKED,V17_CAL_DONE,V17_STOP_CAL_EXIT);assert(Panel_State()->cal_terminal);
    n=calls;click(BSP_INPUT_EC_KEY);assert(!Panel_State()->cal_terminal&&Panel_State()->page==PANEL_LINK&&calls==n);
    puts("PASS S17-S23 UI: all calibration request mappings, no pulse re-trigger, fresh right test, 1..10 turns, resync cancel, terminal exit");
    puts("PASS panel host C test (mocked V17 services/inputs; not vehicle authority or hardware test)");
    return 0;
}
