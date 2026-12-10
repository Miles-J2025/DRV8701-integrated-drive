#include "motor_control.h"
#include "vehicle_control.h"
#include "vehicle_v17_contract.h"
#include <string.h>
/* Compatibility readers and stop-only entry points. VehicleControl owns PWM. */
void MotorControl_Init(void) { BspMotor_StopAll(); }
void MotorControl_Task10ms(void) {}
void MotorControl_Run(MotorId_t id) { (void)id; }
void MotorControl_Stop(MotorId_t id) { (void)id; VehicleControl_Stop(); }
void MotorControl_StopAll(void) { VehicleControl_Stop(); }
void MotorControl_StopAllImmediate(void) { VehicleControl_Stop(); }
void MotorControl_RestoreLocalPresets(void) {}
void MotorControl_Toggle(MotorId_t id) { (void)id; }
void MotorControl_Reverse(MotorId_t id) { (void)id; }
void MotorControl_SetDuty(MotorId_t id,uint16_t duty) { (void)id; (void)duty; }
void MotorControl_CommandSigned(MotorId_t id,int16_t duty) { (void)id; (void)duty; }
HAL_StatusTypeDef MotorControl_SetSpeed(MotorId_t id,int32_t rpm) { (void)id; (void)rpm; return HAL_ERROR; }
void MotorControl_SetFaultMask(uint8_t mask) { if(mask) V17_StopFromISR(V17_STOP_DRIVER); }
void MotorControl_SetSafetyInhibit(uint8_t inhibit) { if(inhibit) VehicleControl_Stop(); }
void MotorControl_GetStatus(MotorId_t id,MotorStatus_t *out)
{
    V17ControlStatus v;
    V17EncoderStatus e;
    if(id>=MOTOR_COUNT || !out) return;
    V17_GetControl(&v); V17_GetEncoder(&e);
    memset(out,0,sizeof(*out));
    out->output_permille=v.applied_lr[id];
    out->duty_permille=(uint16_t)(v.target_lr[id]<0?-v.target_lr[id]:v.target_lr[id]);
    out->direction=v.target_lr[id]<0?-1:1;
    out->run_requested=v.target_lr[id]!=0;
    out->state=v.active_faults||v.latched_faults?MOTOR_STATE_FAULT:
        out->output_permille?MOTOR_STATE_RUNNING:MOTOR_STATE_STOPPED;
    out->encoder_count=e.count[id];
    out->speed_rpm=(e.rpm_valid&(1U<<id))?e.rpm[id]:0;
}
