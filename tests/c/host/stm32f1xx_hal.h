#ifndef HOST_HAL_H
#define HOST_HAL_H
#include <stdint.h>
typedef struct { int busy; } I2C_HandleTypeDef;
typedef enum { HAL_OK, HAL_ERROR, HAL_BUSY, HAL_TIMEOUT } HAL_StatusTypeDef;
#define I2C_FLAG_BUSY 1U
#define __HAL_I2C_GET_FLAG(h,flag) ((h)->busy)
HAL_StatusTypeDef HAL_I2C_Master_Transmit(I2C_HandleTypeDef*,uint16_t,uint8_t*,uint16_t,uint32_t);
uint32_t HAL_GetTick(void);
#endif
