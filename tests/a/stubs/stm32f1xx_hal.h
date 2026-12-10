#ifndef A_HOST_HAL_H
#define A_HOST_HAL_H
#include <stdint.h>
typedef enum { HAL_OK=0, HAL_ERROR=1, HAL_BUSY=2, HAL_TIMEOUT=3 } HAL_StatusTypeDef;
typedef enum { GPIO_PIN_RESET=0, GPIO_PIN_SET=1 } GPIO_PinState;
typedef struct { uint32_t IDR; } GPIO_TypeDef;
typedef struct { void *Instance; } UART_HandleTypeDef;
typedef struct { int unused; } SPI_HandleTypeDef;
extern uint32_t host_primask, host_tick;
static inline uint32_t __get_PRIMASK(void) { return host_primask; }
static inline void __disable_irq(void) { host_primask=1; }
static inline void __enable_irq(void) { host_primask=0; }
static inline void __set_PRIMASK(uint32_t v) { host_primask=v; }
static inline uint32_t HAL_GetTick(void) { return host_tick; }
static inline GPIO_PinState HAL_GPIO_ReadPin(GPIO_TypeDef *p,uint16_t n)
{ return (p->IDR&n)?GPIO_PIN_SET:GPIO_PIN_RESET; }
HAL_StatusTypeDef HAL_UART_Receive_IT(UART_HandleTypeDef *,uint8_t *,uint16_t);
HAL_StatusTypeDef HAL_UART_Transmit_IT(UART_HandleTypeDef *,uint8_t *,uint16_t);
#endif
