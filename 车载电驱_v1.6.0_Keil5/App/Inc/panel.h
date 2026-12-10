#ifndef DRV8701_PANEL_H
#define DRV8701_PANEL_H
#include <stdint.h>
#include "bsp_motor.h"
#include "vehicle_v17_contract.h"
typedef enum { PANEL_CAR, PANEL_MOTOR, PANEL_PWM, PANEL_POWER, PANEL_LINK, PANEL_PAGE_COUNT } PanelPage_t;
typedef enum { PANEL_BROWSE, PANEL_SETTINGS_CONFIRM, PANEL_MENU, PANEL_CONTROL,
 PANEL_ENC, PANEL_DIAG, PANEL_FAULT_CONFIRM, PANEL_UNLOCK_CONFIRM, PANEL_RESTORE_CONFIRM,
 PANEL_SAVE_CONFIRM } PanelDialog;
typedef struct {
    MotorId_t selected; /* compatibility only; never controls a wheel */
    PanelPage_t page;
    PanelDialog dialog;
    uint8_t focus, menu_item, choice, turns, window_index, draft_window;
    uint16_t draft_limit;
    uint8_t editing, cal_terminal;
    uint32_t generation, context, draft_generation;
    V17Result result;
} PanelState_t;
void Panel_Init(void);
void Panel_Task(void);
const PanelState_t *Panel_State(void);
void Panel_DisplayResult(uint32_t generation, uint32_t context, uint8_t ok);
#endif
