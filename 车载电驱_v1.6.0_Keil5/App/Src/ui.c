#include "ui.h"
#include "panel.h"
#include "main.h"
#include "ssd1306.h"
#include <stdio.h>
#include <string.h>

#define HIST_N 101U
#define POWER_FRESH_MS 500U
#define RPM_FRESH_MS 500U
typedef struct { uint32_t tick; int16_t lr[2]; } Sample;
static Sample hist[HIST_N];
static unsigned next, count;
static uint8_t ready, pending, row, retry;
static uint32_t frame_gen, frame_context;
static const uint8_t windows[] = {1,2,5,10};

/* 6x8 fonts are page aligned. Keep every label inside its own cell. */
static void text(int x,int y,const char *s) { if (x>=0 && x<128 && y>=0 && y<=56) Oled_DrawString((uint8_t)x,(uint8_t)y,s); }
static void right(int edge,int y,const char *s)
{
    int x = edge - 6*(int)strlen(s); if (x>=0) text(x,y,s);
}
static void line(int y) { Oled_Line(0,y,127,y); }
static void row_pair(int y,const char *label,const char *value) { text(0,y,label); right(128,y,value); }
static const char *status(const V17ControlStatus *s)
{
    if (s->stop_reasons & (V17_STOP_KEY|V17_STOP_ESTOP)) return "ESTOP";
    if (s->active_faults || s->latched_faults || (s->stop_reasons & V17_STOP_DRIVER)) return "FAULT";
    if (s->stop_reasons & V17_STOP_LINK) return "RC LOST";
    if (s->mode == V17_LOCKED || s->stop_reasons) return "LOCKED";
    switch(s->mode) {
    case V17_REMOTE: return "REMOTE";
    case V17_ARM_WAIT: return "CENTER";
    case V17_MAINT: return "MAINT";
    case V17_CAL: return "CAL";
    case V17_STANDBY: return "STANDBY";
    default: return "BOOT";
    }
}
static void header(const char *title,const V17ControlStatus *s)
{
    const char *st = status(s);
    unsigned width = 6U*(unsigned)strlen(title)+2U;
    text(1,0,title); Oled_InvertRow(0,(uint8_t)width);
    right(128,0,st);
}
static const char *result(V17Result r)
{
    switch(r) {
    case V17_OK: return "EC: OK  K4: STOP";
    case V17_BUSY: return "BUSY";
    case V17_LOCKED_RESULT: return "LOCKED";
    case V17_NOT_CENTERED: return "CENTER STICKS";
    case V17_NO_LINK: return "NO LINK";
    case V17_NOT_CALIBRATED: return "CAL REQUIRED";
    case V17_INVALID: return "INVALID";
    case V17_FAULT_ACTIVE: return "FAULT ACTIVE";
    case V17_IO_ERROR: return "I/O ERROR";
    case V17_STALE: return "STALE - RETRY";
    default: return "REJECTED";
    }
}
static void footer(const PanelState_t *p,const char *s) { text(0,56,p->result == V17_OK ? s : result(p->result)); }
static int clamp(int v,int lo,int hi) { return v<lo?lo:v>hi?hi:v; }
static void pwm(char *b,int v)
{
    int percent = clamp(v,-500,500)/10;
    if (percent) sprintf(b,"%+d%%",percent); else strcpy(b,"0%");
}
/* Fixed small cell, never truncates a negative sign. Explicit overflow indication.
 * use unsigned magnitude to handle INT32_MIN; preserve unverified mark. */
