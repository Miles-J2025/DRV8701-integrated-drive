#include "vehicle_control.h"
#include "vehicle_v17_contract.h"
#include "app_config.h"
#include "bsp_motor.h"
#include "bsp_fault.h"
#include "bsp_input.h"
#include "fault_manager.h"
#include "communication.h"
#include "stm32f1xx_hal.h"
#include <string.h>

static V17ControlStatus s;
static V17Config cfg;
static uint32_t last_rx, last_drive, last_tick, pulse_at;
static uint32_t stop_at[2];
static int8_t stop_dir[2];
static int16_t physical[2], throttle, steering;
static uint8_t rx_seen, drive_seen, last_centered, ready, pulse_wheel, link_lost;
static int32_t enc_start[2];
static uint32_t enc_context, cal_at, max_gap, overrun_count;
static uint8_t pulse_attempts[2];

static uint32_t enter(void) { uint32_t p=__get_PRIMASK(); __disable_irq(); return p; }
static void leave(uint32_t p) { __set_PRIMASK(p); }
static int32_t mag(int32_t x) { return x<0?-x:x; }
static int16_t clip(int32_t x, uint16_t n) { return x>(int32_t)n?(int16_t)n:x<-(int32_t)n?-(int16_t)n:(int16_t)x; }
static uint8_t structure_ok(const V17Config *v)
{
    unsigned i;
    if (v->remote_limit>500U || v->wheel[0].motor_id==v->wheel[1].motor_id ||
        v->wheel[0].encoder_id==v->wheel[1].encoder_id ||
        (v->wheel_verified & ~3U) || (v->encoder_verified & ~3U)) return 0;
    for(i=0;i<2;i++) {
        const V17Wheel *w=&v->wheel[i];
        if(w->motor_id>1U || w->encoder_id>1U ||
           (w->drive_polarity!=1 && w->drive_polarity!=-1) ||
           (w->encoder_sign!=1 && w->encoder_sign!=-1) ||
           ((v->encoder_verified & (1U<<i)) && !w->cpr)) return 0;
    }
    return 1;
}
static uint8_t same_config(const V17Config *a,const V17Config *b)
{
    unsigned i;
    if(a->remote_limit!=b->remote_limit || a->wheel_verified!=b->wheel_verified ||
       a->encoder_verified!=b->encoder_verified) return 0;
    for(i=0;i<2;i++) {
        const V17Wheel *x=&a->wheel[i], *y=&b->wheel[i];
        if(x->motor_id!=y->motor_id || x->encoder_id!=y->encoder_id ||
           x->drive_polarity!=y->drive_polarity || x->encoder_sign!=y->encoder_sign ||
           x->cpr!=y->cpr) return 0;
    }
    return 1;
}
static void context_next(void)
{
    ++s.context;
    BspInput_InvalidateConfirmations();
}
static void zero_locked(uint32_t now)
{
    unsigned i;
    for(i=0;i<2;i++) {
        if(physical[i]) { stop_dir[i]=physical[i]>0?1:-1; stop_at[i]=now; }
        physical[i]=0;
        s.applied_lr[i]=s.target_lr[i]=0;
    }
    BspMotor_EmergencyStop();
}
static void revoke_locked(V17Mode mode, uint32_t now)
{
    s.permit=V17_NONE;
    ++s.epoch;
    s.mode=mode;
    last_centered=0;
    drive_seen=0;
    throttle=steering=0;
    zero_locked(now);
    context_next();
}
void V17_StopFromISR(uint32_t reasons)
{
    uint32_t p=enter();
    if (s.mode!=V17_LOCKED || (reasons & ~s.stop_reasons)) {
        if(s.mode==V17_CAL) {
            if(reasons!=V17_STOP_CAL_EXIT) { s.cal_step=V17_CAL_ABORT; s.stop_reasons|=V17_STOP_CAL_ABORT; }
            s.candidate=cfg; s.cal_passed=0;
        }
        if((reasons&V17_STOP_OVERRUN) && !(s.stop_reasons&V17_STOP_OVERRUN)) ++overrun_count;
        s.stop_reasons|=reasons;
        revoke_locked(V17_LOCKED,HAL_GetTick());
    } else {
        s.permit=V17_NONE;
        zero_locked(HAL_GetTick());
    }
    leave(p);
}
static uint8_t is_centered(uint32_t now)
{
    return last_centered && rx_seen && now-last_rx<APP_VEHICLE_REMOTE_TIMEOUT_MS;
}
static uint8_t radio_recent(uint32_t now) { return rx_seen && now-last_rx<APP_VEHICLE_REMOTE_TIMEOUT_MS; }
static uint8_t stopped(void) { return physical[0]==0 && physical[1]==0; }
static uint8_t safe_inputs(void)
{
    return !BspFault_ReadActive() && !FaultManager_InhibitMask() &&
        !(BspInput_GetHeld() & BSP_INPUT_KEY4);
}
static uint32_t safety_reason(uint32_t now)
{
    uint32_t reason=0;
    if(BspInput_GetHeld() & BSP_INPUT_KEY4) reason|=V17_STOP_KEY;
    if(BspFault_ReadActive() || FaultManager_InhibitMask()) reason|=V17_STOP_DRIVER;
    if(s.permit==V17_CAL_PULSE && now-last_tick>=APP_V17_CONTROL_DEADLINE_MS) reason|=V17_STOP_OVERRUN;
    if(s.permit==V17_REMOTE_DRIVE && (!drive_seen || now-last_drive>=APP_VEHICLE_REMOTE_TIMEOUT_MS)) reason|=V17_STOP_LINK;
    if(s.mode==V17_CAL && now-cal_at>=APP_V17_CAL_SESSION_MS) reason|=V17_STOP_CAL_ABORT;
    return reason;
}
/* Ordinary loss of valid control is recoverable: zero locally, wait for
 * a new real neutral packet. Never convert a telemetry gap to an E-stop. */
