#include "app.h"
#include "app_config.h"
#include "main.h"
#include "bsp_motor.h"
#include "bsp_encoder.h"
#include "bsp_input.h"
#include "bsp_buzzer.h"
#include "panel.h"
#include "fault_manager.h"
#include "motor_control.h"
#include "parameters.h"
#include "power_monitor.h"
#include "communication.h"
#include "vehicle_control.h"
#include "vehicle_v17_contract.h"
#include "ui.h"

static volatile uint8_t s_input_ready;
static uint32_t s_control_tick, s_power_tick, s_ui_tick;
static uint32_t s_last_fault_tick;
static uint8_t s_sound_armed;

static void App_FaultFeedback(void)
{
    uint32_t now = HAL_GetTick();
    if (FaultManager_GetLatched()) {
        if (s_sound_armed && APP_BUZZER_FAULT_MS)
            (void)BspBuzzer_Beep(APP_BUZZER_FAULT_MS);
        s_sound_armed = 0U;
        s_last_fault_tick = now;
    } else if (FaultManager_InhibitMask()) {
        s_last_fault_tick = now;
    } else if (now - s_last_fault_tick >= 1000U) {
        s_sound_armed = 1U;
    }
}

void App_Init(void)
{
    s_input_ready = 0U;

    BspMotor_Init();
    BspEncoder_Init();
    BspInput_Init();
    HAL_NVIC_SetPriority(SysTick_IRQn,0U,0U);
    s_input_ready = 1U;
    if (BspInput_GetHeld() & BSP_INPUT_KEY4) V17_StopFromISR(V17_STOP_KEY);
    Parameters_Init();
    MotorControl_Init();
    FaultManager_Init();
    VehicleControl_Init();
    MotorControl_SetFaultMask(FaultManager_InhibitMask());
    PowerMonitor_Init();
    Communication_Init();
    Panel_Init();
    Ui_Init();

    BspMotor_StopAll();
    s_last_fault_tick = HAL_GetTick();
    s_control_tick = s_power_tick = s_ui_tick = s_last_fault_tick;
    s_sound_armed = 0U;
}

void App_Run(void)
{
    uint32_t now = HAL_GetTick();

    if (now - s_control_tick >= APP_CONTROL_PERIOD_MS)
    {
        s_control_tick = now;
        FaultManager_Task10ms();
        MotorControl_SetFaultMask(FaultManager_InhibitMask());
        VehicleControl_Task10ms();
        App_FaultFeedback();
        Communication_Task10ms();
        Panel_Task();
    }

    if (now - s_power_tick >= APP_POWER_MONITOR_PERIOD_MS)
    {
        s_power_tick = now;
        PowerMonitor_Task100ms();
    }
    if (now - s_ui_tick >= APP_UI_PERIOD_MS)
    {
        s_ui_tick = now;
        Ui_Task100ms();
    }
}

void App_1msTick(void)
{
    BspBuzzer_Service1ms();
    if (s_input_ready == 0U)
    {
        return;
    }
    BspInput_Service1ms();
    VehicleControl_SafetyTick1ms();
    BspEncoder_Service1ms();
}

void App_FaultInputChanged(uint16_t gpio_pin)
{
    /* Fault edges must zero outputs even during blocking app initialization. */
    FaultManager_OnInterrupt(gpio_pin);
}

uint8_t App_GetSelectedMotor(void)
{
    /* Legacy accessor: there is no selectable ordinary motor in v1.7. */
    return 0U;
}