static void power(char *b,int32_t milli,unsigned width,uint8_t valid,uint8_t unverified)
{
    uint32_t mag = milli < 0 ? 0U-(uint32_t)milli : (uint32_t)milli;
    if (!valid) { strcpy(b,"--"); return; }
    if (mag<10000U) sprintf(b,"%s%lu.%02lu%s",milli<0?"-":"",
        (unsigned long)(mag/1000U),(unsigned long)((mag%1000U)/10U),unverified?"*":"");
    else if (mag<100000U) sprintf(b,"%s%lu.%lu%s",milli<0?"-":"",
        (unsigned long)(mag/1000U),(unsigned long)((mag%1000U)/100U),unverified?"*":"");
    else sprintf(b,"%s%lu%s",milli<0?"-":"",(unsigned long)(mag/1000U),unverified?"*":"");
    if (strlen(b)>width) {
        sprintf(b,"%s%lu%s",milli<0?"-":"",(unsigned long)(mag/1000U),unverified?"*":"");
        if (strlen(b)>width) strcpy(b,milli<0?"-OVR":"OVR");
    }
}
static uint8_t valid_power(const V17PowerStatus *p,uint32_t now,unsigned i)
{ return (p->valid&(1U<<i)) && now-p->sample_ms<=POWER_FRESH_MS; }
static uint8_t valid_rpm(const V17EncoderStatus *e,const V17ConfigStatus *cfg,uint32_t now,unsigned i)
{ return cfg->active.wheel[i].cpr && (cfg->active.encoder_verified&(1U<<i)) &&
         (e->rpm_valid&(1U<<i)) && now-e->sample_ms<=RPM_FRESH_MS; }