static void stop_for_reason(uint32_t reason,uint32_t now)
{
    if(reason & V17_STOP_LINK) link_lost=1;
    if(reason & ~V17_STOP_LINK) V17_StopFromISR(reason & ~V17_STOP_LINK);
    else if(reason & V17_STOP_LINK) revoke_locked(V17_STANDBY,now);
}
void VehicleControl_InputOverflowFromISR(void)
{
    uint32_t p=enter();
    if(s.mode==V17_CAL) V17_StopFromISR(V17_STOP_CAL_ABORT);
    leave(p);
}
void VehicleControl_GetTiming(uint32_t *gap,uint32_t *overruns)
{
    uint32_t p=enter();
    if(gap) *gap=max_gap;
    if(overruns) *overruns=overrun_count;
    leave(p);
}
void VehicleControl_SafetyTick1ms(void)
{
    uint32_t p=enter(), now=HAL_GetTick(), reason;
    if(!ready) { leave(p); return; }
    reason=safety_reason(now);
    if(reason) stop_for_reason(reason,now);
    else if(s.permit==V17_CAL_PULSE && now-pulse_at>=APP_V17_CAL_PULSE_MS) {
        s.permit=V17_NONE;
        ++s.epoch;
        zero_locked(now);
        s.cal_step=pulse_wheel?V17_CAL_R_SETTLE:V17_CAL_L_SETTLE;
        context_next();
    }
    leave(p);
}
static void mix(void)
{
    int32_t l=(int32_t)throttle+steering, r=(int32_t)throttle-steering, peak=1000;
    if(mag(l)>peak) peak=mag(l);
    if(mag(r)>peak) peak=mag(r);
    s.target_lr[0]=(int16_t)((l*1000/peak)*cfg.remote_limit/1000);
    s.target_lr[1]=(int16_t)((r*1000/peak)*cfg.remote_limit/1000);
}
/* One nonzero output path. Called with PRIMASK saved and interrupts masked.
 * Recheck physical inputs and deadlines immediately before both PWM writes. */
