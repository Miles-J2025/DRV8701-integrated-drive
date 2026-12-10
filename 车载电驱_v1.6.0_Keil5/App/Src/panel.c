#include "panel.h"
#include "bsp_input.h"
#include "ui.h"
#include <string.h>

static PanelState_t p;
static uint8_t gate, pressed, shown, reset_queue, initialized;
static V17Mode old_mode;
static V17CalStep old_step;
static uint32_t old_stop;
static uint8_t old_fault;
static void invalidate(void)
{
    ++p.generation;
    gate = pressed = shown = 0;
    reset_queue = 1;
}
static void clear_edit(void) { p.editing = 0; p.focus = 0; }
static void sync(const V17ControlStatus *s)
{
    if (!initialized || p.context != s->context || old_mode != s->mode ||
        old_step != s->cal_step || old_stop != s->stop_reasons ||
        old_fault != (uint8_t)(s->active_faults | s->latched_faults)) {
        clear_edit();
        if (!initialized || old_step != s->cal_step) {
            p.cal_terminal = s->cal_step == V17_CAL_DONE || s->cal_step == V17_CAL_ABORT;
            p.choice = (s->cal_step == V17_CAL_L_WHICH || s->cal_step == V17_CAL_R_WHICH) ?
                V17_WHICH_UNSURE : (s->cal_step == V17_CAL_L_DIR || s->cal_step == V17_CAL_R_DIR) ?
                V17_DIR_UNSURE : 0;
            p.turns = 5;
        }
        if (s->mode == V17_LOCKED || s->stop_reasons || s->active_faults) {
            p.dialog = PANEL_BROWSE;
            clear_edit();
        } else if (s->mode == V17_CAL) {
            p.dialog = PANEL_BROWSE;
            clear_edit();
        } else if (s->mode != V17_MAINT && p.dialog == PANEL_MENU) {
            p.dialog = PANEL_BROWSE;
        }
        p.context = s->context;
        old_mode = s->mode; old_step = s->cal_step;
        old_stop = s->stop_reasons;
        old_fault = (uint8_t)(s->active_faults | s->latched_faults);
        initialized = 1;
        invalidate();
    }
}
void Panel_Init(void)
{
    memset(&p, 0, sizeof(p));
    p.selected = MOTOR_1;
    p.window_index = p.draft_window = 1;
    p.turns = 5;
    initialized = 0;
    invalidate();
}
const PanelState_t *Panel_State(void) { return &p; }
void Panel_DisplayResult(uint32_t generation, uint32_t context, uint8_t ok)
{
    if (!ok) { shown = gate = pressed = 0; return; }
    if (generation == p.generation && context == p.context) shown = 1;
}
static V17Result request(V17Action a, int32_t value)
{
    /* All authority, safety conditions and mutations belong to A/B. */
    p.result = V17_Request(a, value, p.context);
    invalidate();
    return p.result;
}
static uint8_t wrap(uint8_t n, int step, uint8_t count)
{
    int v = ((int)n + step) % count;
    return (uint8_t)(v < 0 ? v + count : v);
}
static void focus_next(const V17ControlStatus *s)
{
    V17ConfigStatus cfg;
    uint8_t count = p.page == PANEL_CAR ? (s->mode == V17_LOCKED ? 2 : 3) :
                    p.page == PANEL_MOTOR ? 3 : p.page == PANEL_PWM ? 2 :
                    p.page == PANEL_LINK ? (s->mode == V17_LOCKED ? 4 : 2) : 1;
    p.focus = wrap(p.focus, 1, count);
    p.result = V17_OK;
    p.editing = 0;
    if (p.page == PANEL_CAR && p.focus == 1) {
        V17_GetConfig(&cfg); p.draft_limit = cfg.active.remote_limit; p.draft_generation = cfg.generation;
    }
    if (p.page == PANEL_PWM && p.focus == 1) p.draft_window = p.window_index;
    invalidate();
}
static void limit_apply(void)
{
    V17ConfigStatus cfg;
    V17_GetConfig(&cfg);
    if (cfg.generation != p.draft_generation) { p.result = V17_STALE; invalidate(); }
    else request(V17_LIMIT,p.draft_limit);
    V17_GetConfig(&cfg);
    p.draft_limit = cfg.active.remote_limit; p.draft_generation = cfg.generation; p.editing = 0;
}
static void adjust(int step)
{
    int value = (int)p.draft_limit + step * 10;
    p.draft_limit = (uint16_t)(value < 0 ? 0 : value > 500 ? 500 : value);
    p.editing = 1;
    p.result = V17_OK;
    invalidate();
}
static void cal_handle(const InputEvent_t *e, const V17ControlStatus *s, uint8_t confirmed)
{
    V17CalStep st = s->cal_step;
    int step = e->type == INPUT_TURN ? e->step :
        e->type == INPUT_CLICK && e->key == BSP_INPUT_KEY1 ? -1 :
        e->type == INPUT_CLICK && (e->key == BSP_INPUT_KEY2 || e->key == BSP_INPUT_KEY3) ? 1 : 0;
    if (e->type == INPUT_HOLD && e->key == BSP_INPUT_EC_KEY && confirmed) {
        request(V17_CAL_CANCEL, 1); return;
    }
    if (step) {
        if (st == V17_CAL_L_WHICH || st == V17_CAL_R_WHICH) p.choice = wrap(p.choice, step, 5);
        else if (st == V17_CAL_L_DIR || st == V17_CAL_R_DIR) p.choice = wrap(p.choice, step, 3);
        else if (st == V17_CAL_ENC_L_READY || st == V17_CAL_ENC_R_READY) {
            int n = (int)p.turns + step; p.turns = (uint8_t)(n < 1 ? 1 : n > 10 ? 10 : n);
        } else if (st == V17_CAL_REVIEW_MAP || st == V17_CAL_SAVE || st == V17_CAL_CHECK ||
                   st == V17_CAL_REVIEW_ALL) p.choice = wrap(p.choice, step, 2);
        else return;
        p.result = V17_OK; invalidate(); return;
    }
    if (!confirmed || e->type != INPUT_CLICK || e->key != BSP_INPUT_EC_KEY) return;
    switch (st) {
    case V17_CAL_SAFE: request(V17_CAL_CONFIRM_SAFE,1); break;
    case V17_CAL_L_READY: case V17_CAL_R_READY: request(V17_CAL_TEST,1); break;
    case V17_CAL_L_SETTLE: case V17_CAL_R_SETTLE: request(V17_CAL_SETTLED,1); break;
    case V17_CAL_L_WHICH: case V17_CAL_R_WHICH: request(V17_CAL_WHICH,p.choice); break;
    case V17_CAL_L_DIR: case V17_CAL_R_DIR: request(V17_CAL_DIR,p.choice); break;
    case V17_CAL_REVIEW_MAP: request(V17_CAL_ENC_SELECT,p.choice); break;
    case V17_CAL_ENC_L_READY: case V17_CAL_ENC_R_READY: request(V17_CAL_ENC_START,p.turns); break;
    case V17_CAL_ENC_L_RECORD: case V17_CAL_ENC_R_RECORD: request(V17_CAL_ENC_FINISH,1); break;
    case V17_CAL_REVIEW_ALL: request(p.choice ? V17_CAL_APPLY : V17_CAL_CANCEL,1); break;
    case V17_CAL_SAVE: request(p.choice ? V17_SAVE : V17_CAL_CANCEL,1); break;
    case V17_CAL_CHECK: request(p.choice ? V17_CAL_RETRY : V17_CAL_CANCEL,1); break;
    case V17_CAL_DONE: case V17_CAL_ABORT: request(V17_CAL_CANCEL,1); break;
    default: break; /* pulses have no ordinary confirm action */
    }
}
static void browse(const InputEvent_t *e,const V17ControlStatus *s,uint8_t confirmed)
{
    if (e->type == INPUT_CLICK && (e->key == BSP_INPUT_KEY1 || e->key == BSP_INPUT_KEY2)) {
        p.page = (PanelPage_t)wrap((uint8_t)p.page,e->key == BSP_INPUT_KEY1 ? -1 : 1,PANEL_PAGE_COUNT);
        clear_edit(); p.result = V17_OK; invalidate(); return;
    }
    if (e->type == INPUT_HOLD && e->key == BSP_INPUT_KEY3) {
        clear_edit(); p.dialog = PANEL_SETTINGS_CONFIRM; invalidate(); return;
    }
    if (e->type == INPUT_CLICK && e->key == BSP_INPUT_KEY3) { focus_next(s); return; }
    if (e->type == INPUT_TURN) {
        if (p.page == PANEL_CAR && p.focus == 1) adjust(e->step);
        else if (p.page == PANEL_PWM && p.focus == 1) {
            p.draft_window = wrap(p.draft_window,e->step,4); p.editing = 1; invalidate();
        }
        return;
    }
    if (e->key != BSP_INPUT_EC_KEY || !confirmed) return;
    if (e->type == INPUT_HOLD) { clear_edit(); invalidate(); return; }
    if (e->type != INPUT_CLICK) return;
    switch (p.page) {
    case PANEL_CAR:
        if (p.focus == 1 && p.editing) { limit_apply(); clear_edit(); }
        else if (p.focus == 2) { request(s->mode == V17_REMOTE || s->mode == V17_ARM_WAIT ? V17_DISARM : V17_ARM,1); clear_edit(); }
        break;
    case PANEL_MOTOR:
        if (p.focus == 1) request(V17_CAL_BEGIN,1);
        else if (p.focus == 2) { p.dialog = PANEL_ENC; invalidate(); }
        break;
    case PANEL_PWM:
        if (p.focus == 1) { p.window_index = p.draft_window; clear_edit(); invalidate(); }
        break;
    case PANEL_LINK:
        if (p.focus == 1) p.dialog = PANEL_DIAG;
        else if (p.focus == 2) p.dialog = PANEL_FAULT_CONFIRM;
        else if (p.focus == 3 && s->mode == V17_LOCKED) p.dialog = PANEL_UNLOCK_CONFIRM;
        else break;
        invalidate(); break;
    default: break;
    }
}
static void dialog(const InputEvent_t *e,const V17ControlStatus *s,uint8_t confirmed)
{
    V17ConfigStatus cfg;
    if (p.dialog == PANEL_MENU && e->type == INPUT_CLICK) {
        if (e->key == BSP_INPUT_KEY1 || e->key == BSP_INPUT_KEY2 || e->key == BSP_INPUT_KEY3) {
            p.menu_item = wrap(p.menu_item,e->key == BSP_INPUT_KEY1 ? -1 : 1,5);
            invalidate(); return;
        }
    }
    if (p.dialog == PANEL_CONTROL && e->type == INPUT_TURN) { adjust(e->step); return; }
    if (e->key != BSP_INPUT_EC_KEY || !confirmed) return;
    if (e->type == INPUT_HOLD) {
        if (p.dialog == PANEL_UNLOCK_CONFIRM) request(V17_UNLOCK,1);
        else if (p.dialog == PANEL_RESTORE_CONFIRM) {
            request(V17_RESTORE_DEFAULTS,1); p.dialog = PANEL_MENU; clear_edit(); invalidate(); return;
        } else if (p.dialog == PANEL_MENU) {
            if (request(V17_LEAVE_MAINT,1) != V17_OK) return;
        }
        else if (s->mode == V17_MAINT && p.dialog != PANEL_SETTINGS_CONFIRM) {
            p.dialog = PANEL_MENU; clear_edit(); invalidate(); return;
        }
        p.dialog = PANEL_BROWSE; clear_edit(); invalidate(); return;
    }
    if (e->type != INPUT_CLICK) return;
    switch (p.dialog) {
    case PANEL_SETTINGS_CONFIRM:
        if (request(V17_ENTER_MAINT,1) == V17_OK) { p.dialog = PANEL_MENU; p.menu_item = 0; }
        break;
    case PANEL_MENU:
        if (p.menu_item == 0) { V17_GetConfig(&cfg); p.draft_limit = cfg.active.remote_limit; p.draft_generation = cfg.generation; p.dialog = PANEL_CONTROL; }
        else if (p.menu_item == 1) request(V17_CAL_BEGIN,1);
        else if (p.menu_item == 2) p.dialog = PANEL_ENC;
        else if (p.menu_item == 3) p.dialog = PANEL_SAVE_CONFIRM;
        else p.dialog = PANEL_RESTORE_CONFIRM;
        invalidate(); break;
    case PANEL_CONTROL:
        if (p.editing) limit_apply();
        break;
    case PANEL_SAVE_CONFIRM: request(V17_SAVE,1); p.dialog = PANEL_MENU; break;
    case PANEL_FAULT_CONFIRM: request(V17_FAULT_CLEAR,1); p.dialog = PANEL_BROWSE; break;
    default: break; /* unlock/restore require an independent long press */
    }
}
void Panel_Task(void)
{
    V17ControlStatus s;
    InputEvent_t e;
    unsigned budget = 16;
    V17_GetControl(&s); sync(&s);
    if (reset_queue || (!gate && !pressed)) {
        while (budget-- && BspInput_Pop(&e)) {
            if (e.type == INPUT_RESYNC && s.mode == V17_CAL) request(V17_CAL_CANCEL,1);
        }
        reset_queue = 0;
        if (shown && BspInput_GetHeld() == 0) gate = 1;
        Ui_Service10ms(); return;
    }
    while (budget-- && BspInput_Pop(&e)) {
        uint8_t confirmed = 0;
        V17_GetControl(&s); sync(&s);
        if (e.type == INPUT_RESYNC) {
            if (s.mode == V17_CAL) request(V17_CAL_CANCEL,1);
            clear_edit(); invalidate(); break;
        }
        if (reset_queue) break;
        if (e.key == BSP_INPUT_KEY4) { clear_edit(); invalidate(); break; } /* A owns independent stop */
        if (e.type == INPUT_DOWN && e.key == BSP_INPUT_EC_KEY) {
            pressed = shown && gate && BspInput_GetHeld() == BSP_INPUT_EC_KEY;
            continue;
        }
        if (e.key == BSP_INPUT_EC_KEY && (e.type == INPUT_CLICK || e.type == INPUT_HOLD)) {
            confirmed = pressed && shown && gate &&
                BspInput_GetHeld() == (e.type == INPUT_CLICK ? 0 : BSP_INPUT_EC_KEY);
            pressed = 0;
        }
        if (s.mode == V17_CAL) cal_handle(&e,&s,confirmed);
        else if (p.cal_terminal) {
            if (confirmed && e.key == BSP_INPUT_EC_KEY && (e.type == INPUT_CLICK || e.type == INPUT_HOLD)) {
                p.cal_terminal=0; p.page=PANEL_LINK; clear_edit(); invalidate();
            }
        } else if (p.dialog != PANEL_BROWSE) dialog(&e,&s,confirmed);
        else browse(&e,&s,confirmed);
        if (reset_queue) break;
    }
    Ui_Service10ms();
}