static void wheel_bar(int x,int v)
{
    int zero=x+29, tip=zero+clamp(v,-500,500)*27/500, i;
    for(i=x+2;i<=x+56;i+=3) Oled_Pixel(i,37);
    Oled_Line(zero,33,zero,40);
    for(i=35;i<=38;i++) Oled_Line(zero,i,tip,i);
}
static void car(const PanelState_t *p,const V17ControlStatus *s,const V17ConfigStatus *cfg,const V17PowerStatus *pw,uint32_t now)
{
    unsigned i; char b[24]; uint8_t valid=valid_power(pw,now,2),u=(pw->calibrated&4U)==0;
    header("CAR 1/5",s);
    for(i=0;i<2;i++) {
        int x=(int)i*65+1;
        sprintf(b,"%c:M%u",i?'R':'L',(unsigned)cfg->active.wheel[i].motor_id+1U);
        text(x,8,b);
        pwm(b,s->applied_lr[i]); Oled_DrawLarge((uint8_t)x,17,b); wheel_bar(x,s->applied_lr[i]);
    }
    Oled_Line(63,10,63,40);
    if (p->result != V17_OK) text(0,40,result(p->result));
    else if (s->mode==V17_LOCKED && p->focus==0) text(0,40,"LINK: UNLOCK");
    else if (p->focus==2) text(0,40,s->mode==V17_REMOTE||s->mode==V17_ARM_WAIT?"> RC OFF  EC: OK":"> RC ARM  EC: OK");
    else {
        sprintf(b,"%sLIM %u%%%s",p->focus==1?">":"",(unsigned)(p->focus==1?p->draft_limit:cfg->active.remote_limit)/10U,p->editing?"*":"");
        text(0,40,b); right(128,40,cfg->dirty?"DIRTY":"");
    }
    line(47);
    text(0,48,"V"); text(43,48,"A"); text(86,48,"W");
    power(b,pw->mv[2],7,valid,0); text(0,56,b);
    power(b,pw->ma[2],7,valid,u); text(43,56,b);
    power(b,pw->mw[2],7,valid,u); text(86,56,b);
}
static void motor(const PanelState_t *p,const V17ControlStatus *s,const V17ConfigStatus *cfg,const V17EncoderStatus *e,uint32_t now)
{
    unsigned i; char b[24];
    header("MOTOR 2/5",s);
    for(i=0;i<2;i++) {
        int x=i?65:0;
        sprintf(b,"%c:M%u",i?'R':'L',(unsigned)cfg->active.wheel[i].motor_id+1U); text(x,8,b);
        pwm(b,s->applied_lr[i]); text(x,16,b);
        if(valid_rpm(e,cfg,now,i)) {
            sprintf(b,"%ld",(long)e->rpm[i]); if(strlen(b)>10U) strcpy(b,e->rpm[i]<0?"-OVR":"OVR");
        } else strcpy(b,"--");
        text(x,24,b); text(x,32,valid_rpm(e,cfg,now,i)?"RPM OK":cfg->active.wheel[i].cpr?"RPM WAIT":"NO CPR");
    }
    Oled_Line(63,8,63,39); line(40);
    text(0,48,p->focus==1?"> WHEEL CAL":p->focus==2?"> ENC INFO":"WHEEL CAL / ENC");
    footer(p,"K3 SELECT  EC: OK");
}
static void record(uint32_t now,const V17ControlStatus *s)
{
    hist[next].tick=now;
    hist[next].lr[0]=(int16_t)clamp(s->applied_lr[0],-500,500);
    hist[next].lr[1]=(int16_t)clamp(s->applied_lr[1],-500,500);
    next=(next+1U)%HIST_N; if(count<HIST_N) ++count;
}
static void history(const PanelState_t *p,const V17ControlStatus *s,const V17ConfigStatus *cfg,uint32_t now)
{
    unsigned n,i; int lastx=-1,lasty[2]={0,0},peak=0; uint32_t last=0,span;
    char b[24];
    span=1000U*windows[p->focus==1?p->draft_window:p->window_index];
    header("PWM 3/5",s);
    text(0,8,"L"); text(0,32,"R");
    pwm(b,s->applied_lr[0]); right(128,16,b);
    pwm(b,s->applied_lr[1]); right(128,40,b);
    for(i=10;i<=96;i+=4) { Oled_Pixel((int)i,20); Oled_Pixel((int)i,43); }
    for(n=0;n<count;n++) {
        Sample *a=&hist[(next+HIST_N-count+n)%HIST_N];
        uint32_t age=now-a->tick; int x,y[2];
        if(age>span) continue;
        x=96-(int)(age*86U/span);
        for(i=0;i<2;i++) {
            int v=a->lr[i], m=v<0?-v:v;
            if(m>peak) peak=m;
            y[i]=(i?43:20)-v*9/500;
            if(lastx>=0 && a->tick-last<=150U) Oled_Line(lastx,lasty[i],x,y[i]);
            else Oled_Pixel(x,y[i]);
            lasty[i]=y[i];
        }
        lastx=x; last=a->tick;
    }
    line(54); sprintf(b,"PK %u%%",(unsigned)peak/10U); text(0,56,b);
    sprintf(b,"%s%uS L%u%%",p->focus==1?">":"",(unsigned)(span/1000U),(unsigned)cfg->active.remote_limit/10U); right(128,56,b);
}
static void powers(const PanelState_t *p,const V17ControlStatus *s,const V17PowerStatus *pw,uint32_t now)
{
    static const char *const names[]={"5V","VHV","VMT"};
    unsigned i; char b[24];
    header("POWER 4/5",s);
    text(0,8,"RAIL"); right(54,8,"V"); right(91,8,"A"); right(128,8,"W");
    line(16);
    for(i=0;i<3;i++) {
        int y=24+8*(int)i; uint8_t valid=valid_power(pw,now,i),u=(pw->calibrated&(1U<<i))==0;
        text(0,y,names[i]);
        power(b,pw->mv[i],5,valid,0); right(54,y,b);
        power(b,pw->ma[i],6,valid,u); right(91,y,b);
        power(b,pw->mw[i],6,valid,u); right(128,y,b);
    }
    line(48); footer(p,"* UNVERIFIED");
}
static void link(const PanelState_t *p,const V17ControlStatus *s)
{
    char b[24];
    header("LINK 5/5",s);
    row_pair(8,"RADIO",!s->radio_ready?"OFF":s->rx_valid?"RX OK":"WAIT");
    if(!s->rx_valid) strcpy(b,"--"); else if(s->rx_age_ms>9999U) strcpy(b,"10S+");
    else sprintf(b,"%luMS",(unsigned long)s->rx_age_ms);
    row_pair(16,"RX AGE",b);
    row_pair(24,"PERMIT",s->permit==V17_REMOTE_DRIVE?"DRIVE":s->permit==V17_CAL_PULSE?"CAL":"NONE");
    sprintf(b,"%02X/%02X",(unsigned)s->active_faults,(unsigned)s->latched_faults);
    row_pair(32,"FAULT A/L",b);
    row_pair(40,"TIMEOUT","500MS");
    footer(p,p->focus==1?"> DIAG  EC: OK":p->focus==2?"> FAULT ACK":p->focus==3?"> UNLOCK": "K3 SELECT");
}
static void enc(const PanelState_t *p,const V17ControlStatus *s,const V17ConfigStatus *cfg,const V17EncoderStatus *e,uint32_t now)
{
    int32_t raw[2]; char b[24]; unsigned i;
    V17_EncoderRawCounts(raw); header("ENC INFO",s);
    sprintf(b,"T3 %ld",(long)raw[0]); text(0,8,b);
    sprintf(b,"T4 %ld",(long)raw[1]); text(0,16,b);
    for(i=0;i<2;i++) {
        const V17Wheel *w=&cfg->active.wheel[i];
        sprintf(b,"%c E%u CPR %u %c",i?'R':'L',(unsigned)w->encoder_id+1U,(unsigned)w->cpr,w->encoder_sign<0?'-':'+');
        text(0,24+8*(int)i,b);
    }
    for(i=0;i<2;i++) {
        if(valid_rpm(e,cfg,now,i)) sprintf(b,"%c RPM %ld",i?'R':'L',(long)e->rpm[i]);
        else sprintf(b,"%c RPM --",i?'R':'L');
        text(0,40+8*(int)i,b);
    }
    footer(p,"HOLD EC: BACK");
}
static void cal(const PanelState_t *p,const V17ControlStatus *s)
{
    static const char *const which[]={"LEFT","RIGHT","NONE","BOTH","UNSURE"};
    static const char *const dir[]={"FORWARD","REVERSE","UNSURE"};
    V17CalStep step=s->cal_step;
    unsigned i; int32_t raw[2]; char b[24]; const char *foot="EC: OK  K4: STOP";
    header("WHEEL CAL",s);
    switch(step) {
    case V17_CAL_SAFE: text(0,8,"LIFT BOTH WHEELS"); text(0,16,"LIMIT SUPPLY"); text(0,24,"CLEAR SURROUNDINGS"); text(0,40,"BOTH STOPPED?"); break;
    case V17_CAL_L_READY: case V17_CAL_R_READY:
        i=step==V17_CAL_R_READY; text(0,16,i?"RIGHT FWD":"LEFT FWD");
        sprintf(b,"PORT M%u",(unsigned)s->candidate.wheel[i].motor_id+1U); text(0,24,b);
        text(0,40,"ONE BOUNDED TEST"); foot="EC: TEST K4: STOP"; break;
    case V17_CAL_L_PULSE: case V17_CAL_R_PULSE:
        text(0,16,step==V17_CAL_L_PULSE?"LEFT TEST":"RIGHT TEST"); text(0,32,"WAIT FOR STOP"); foot="K4: STOP"; break;
    case V17_CAL_L_SETTLE: case V17_CAL_R_SETTLE:
        text(0,16,step==V17_CAL_L_SETTLE?"LEFT TEST END":"RIGHT TEST END"); text(0,32,"WHEEL STOPPED?"); break;
    case V17_CAL_L_WHICH: case V17_CAL_R_WHICH:
        text(0,8,step==V17_CAL_L_WHICH?"EXPECT LEFT":"EXPECT RIGHT");
        text(0,24,"ACTUAL WHEEL?"); text(0,40,">"); text(12,40,which[p->choice%5U]); sprintf(b,"%u/5",(unsigned)p->choice%5U+1U); right(128,40,b); foot="K1/K2 SEL  EC OK"; break;
    case V17_CAL_L_DIR: case V17_CAL_R_DIR:
        text(0,8,step==V17_CAL_L_DIR?"LEFT WHEEL":"RIGHT WHEEL");
        text(0,24,"ACTUAL DIRECTION?"); text(0,40,">"); text(12,40,dir[p->choice%3U]); sprintf(b,"%u/3",(unsigned)p->choice%3U+1U); right(128,40,b); foot="K1/K2 SEL  EC OK"; break;
    case V17_CAL_REVIEW_MAP: case V17_CAL_REVIEW_ALL:
        for(i=0;i<2;i++) {
            const V17Wheel *w=&s->candidate.wheel[i];
            sprintf(b,"%c M%u%c E%u%c %u",i?'R':'L',(unsigned)w->motor_id+1U,w->drive_polarity<0?'-':'+',(unsigned)w->encoder_id+1U,w->encoder_sign<0?'-':'+',(unsigned)w->cpr);
            text(0,16+8*(int)i,b);
        }
        sprintf(b,"L %s / R %s",(s->cal_passed&1U)?"OK":"--",(s->cal_passed&2U)?"OK":"--"); text(0,32,b);
        text(0,48,step==V17_CAL_REVIEW_MAP?(p->choice?"> ENC CAL":"> SKIP ENC"):(p->choice?"> APPLY":"> CANCEL"));
        foot="K1/K2 SEL  EC OK"; break;
    case V17_CAL_ENC_L_READY: case V17_CAL_ENC_R_READY:
        text(0,8,step==V17_CAL_ENC_L_READY?"LEFT ENCODER":"RIGHT ENCODER"); text(0,16,"TURN FORWARD");
        sprintf(b,"> %u TURNS",(unsigned)p->turns); text(0,32,b); foot="EC: START"; break;
    case V17_CAL_ENC_L_RECORD: case V17_CAL_ENC_R_RECORD:
        text(0,8,step==V17_CAL_ENC_L_RECORD?"TURN LEFT FWD":"TURN RIGHT FWD");
        sprintf(b,"%u TURNS THEN STOP",(unsigned)s->cal_turns); text(0,16,b);
        V17_EncoderRawCounts(raw);
        sprintf(b,"T3 %ld",(long)raw[0]); text(0,32,b);
        sprintf(b,"T4 %ld",(long)raw[1]); text(0,40,b); foot="EC: FINISH"; break;
    case V17_CAL_SAVE: text(0,16,"CONFIG APPLIED"); text(0,32,p->choice?"> SAVE FLASH":"> SAVE LATER"); foot="K1/K2 SEL  EC OK"; break;
    case V17_CAL_CHECK: text(0,8,"CHECK MOTOR/POWER"); text(0,16,"CHECK WIRING"); text(0,40,p->choice?"> RETRY":"> EXIT"); foot="K1/K2 SEL  EC OK"; break;
    case V17_CAL_DONE: text(0,16,"CAL COMPLETE"); text(0,32,"DRIVE NOT ARMED"); foot="EC: EXIT"; break;
    case V17_CAL_ABORT: text(0,16,"CAL ABORTED"); text(0,32,"CHECK FAULT"); foot="EC: EXIT"; break;
    default: text(0,16,"WAIT"); break;
    }
    footer(p,foot);
}
static void menu(const PanelState_t *p,const V17ControlStatus *s,const V17ConfigStatus *cfg)
{
    static const char *const names[]={"CONTROL","WHEEL CAL","ENC INFO","SAVE","RESTORE DEFAULTS"};
    char b[24]; unsigned i;
    switch(p->dialog) {
    case PANEL_MENU:
        header("SETTINGS",s);
        for(i=0;i<5;i++){text(0,8+8*(int)i,i==p->menu_item?">":" ");text(12,8+8*(int)i,names[i]);}
        footer(p,"K1/K2 SEL  EC OK"); break;
    case PANEL_CONTROL:
        header("CONTROL",s); sprintf(b,"LIM %u%%",(unsigned)p->draft_limit/10U); text(0,16,b);
        text(0,32,"MAX 50%"); footer(p,"EC: APPLY HOLD:BACK"); break;
    case PANEL_DIAG:
        header("DIAG",s); sprintf(b,"STOP %08lX",(unsigned long)s->stop_reasons); text(0,8,b);
        sprintf(b,"EPOCH %lu",(unsigned long)s->epoch); text(0,16,b);
        sprintf(b,"CTX %lu",(unsigned long)s->context); text(0,24,b); footer(p,"HOLD EC: BACK"); break;
    default:
        header("CONFIRM",s);
        if(p->dialog==PANEL_SETTINGS_CONFIRM) { text(0,16,"ENTER SETTINGS?"); text(0,32,"WILL DISARM DRIVE"); footer(p,"EC: CONFIRM"); }
        else if(p->dialog==PANEL_FAULT_CONFIRM) { text(0,16,"ACK FAULT?"); text(0,32,"NO AUTO START"); footer(p,"EC: CONFIRM"); }
        else if(p->dialog==PANEL_UNLOCK_CONFIRM) { text(0,16,"UNLOCK STOP?"); text(0,24,"CLEAR CAUSE FIRST"); text(0,40,"NO AUTO START"); footer(p,"HOLD EC: UNLOCK"); }
        else if(p->dialog==PANEL_RESTORE_CONFIRM) { text(0,16,"RESTORE DEFAULTS?"); text(0,32,"DRIVE NOT ARMED"); footer(p,"HOLD EC: RESTORE"); }
        else { text(0,16,"SAVE CONFIG?"); text(0,32,cfg->dirty?"RAM DIRTY":"RAM CLEAN"); footer(p,"EC: SAVE HOLD:BACK"); }
        break;
    }
}
void Ui_Init(void)
{
    next=count=0; pending=row=retry=0;
    ready=Oled_Init(&hi2c1)==HAL_OK;
}
void Ui_Service10ms(void)
{
    if(!pending || !ready) return;
    if(Panel_State()->generation!=frame_gen) { pending=0; return; }
    if(Oled_UpdatePage(row)!=HAL_OK) {
        ready=pending=0; Panel_DisplayResult(frame_gen,frame_context,0); return;
    }
    if(++row==8U) { pending=0; Panel_DisplayResult(frame_gen,frame_context,1); }
}
void Ui_Task100ms(void)
{
    V17ControlStatus s; V17ConfigStatus cfg; V17EncoderStatus e; V17PowerStatus pw;
    const PanelState_t *p=Panel_State();
    uint32_t now=HAL_GetTick();
    V17_GetControl(&s); V17_GetConfig(&cfg); V17_GetEncoder(&e); V17_GetPower(&pw);
    record(now,&s);
    if(!ready) {
        if(++retry>=10U) {retry=0;ready=Oled_Init(&hi2c1)==HAL_OK;}
        return;
    }
    if(pending) return; /* never tear a frame during page transfer */
    Oled_Clear();
    if(s.mode==V17_CAL || p->cal_terminal) cal(p,&s);
    else if(p->dialog==PANEL_ENC) enc(p,&s,&cfg,&e,now);
    else if(p->dialog!=PANEL_BROWSE) menu(p,&s,&cfg);
    else switch(p->page) {
    case PANEL_CAR: car(p,&s,&cfg,&pw,now); break;
    case PANEL_MOTOR: motor(p,&s,&cfg,&e,now); break;
    case PANEL_PWM: history(p,&s,&cfg,now); break;
    case PANEL_POWER: powers(p,&s,&pw,now); break;
    default: link(p,&s); break;
    }
    frame_gen=p->generation; frame_context=s.context; row=0; pending=1;
}