static void output_locked(uint32_t now, uint8_t ramp)
{
    int16_t desired[2]={0,0}, next[2];
    uint16_t limit;
    unsigned i;
    const V17Config *v;
    uint32_t reason=safety_reason(now);
    if(reason) { stop_for_reason(reason,HAL_GetTick()); return; }
    if(s.stop_reasons || s.permit==V17_NONE) { zero_locked(now); return; }
    if(s.permit==V17_REMOTE_DRIVE && s.mode==V17_REMOTE) {
        v=&cfg; limit=cfg.remote_limit;
        if(!structure_ok(v) || !limit) {
            V17_StopFromISR(V17_STOP_CONFIG); return;
        }
        mix();
    } else if(s.permit==V17_CAL_PULSE && s.mode==V17_CAL &&
              (s.cal_step==V17_CAL_L_PULSE || s.cal_step==V17_CAL_R_PULSE) &&
              now-pulse_at<APP_V17_CAL_PULSE_MS && APP_V17_ENABLE_CAL_PULSE) {
        v=&s.candidate; limit=APP_V17_CAL_DUTY;
        if(!structure_ok(v)) { V17_StopFromISR(V17_STOP_CONFIG); return; }
        s.target_lr[0]=pulse_wheel?0:(int16_t)limit;
        s.target_lr[1]=pulse_wheel?(int16_t)limit:0;
    } else { V17_StopFromISR(V17_STOP_CAL_ABORT); return; }
    for(i=0;i<2;i++) desired[v->wheel[i].motor_id]=
        clip((int32_t)s.target_lr[i]*v->wheel[i].drive_polarity,limit);
    for(i=0;i<2;i++) {
        int16_t old=physical[i], d=desired[i], x=clip(old,limit);
        if(old && d && ((old>0)!=(d>0))) x=0;
        else {
            if(!old && d && stop_dir[i] && ((d>0)!=(stop_dir[i]>0)) &&
               now-stop_at[i]<APP_MOTOR_REVERSE_DEADTIME_MS) d=0;
            if(ramp) {
                if(x<d) x=(int16_t)((d-x>(int32_t)APP_MOTOR_RAMP_STEP_PERMILLE)?x+(int32_t)APP_MOTOR_RAMP_STEP_PERMILLE:d);
                else if(x>d) x=(int16_t)((x-d>(int32_t)APP_MOTOR_RAMP_STEP_PERMILLE)?x-(int32_t)APP_MOTOR_RAMP_STEP_PERMILLE:d);
            }
        }
        next[i]=clip(x,limit);
    }
    /* If a fault is pending but EXTI has not run, the raw input still inhibits. */
    reason=safety_reason(HAL_GetTick());
    if(reason) { stop_for_reason(reason,HAL_GetTick()); return; }
    for(i=0;i<2;i++) {
        if(physical[i] && !next[i]) { stop_dir[i]=physical[i]>0?1:-1; stop_at[i]=now; }
        if(next[i]) BspMotor_SetOutput((MotorId_t)i,next[i]);
        else BspMotor_Stop((MotorId_t)i);
        physical[i]=next[i];
        reason=safety_reason(HAL_GetTick());
        if(reason) { stop_for_reason(reason,HAL_GetTick()); return; }
    }
    for(i=0;i<2;i++) s.applied_lr[i]=(int16_t)(physical[v->wheel[i].motor_id]*v->wheel[i].drive_polarity);
}
void VehicleControl_Init(void)
{
    V17ConfigStatus data;
    uint32_t p;
    V17_GetConfig(&data);
    p=enter();
    { uint32_t prior=s.stop_reasons; memset(&s,0,sizeof(s)); s.stop_reasons=prior; } memset(physical,0,sizeof(physical)); memset(stop_dir,0,sizeof(stop_dir));
    cfg=data.active; rx_seen=drive_seen=last_centered=link_lost=0; throttle=steering=0;
    s.mode=V17_BOOT; s.context=1; s.epoch=1; s.cal_step=V17_CAL_IDLE;
    max_gap=overrun_count=0;
    last_tick=HAL_GetTick(); zero_locked(last_tick);
    ready=1;
    if(!structure_ok(&cfg)) V17_StopFromISR(V17_STOP_CONFIG);
    if(!safe_inputs()) V17_StopFromISR((BspInput_GetHeld()&BSP_INPUT_KEY4?V17_STOP_KEY:0U)|
                    (BspFault_ReadActive()||FaultManager_InhibitMask()?V17_STOP_DRIVER:0U));
    if(!s.stop_reasons) revoke_locked(V17_STANDBY,last_tick);
    else revoke_locked(V17_LOCKED,last_tick);
    leave(p);
}
void VehicleControl_Task10ms(void)
{
    uint32_t now=HAL_GetTick(), p;
    V17ConfigStatus data;
    VehicleControl_SafetyTick1ms();
    V17_DataTick10ms(now);
    V17_GetConfig(&data);
    p=enter();
    /* No catch-up ramp after a stalled foreground task. */
    if(s.permit==V17_CAL_PULSE && HAL_GetTick()-last_tick>=APP_V17_CONTROL_DEADLINE_MS)
        V17_StopFromISR(V17_STOP_OVERRUN);
    now=HAL_GetTick();
    if(now-last_tick>max_gap) max_gap=now-last_tick;
    last_tick=now;
    if(!structure_ok(&data.active)) V17_StopFromISR(V17_STOP_CONFIG);
    else if(!same_config(&cfg,&data.active)) {
        if(s.permit!=V17_NONE) V17_StopFromISR(V17_STOP_CONFIG);
        cfg=data.active;
    }
    output_locked(now,1);
    leave(p);
}
void VehicleControl_InvalidFrame(void)
{
    uint32_t p=enter();
    last_centered=0;
    leave(p);
}
uint8_t VehicleControl_SetRemoteCommand(int16_t t,int16_t a)
{
    uint32_t now=HAL_GetTick(),p=enter();
    uint8_t centered;
    if(t<-1000 || t>1000 || a<-1000 || a>1000) { VehicleControl_InvalidFrame(); leave(p); return 0; }
    VehicleControl_SafetyTick1ms();
    if(mag(t)<APP_VEHICLE_JOYSTICK_DEADBAND) t=0;
    if(mag(a)<APP_VEHICLE_JOYSTICK_DEADBAND) a=0;
    centered=t==0 && a==0;
    last_rx=now; rx_seen=1;
    last_centered=centered;
    /* v1.6 behavior: a valid neutral command enables ordinary remote control.
     * Default or saved structurally valid mappings work without calibration.
     * No telemetry, ARM transaction or remote boot/session identifier is used. */
    if(s.mode==V17_STANDBY && centered && !s.stop_reasons && safe_inputs() &&
       structure_ok(&cfg) && cfg.remote_limit) {
        s.mode=V17_REMOTE; s.permit=V17_REMOTE_DRIVE;
        ++s.epoch; last_drive=now; drive_seen=1; link_lost=0;
        throttle=steering=0; context_next();
    } else if(s.mode==V17_REMOTE && s.permit==V17_REMOTE_DRIVE && !s.stop_reasons) {
        last_drive=now; drive_seen=1; throttle=t; steering=a; mix();
    }
    leave(p);
    return 1;
}
static uint8_t decode(uint8_t code,int16_t *a)
{
    if(code<=5U) *a=(int16_t)code*200;
    else if(code>=0x11U && code<=0x15U) *a=-(int16_t)(code-0x10U)*200;
    else return 0;
    return 1;
}
uint8_t VehicleControl_DecodeJoystick(const uint8_t *b,uint8_t n,int16_t *t,int16_t *a)
{
    if(!b || !t || !a || n!=4U || !decode(b[APP_RC_THROTTLE_BYTE],t) ||
       !decode(b[APP_RC_STEERING_BYTE],a)) return 0;
    *t*=APP_RC_THROTTLE_SIGN; *a*=APP_RC_STEERING_SIGN; return 1;
}
uint8_t VehicleControl_SetJoystickPacket(const uint8_t *b,uint8_t n)
{
    int16_t t,a;
    if(!VehicleControl_DecodeJoystick(b,n,&t,&a)) { VehicleControl_InvalidFrame(); return 0; }
    return VehicleControl_SetRemoteCommand(t,a);
}
static void step(V17CalStep next) { s.cal_step=next; context_next(); }
static uint8_t confirm(int32_t v) { return v==1 && !BspInput_GetHeld(); }
/* DataApply must be a bounded RAM transaction, never a Flash write or
 * peripheral call. Keep the final epoch check and application indivisible
 * with respect to safety interrupts. Its execution time requires measurement. */
