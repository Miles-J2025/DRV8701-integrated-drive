#ifndef A_HOST_BOARD_H
#define A_HOST_BOARD_H
#include "stm32f1xx_hal.h"
#include "app_config.h"
extern GPIO_TypeDef host_gpio;
#define KEY1_GPIO_Port (&host_gpio)
#define KEY2_GPIO_Port (&host_gpio)
#define KEY3_GPIO_Port (&host_gpio)
#define KEY4_GPIO_Port (&host_gpio)
#define EC11_KEY_GPIO_Port (&host_gpio)
#define EC11_A_GPIO_Port (&host_gpio)
#define EC11_B_GPIO_Port (&host_gpio)
#define NFAULT1_GPIO_Port (&host_gpio)
#define NFAULT2_GPIO_Port (&host_gpio)
#define KEY1_Pin (1U<<0)
#define KEY2_Pin (1U<<1)
#define KEY3_Pin (1U<<2)
#define KEY4_Pin (1U<<3)
#define EC11_KEY_Pin (1U<<4)
#define EC11_A_Pin (1U<<5)
#define EC11_B_Pin (1U<<6)
#define NFAULT1_Pin (1U<<7)
#define NFAULT2_Pin (1U<<8)
#endif
