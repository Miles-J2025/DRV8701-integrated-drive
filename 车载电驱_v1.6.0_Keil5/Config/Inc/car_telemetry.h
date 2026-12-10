#ifndef CAR_TELEMETRY_H
#define CAR_TELEMETRY_H

/* Control [steer, throttle, field, token]; reply [field, token, lo, hi].
 * Field zero requests no reply. Use a distinct address for the return link. */
#define CAR_TELEM_ADDRESS {0xD6U, 0x22U, 0x33U, 0x44U, 0x55U}
#define CAR_TELEM_VOLTAGE 0xD0U     /* unsigned mV, 0xffff unavailable */
#define CAR_TELEM_CURRENT 0xD1U     /* signed mA, 0x8000 unavailable */
#define CAR_TELEM_WHEELS  0xD2U     /* two signed percent values, left first */
#define CAR_TELEM_FAULT   0xD3U     /* physical driver fault bits, E-stop flag */
#define CAR_TELEM_MAPPING 0xD4U     /* byte 2: throttle byte index, throttle and steering invert bits; byte 3 reserved */
#define CAR_MAP_THROTTLE_SECOND 1U
#define CAR_MAP_THROTTLE_INVERT 2U
#define CAR_MAP_STEERING_INVERT 4U
/* Optional fields: legacy peers ignore requests beyond D4. No change to RF format. */
#define CAR_TELEM_LIMIT   0xD5U     /* unsigned permille, 0xffff unavailable */
#define CAR_TELEM_RPM_L   0xD6U     /* signed rpm, 0x8000 unavailable */
#define CAR_TELEM_RPM_R   0xD7U
#define CAR_TELEM_POWER   0xD8U     /* signed 0.1 W, 0x8000 unavailable */
#define CAR_TELEM_FIELDS  9U
#define CAR_TELEM_STALE_MS 650U

#endif