static V17Result apply_config(const V17Config *v,uint32_t epoch)
{
    V17Result result;
    uint32_t p=enter();
    if(s.epoch!=epoch || s.stop_reasons || !safe_inputs()) result=V17_LOCKED_RESULT;
    else {
        result=V17_DataApply(v);
        if(result==V17_OK) cfg=*v;
    }
    leave(p);
    return result;
}
/* All dangerous requests bind to the context captured by the UI, not a
 * context obtained when processing a previously queued event. */
V17Result V17_Request(V17Action a,int32_t v,uint32_t context)
{
    uint32_t p=enter(), now=HAL_GetTick(), epoch;
    V17Result result=V17_REJECTED;
    V17Config candidate;
    uint8_t w, tmp;
    int8_t sign;
    int32_t end[2];
    VehicleControl_SafetyTick1ms();
    if(a!=V17_DISARM && context!=s.context) { result=V17_STALE; goto done; }
    if(a==V17_DISARM) {
        if(s.mode==V17_CAL) V17_StopFromISR(V17_STOP_CAL_EXIT);
        else if(s.mode!=V17_LOCKED) revoke_locked(V17_STANDBY,now);
        result=V17_OK; goto done;
    }
    if(a==V17_FAULT_CLEAR) {
        if(s.mode!=V17_LOCKED || !FaultManager_Clear()) { result=V17_FAULT_ACTIVE; goto done; }
        result=V17_OK; goto done;
    }
    if(a==V17_UNLOCK) {
        if(s.mode!=V17_LOCKED || v!=1 || !BspInput_TakeUnlockGesture() || !safe_inputs() ||
           (s.stop_reasons&(V17_STOP_OVERRUN|V17_STOP_CONFIG)) ||
           (radio_recent(now)&&!is_centered(now))) goto done;
        s.stop_reasons=0; s.cal_step=V17_CAL_IDLE; revoke_locked(V17_STANDBY,now);
        result=V17_OK; goto done;
    }
    if(s.mode==V17_LOCKED && !(a==V17_RESTORE_DEFAULTS &&
       (s.stop_reasons&V17_STOP_CONFIG))) { result=V17_LOCKED_RESULT; goto done; }
    if(!safe_inputs()) { result=V17_FAULT_ACTIVE; goto done; }
    switch(a) {
    case V17_ARM:
        /* Reserved ABI value; ordinary driving is not an authorization request. */
        result=V17_REJECTED; break;
    case V17_LIMIT:
        if(v<0 || v>500) { result=V17_INVALID; break; }
        if(s.mode!=V17_STANDBY && s.mode!=V17_REMOTE && s.mode!=V17_MAINT) break;
        if(v>cfg.remote_limit && (!stopped() ||
           (radio_recent(now)&&!is_centered(now)))) { result=V17_NOT_CENTERED; break; }
        if(v==cfg.remote_limit) { result=V17_OK; break; }
        candidate=cfg; candidate.remote_limit=(uint16_t)v;
        if(!v || v>cfg.remote_limit) revoke_locked(V17_STANDBY,now);
        /* Clamp hardware before publishing a smaller active limit. */
        if(v<cfg.remote_limit && s.permit==V17_REMOTE_DRIVE) {
            cfg.remote_limit=(uint16_t)v; output_locked(now,0);
        }
        epoch=s.epoch; leave(p); result=apply_config(&candidate,epoch); p=enter();
        if(s.epoch!=epoch || s.stop_reasons) result=V17_LOCKED_RESULT;
        if(result!=V17_OK && s.mode!=V17_LOCKED) V17_StopFromISR(V17_STOP_CONFIG);
        break;
    case V17_ENTER_MAINT:
    case V17_CAL_BEGIN:
        if(!confirm(v) || (s.mode!=V17_STANDBY && s.mode!=V17_REMOTE &&
            s.mode!=V17_MAINT)) break;
        if(radio_recent(now)&&!is_centered(now)) { result=V17_NOT_CENTERED; break; }
        revoke_locked(a==V17_CAL_BEGIN?V17_CAL:V17_MAINT,now);
        if(a==V17_CAL_BEGIN) {
            s.candidate=cfg; s.candidate.wheel_verified=0; s.cal_passed=0;
            cal_at=now; pulse_attempts[0]=pulse_attempts[1]=0; step(V17_CAL_SAFE);
        }
        result=V17_OK; break;
    case V17_LEAVE_MAINT:
        if(s.mode==V17_MAINT) { revoke_locked(V17_STANDBY,now); result=V17_OK; }
        break;
    case V17_CAL_CONFIRM_SAFE:
        if(s.mode==V17_CAL && s.cal_step==V17_CAL_SAFE && confirm(v) && stopped()) {
            step(V17_CAL_L_READY); result=V17_OK;
        } break;
    case V17_CAL_TEST:
        if(s.mode!=V17_CAL || !confirm(v) || !stopped() ||
           (s.cal_step!=V17_CAL_L_READY && s.cal_step!=V17_CAL_R_READY)) break;
        if(!APP_V17_ENABLE_CAL_PULSE) { result=V17_REJECTED; break; }
        if(!structure_ok(&s.candidate)) { result=V17_INVALID; break; }
        pulse_wheel=s.cal_step==V17_CAL_R_READY;
        if(stop_dir[s.candidate.wheel[pulse_wheel].motor_id] &&
           now-stop_at[s.candidate.wheel[pulse_wheel].motor_id]<APP_MOTOR_REVERSE_DEADTIME_MS) {
            result=V17_BUSY; break;
        }
        if(pulse_attempts[pulse_wheel]>=APP_V17_CAL_MAX_ATTEMPTS) {
            V17_StopFromISR(V17_STOP_CAL_ABORT); result=V17_LOCKED_RESULT; break;
        }
        ++pulse_attempts[pulse_wheel];
        pulse_at=now; s.permit=V17_CAL_PULSE; ++s.epoch;
        step(pulse_wheel?V17_CAL_R_PULSE:V17_CAL_L_PULSE); result=V17_OK; break;
    case V17_CAL_SETTLED:
        if(s.mode==V17_CAL && confirm(v) && stopped() &&
           (s.cal_step==V17_CAL_L_SETTLE || s.cal_step==V17_CAL_R_SETTLE)) {
            step(s.cal_step==V17_CAL_L_SETTLE?V17_CAL_L_WHICH:V17_CAL_R_WHICH); result=V17_OK;
        } break;
    case V17_CAL_WHICH:
        if(s.mode!=V17_CAL || !stopped() || BspInput_GetHeld() ||
           (s.cal_step!=V17_CAL_L_WHICH && s.cal_step!=V17_CAL_R_WHICH) || v<0 || v>4) break;
        w=s.cal_step==V17_CAL_R_WHICH;
        if(v==w) step(w?V17_CAL_R_DIR:V17_CAL_L_DIR);
        else if(!w && v==V17_WHICH_RIGHT) {
            tmp=s.candidate.wheel[0].motor_id; s.candidate.wheel[0].motor_id=s.candidate.wheel[1].motor_id;
            s.candidate.wheel[1].motor_id=tmp;
            sign=s.candidate.wheel[0].drive_polarity; s.candidate.wheel[0].drive_polarity=s.candidate.wheel[1].drive_polarity;
            s.candidate.wheel[1].drive_polarity=sign;
            s.cal_passed=0; step(V17_CAL_L_READY);
        } else { s.cal_passed=0; step(V17_CAL_CHECK); }
        result=V17_OK; break;
    case V17_CAL_DIR:
        if(s.mode!=V17_CAL || !stopped() || BspInput_GetHeld() ||
           (s.cal_step!=V17_CAL_L_DIR && s.cal_step!=V17_CAL_R_DIR) || v<0 || v>2) break;
        w=s.cal_step==V17_CAL_R_DIR;
        if(v==V17_DIR_FORWARD) { pulse_attempts[w]=0; s.cal_passed|=(uint8_t)(1U<<w); step(w?V17_CAL_REVIEW_MAP:V17_CAL_R_READY); }
        else if(v==V17_DIR_REVERSE) {
            s.candidate.wheel[w].drive_polarity=(int8_t)-s.candidate.wheel[w].drive_polarity;
            s.cal_passed&=(uint8_t)~(1U<<w); step(w?V17_CAL_R_READY:V17_CAL_L_READY);
        } else { s.cal_passed=0; step(V17_CAL_CHECK); }
        result=V17_OK; break;
    case V17_CAL_ENC_SELECT:
        if(s.mode==V17_CAL && s.cal_step==V17_CAL_REVIEW_MAP && s.cal_passed==3U &&
           !BspInput_GetHeld() && (v==0 || v==1)) {
            s.candidate.wheel_verified=3;
            /* Wheel rewiring can invalidate an earlier encoder calibration. */
            if(v || s.candidate.wheel[0].motor_id!=cfg.wheel[0].motor_id ||
               s.candidate.wheel[1].motor_id!=cfg.wheel[1].motor_id ||
               s.candidate.wheel[0].drive_polarity!=cfg.wheel[0].drive_polarity ||
               s.candidate.wheel[1].drive_polarity!=cfg.wheel[1].drive_polarity) {
                s.candidate.encoder_verified=0;
                s.candidate.wheel[0].cpr=s.candidate.wheel[1].cpr=0;
            }
            step(v?V17_CAL_ENC_L_READY:V17_CAL_REVIEW_ALL); result=V17_OK;
        } break;
    case V17_CAL_ENC_START:
        if(s.mode!=V17_CAL || !stopped() || BspInput_GetHeld() || v<1 || v>10 ||
           (s.cal_step!=V17_CAL_ENC_L_READY && s.cal_step!=V17_CAL_ENC_R_READY)) break;
        w=s.cal_step==V17_CAL_ENC_R_READY;
        epoch=s.epoch; leave(p); V17_EncoderRawCounts(end); p=enter();
        if(epoch!=s.epoch || context!=s.context) { result=V17_STALE; break; }
        enc_start[0]=end[0]; enc_start[1]=end[1]; s.cal_turns=(uint8_t)v;
        step(w?V17_CAL_ENC_R_RECORD:V17_CAL_ENC_L_RECORD); enc_context=s.context;
        result=V17_OK; break;
    case V17_CAL_ENC_FINISH:
        if(s.mode!=V17_CAL || !confirm(v) || enc_context!=s.context ||
           (s.cal_step!=V17_CAL_ENC_L_RECORD && s.cal_step!=V17_CAL_ENC_R_RECORD)) break;
        w=s.cal_step==V17_CAL_ENC_R_RECORD; candidate=s.candidate;
        epoch=s.epoch; leave(p);
        V17_EncoderRawCounts(end);
        result=V17_EncoderCandidate(enc_start,end,s.cal_turns,w?candidate.wheel[0].encoder_id:255U,&candidate.wheel[w]);
        p=enter();
        if(epoch!=s.epoch || context!=s.context) { result=V17_STALE; break; }
        if(result==V17_OK) {
            candidate.encoder_verified|=(uint8_t)(1U<<w);
            if(w && !structure_ok(&candidate)) { result=V17_INVALID; break; }
            s.candidate=candidate; step(w?V17_CAL_REVIEW_ALL:V17_CAL_ENC_R_READY);
        } else step(w?V17_CAL_ENC_R_READY:V17_CAL_ENC_L_READY);
        break;
    case V17_CAL_APPLY:
        if(s.mode!=V17_CAL || s.cal_step!=V17_CAL_REVIEW_ALL || !confirm(v) ||
           !stopped() || s.cal_passed!=3U || !structure_ok(&s.candidate)) break;
        candidate=s.candidate; epoch=s.epoch;
        leave(p); result=apply_config(&candidate,epoch); p=enter();
        if(s.epoch!=epoch || context!=s.context || s.stop_reasons) result=V17_LOCKED_RESULT;
        else if(result==V17_OK) step(V17_CAL_SAVE);
        break;
    case V17_SAVE:
        if(!confirm(v) || !stopped() ||
          (s.mode!=V17_STANDBY && s.mode!=V17_MAINT &&
           !(s.mode==V17_CAL && s.cal_step==V17_CAL_SAVE))) break;
        revoke_locked(s.mode,now); epoch=s.epoch;
        leave(p); result=V17_DataSave(); p=enter();
        if(s.epoch!=epoch || s.stop_reasons) result=V17_LOCKED_RESULT;
        else if(s.mode==V17_CAL && result==V17_OK) {
            s.cal_step=V17_CAL_DONE; revoke_locked(V17_MAINT,HAL_GetTick());
        } break;
    case V17_CAL_CANCEL:
        if(s.mode==V17_CAL) {
            /* SAVE LATER retains applied RAM parameters; no fault or false abort. */
            s.cal_step=s.cal_step==V17_CAL_SAVE?V17_CAL_DONE:V17_CAL_ABORT;
            s.candidate=cfg;
            revoke_locked(V17_MAINT,now);
            result=V17_OK;
        }
        break;
    case V17_CAL_RETRY:
        if(s.mode==V17_CAL && s.cal_step==V17_CAL_CHECK && confirm(v)) {
            s.cal_passed=0; step(V17_CAL_SAFE); result=V17_OK;
        } break;
    case V17_RESTORE_DEFAULTS:
        if(v!=1 || !BspInput_TakeUnlockGesture() || !stopped() ||
           (s.mode!=V17_MAINT && s.mode!=V17_STANDBY && !(s.stop_reasons&V17_STOP_CONFIG))) break;
        revoke_locked(s.mode,now); epoch=s.epoch; leave(p);
        V17_DataDefaults(&candidate);
        p=enter();
        if(epoch!=s.epoch || !safe_inputs()) { result=V17_LOCKED_RESULT; break; }
        result=structure_ok(&candidate)?V17_DataApply(&candidate):V17_INVALID;
        if(result==V17_OK) {
            cfg=candidate;
            s.stop_reasons&=~V17_STOP_CONFIG;
            if(!s.stop_reasons) revoke_locked(V17_STANDBY,now);
        } break;
    default: result=V17_INVALID; break;
    }
done:
    s.last_result=result;
    leave(p);
    return result;
}
void V17_GetControl(V17ControlStatus *out)
{
    uint32_t p, now;
    if(!out) return;
    p=enter(); now=HAL_GetTick(); *out=s;
    out->rx_age_ms=rx_seen?now-last_rx:UINT32_MAX;
    out->drive_age_ms=drive_seen?now-last_drive:UINT32_MAX;
    out->sample_ms=now; out->rx_valid=radio_recent(now);
    out->held_keys=BspInput_GetHeld(); out->radio_ready=Communication_IsRadioReady();
    out->active_faults=BspFault_ReadActive(); out->latched_faults=FaultManager_GetLatched();
    leave(p);
}
/* Legacy read/stop compatibility: explicit STOP zeros output and waits for neutral. */
void VehicleControl_EnterLocal(void) { VehicleControl_Stop(); }
void VehicleControl_SetDirectionSetup(uint8_t active) { (void)active; VehicleControl_Stop(); }
uint8_t VehicleControl_InDirectionSetup(void) { return s.mode==V17_CAL; }
uint8_t VehicleControl_WaitingForNeutral(void) { return s.mode!=V17_REMOTE; }
void VehicleControl_Stop(void) { (void)V17_Request(V17_DISARM,1,0); }
void VehicleControl_EmergencyStop(void) { V17_StopFromISR(V17_STOP_ESTOP); }
void VehicleControl_ClearEmergencyStop(void) { /* no legacy unlock */ }
void VehicleControl_SetSpeedLimit(uint16_t permille) { (void)permille; /* use V17_Request */ }
void VehicleControl_GetStatus(VehicleStatus_t *out)
{
    V17ControlStatus t;
    uint32_t p;
    if(!out) return;
    p=enter(); V17_GetControl(&t);
    out->mode=t.mode==V17_REMOTE?VEHICLE_MODE_REMOTE:VEHICLE_MODE_LOCAL;
    out->throttle=throttle; out->steering=steering;
    out->left_output=t.applied_lr[0]; out->right_output=t.applied_lr[1];
    out->speed_limit=cfg.remote_limit;
    out->link_age_ms=t.rx_age_ms>UINT16_MAX?UINT16_MAX:(uint16_t)t.rx_age_ms;
    out->link_lost=link_lost; out->estop_latched=t.stop_reasons!=0;
    leave(p);
}
uint8_t VehicleControl_IsRemoteLinkOk(void) { return s.mode==V17_REMOTE && !s.stop_reasons; }
uint8_t VehicleControl_IsEmergencyStopped(void) { return s.stop_reasons!=0; }
