#include "adc.h"
#include "Rocker.h"

static uint16_t samples[2];
static volatile uint8_t ready;
static volatile uint32_t completed_at;
static uint8_t calibrated;
static uint32_t last_cal;

void HAL_ADC_ConvCpltCallback(ADC_HandleTypeDef *adc)
{
    if (adc == &hadc1) { completed_at=HAL_GetTick(); ready=1; }
}

void HAL_ADC_ErrorCallback(ADC_HandleTypeDef *adc)
{
    if (adc == &hadc1) ready=0;
}

static void StartScan(void)
{
    ready = 0;
    (void)HAL_ADC_Start_DMA(&hadc1, (uint32_t *)(void *)samples, 2);
}

void Rocker_Init(void)
{
    last_cal=HAL_GetTick();
    calibrated = (HAL_ADCEx_Calibration_Start(&hadc1) == HAL_OK);
    if (calibrated) StartScan();
}

/* Preserve the archived handset's two centers and five thresholds per side. */
static uint8_t AxisCode(uint16_t adc, uint16_t first_neutral)
{
    if (adc < first_neutral) {
        if (adc <= 350) return 5;
        if (adc <= 850) return 4;
        if (adc <= 1250) return 3;
        if (adc <= 1550) return 2;
        return 1;
    }
    if (adc <= 2150) return 0;
    if (adc <= 2550) return 0x11;
    if (adc <= 3000) return 0x12;
    if (adc <= 3450) return 0x13;
    if (adc <= 3850) return 0x14;
    return 0x15;
}

uint8_t Rocker_ReadPacket(uint8_t *packet)
{
    uint8_t valid=0;
    packet[0] = packet[1] = 0xff; /* illegal on wire; display must show ADC WAIT */
    if (!calibrated) {
        if (HAL_GetTick()-last_cal>=250U) Rocker_Init();
        return 0;
    }
    if (ready && HAL_GetTick()-completed_at<=75U && samples[0]<=4095U && samples[1]<=4095U) {
        packet[0] = AxisCode(samples[0], 1851); /* PA3, steering */
        packet[1] = AxisCode(samples[1], 1951); /* PA5, throttle */
        valid=1;
    } else {
        (void)HAL_ADC_Stop_DMA(&hadc1);
    }
    StartScan();
    return valid;
}
