#ifndef VEHICLE_V17_CONTRACT_H
#define VEHICLE_V17_CONTRACT_H
#include <stdint.h>
/* Frozen integration ABI v1. Units: ms, signed permille, mV, mA, mW.
 * Logical index 0=L, 1=R; physical motor/encoder index 0/1.
 * All getters copy to caller storage; foreground only unless explicitly ISR. */
typedef enum { V17_BOOT, V17_STANDBY, V17_ARM_WAIT, V17_REMOTE,
 V17_MAINT, V17_CAL, V17_LOCKED } V17Mode;
typedef enum { V17_NONE, V17_REMOTE_DRIVE, V17_CAL_PULSE } V17Permit;
typedef enum { V17_OK, V17_REJECTED, V17_BUSY, V17_LOCKED_RESULT,
 V17_NOT_CENTERED, V17_NO_LINK, V17_NOT_CALIBRATED, V17_INVALID,
 V17_FAULT_ACTIVE, V17_IO_ERROR, V17_STALE } V17Result;
enum { V17_STOP_KEY=1u, V17_STOP_ESTOP=2u, V17_STOP_DRIVER=4u,
 V17_STOP_LINK=8u, V17_STOP_OVERRUN=16u, V17_STOP_CONFIG=32u,
 V17_STOP_CAL_EXIT=64u, V17_STOP_CAL_ABORT=128u };
typedef struct { uint8_t motor_id, encoder_id; int8_t drive_polarity, encoder_sign;
 uint16_t cpr; } V17Wheel;
typedef struct { V17Wheel wheel[2]; uint16_t remote_limit;
 uint8_t wheel_verified, encoder_verified; } V17Config; /* verified bitmask L=1,R=2 */
typedef struct { V17Config active; uint32_t generation; uint8_t dirty, storage_valid; } V17ConfigStatus;
typedef struct { int32_t count[2], rpm[2]; uint8_t rpm_valid; uint32_t sample_ms; } V17EncoderStatus;
typedef struct { int32_t mv[3], ma[3], mw[3]; uint8_t valid, calibrated; uint32_t sample_ms; } V17PowerStatus;
typedef enum { V17_CAL_IDLE, V17_CAL_SAFE, V17_CAL_L_READY, V17_CAL_L_PULSE,
 V17_CAL_L_SETTLE, V17_CAL_L_WHICH, V17_CAL_L_DIR, V17_CAL_R_READY,
 V17_CAL_R_PULSE, V17_CAL_R_SETTLE, V17_CAL_R_WHICH, V17_CAL_R_DIR,
 V17_CAL_REVIEW_MAP, V17_CAL_ENC_L_READY, V17_CAL_ENC_L_RECORD,
 V17_CAL_ENC_R_READY, V17_CAL_ENC_R_RECORD, V17_CAL_REVIEW_ALL,
 V17_CAL_SAVE, V17_CAL_CHECK, V17_CAL_DONE, V17_CAL_ABORT } V17CalStep;
typedef struct { V17Mode mode; V17Permit permit; uint32_t stop_reasons, epoch, context;
 uint32_t rx_age_ms, drive_age_ms, sample_ms; uint8_t radio_ready, rx_valid;
 uint8_t active_faults, latched_faults, held_keys; int16_t target_lr[2], applied_lr[2];
 V17CalStep cal_step; V17Config candidate; uint8_t cal_turns, cal_passed;
 V17Result last_result; } V17ControlStatus;
typedef enum { V17_ARM, V17_DISARM, V17_LIMIT, V17_ENTER_MAINT, V17_LEAVE_MAINT,
 V17_CAL_BEGIN, V17_CAL_CONFIRM_SAFE, V17_CAL_TEST, V17_CAL_SETTLED,
 V17_CAL_WHICH, V17_CAL_DIR, V17_CAL_ENC_SELECT, V17_CAL_ENC_START,
 V17_CAL_ENC_FINISH, V17_CAL_APPLY, V17_CAL_CANCEL, V17_CAL_RETRY,
 V17_SAVE, V17_RESTORE_DEFAULTS, V17_FAULT_CLEAR, V17_UNLOCK } V17Action;
enum { V17_WHICH_LEFT=0, V17_WHICH_RIGHT=1, V17_WHICH_NONE=2,
 V17_WHICH_BOTH=3, V17_WHICH_UNSURE=4, V17_DIR_FORWARD=0,
 V17_DIR_REVERSE=1, V17_DIR_UNSURE=2 };
/* V17_ARM_WAIT and V17_ARM are reserved compatibility values in R2.
 * V17_REMOTE_DRIVE denotes the local output path, not an RF authorization.
 * A owns these: UI calls only in foreground. Context from snapshot; reject stale
 * confirmations. Increment context on dangerous state/step changes. STOP bypasses UI queue.
 * LIMIT value=permille; WHICH/DIR enum above; ENC_SELECT 0 skip/1 proceed;
 * ENC_START value=1..10 turns; confirmations carry 1 when required.
 * UNLOCK and RESTORE_DEFAULTS require dedicated UI gesture; CLI cannot unlock.
 */
V17Result V17_Request(V17Action action, int32_t value, uint32_t context);
void V17_GetControl(V17ControlStatus *out);
void V17_StopFromISR(uint32_t reasons); /* A: immediate zero + latch, no blocking */
/* B owns these. Control invokes mutations only after checking authority and zero
 * outputs (except monotonic limit decrease); UI/CLI must not call mutations directly.
 * V17_DataApply copies whole config, increments generation only on success.
 * V17_DataSave may block; only when disarmed, no calibration pulse.
 */
void V17_GetConfig(V17ConfigStatus *out);
V17Result V17_DataApply(const V17Config *candidate);
V17Result V17_DataSave(void);
void V17_DataDefaults(V17Config *out);
void V17_DataTick10ms(uint32_t now_ms);
void V17_GetEncoder(V17EncoderStatus *out);
void V17_GetPower(V17PowerStatus *out);
void V17_EncoderRawCounts(int32_t count[2]); /* physical, non-consuming */
V17Result V17_EncoderCandidate(const int32_t start[2], const int32_t end[2],
 uint8_t turns, uint8_t other_encoder, V17Wheel *wheel); /* other=255 if unset */
#endif
