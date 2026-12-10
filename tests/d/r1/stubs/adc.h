#include <stdint.h>
typedef struct { int dummy; } ADC_HandleTypeDef;
extern ADC_HandleTypeDef hadc1;
#define HAL_OK 0
int HAL_ADCEx_Calibration_Start(ADC_HandleTypeDef *);
int HAL_ADC_Start_DMA(ADC_HandleTypeDef *, uint32_t *, uint32_t);
int HAL_ADC_Stop_DMA(ADC_HandleTypeDef *);
