#ifndef TEST_HAL_H
#define TEST_HAL_H
#include <stdint.h>
typedef enum { HAL_OK=0, HAL_ERROR, HAL_BUSY, HAL_TIMEOUT } HAL_StatusTypeDef;
typedef struct { uint32_t TypeErase, PageAddress, NbPages; } FLASH_EraseInitTypeDef;
#define FLASH_TYPEERASE_PAGES 1U
#define FLASH_TYPEPROGRAM_HALFWORD 1U
HAL_StatusTypeDef HAL_FLASH_Unlock(void);
HAL_StatusTypeDef HAL_FLASH_Lock(void);
HAL_StatusTypeDef HAL_FLASHEx_Erase(FLASH_EraseInitTypeDef *,uint32_t *);
HAL_StatusTypeDef HAL_FLASH_Program(uint32_t,uint32_t,uint64_t);
uint32_t HAL_GetTick(void);
uint32_t __get_PRIMASK(void);
void __disable_irq(void);
void __set_PRIMASK(uint32_t);
typedef struct { uint32_t counter; } TIM_HandleTypeDef;
#define __HAL_TIM_GET_COUNTER(h) ((h)->counter)
#define __HAL_TIM_SET_COUNTER(h,v) ((h)->counter=(v))
#define TIM_CHANNEL_ALL 0U
HAL_StatusTypeDef HAL_TIM_Encoder_Start(TIM_HandleTypeDef *,uint32_t);
typedef struct { unsigned state,busy; } I2C_HandleTypeDef;
#define HAL_I2C_STATE_READY 1U
#define I2C_FLAG_BUSY 1U
#define I2C_MEMADD_SIZE_8BIT 1U
#define __HAL_I2C_GET_FLAG(h,f) ((h)->busy)
unsigned HAL_I2C_GetState(I2C_HandleTypeDef *);
HAL_StatusTypeDef HAL_I2C_Mem_Write(I2C_HandleTypeDef *,uint16_t,uint16_t,uint16_t,uint8_t *,uint16_t,uint32_t);
HAL_StatusTypeDef HAL_I2C_Mem_Read(I2C_HandleTypeDef *,uint16_t,uint16_t,uint16_t,uint8_t *,uint16_t,uint32_t);
#endif
