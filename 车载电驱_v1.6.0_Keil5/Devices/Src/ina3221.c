#include "ina3221.h"
#include <string.h>

#define REG_CONFIG 0x00U
#define REG_SHUNT 0x01U
#define REG_BUS 0x02U
#define REG_MASK_ENABLE 0x0FU
#define CONVERSION_READY 0x0001U
/* All 3 channels, continuous shunt and bus, baseline conversion settings. */
#define CONFIG_DEFAULT 0x7127U
#define TIMEOUT_MS 2U
static const uint16_t s_shunt_milliohm[3]={10U,10U,10U}; /* R14/R17/R20 */
static I2C_HandleTypeDef *s_i2c;
static uint16_t s_address;
static uint8_t s_ready;

static uint8_t BusIdle(void)
{
    return s_i2c && HAL_I2C_GetState(s_i2c)==HAL_I2C_STATE_READY &&
           !__HAL_I2C_GET_FLAG(s_i2c,I2C_FLAG_BUSY);
}
static HAL_StatusTypeDef Read16(uint8_t reg,uint16_t *value)
{
    uint8_t data[2];
    HAL_StatusTypeDef status;
    if (!BusIdle()) return HAL_BUSY;
    status=HAL_I2C_Mem_Read(s_i2c,s_address,reg,I2C_MEMADD_SIZE_8BIT,data,2U,TIMEOUT_MS);
    if (status==HAL_OK) *value=(uint16_t)(((uint16_t)data[0]<<8)|data[1]);
    return status;
}
HAL_StatusTypeDef Ina3221_Init(I2C_HandleTypeDef *hi2c,uint8_t address_7bit)
{
    uint8_t data[2]={(uint8_t)(CONFIG_DEFAULT>>8),(uint8_t)CONFIG_DEFAULT};
    s_i2c=hi2c; s_address=(uint16_t)address_7bit<<1; s_ready=0;
    if (address_7bit>0x7FU || !BusIdle()) return HAL_ERROR;
    if (HAL_I2C_Mem_Write(s_i2c,s_address,REG_CONFIG,I2C_MEMADD_SIZE_8BIT,data,2U,TIMEOUT_MS)!=HAL_OK)
        return HAL_ERROR;
    s_ready=1;
    return HAL_OK;
}

HAL_StatusTypeDef Ina3221_ConversionReady(void)
{
    uint16_t flags;
    if (!s_ready || Read16(REG_MASK_ENABLE,&flags)!=HAL_OK) {
        s_ready=0;
        return HAL_ERROR;
    }
    return (flags&CONVERSION_READY)?HAL_OK:HAL_BUSY;
}

static int32_t SignedCode(uint16_t raw)
{
    int32_t code=(int32_t)(raw>>3);
    return code>=4096?code-8192:code;
}
HAL_StatusTypeDef Ina3221_ReadChannel(uint8_t channel,Ina3221Sample_t *sample)
{
    uint16_t shunt,bus;
    int32_t sc,bc;
    if (!sample || channel>=3U || !s_ready) return HAL_ERROR;
    if (Read16((uint8_t)(REG_SHUNT+channel*2U),&shunt)!=HAL_OK ||
        Read16((uint8_t)(REG_BUS+channel*2U),&bus)!=HAL_OK) {
        s_ready=0;
        return HAL_ERROR;
    }
    sc=SignedCode(shunt); bc=SignedCode(bus);
    /* Saturated shunt code or bus outside the specified 0..26 V range. */
    if (sc<=-4096 || sc>=4095 || bc<0 || bc>3250) return HAL_ERROR;
    sample->shunt_uv[channel]=sc*40;
    sample->bus_mv[channel]=bc*8;
    sample->current_ma[channel]=sample->shunt_uv[channel]/s_shunt_milliohm[channel];
    return HAL_OK;
}
HAL_StatusTypeDef Ina3221_Read(Ina3221Sample_t *sample)
{
    unsigned i;
    if (!sample) return HAL_ERROR;
    memset(sample,0,sizeof(*sample));
    for (i=0;i<3;++i)
        if (Ina3221_ReadChannel((uint8_t)i,sample)!=HAL_OK) return HAL_ERROR;
    return HAL_OK;
}
uint8_t Ina3221_IsReady(void) { return s_ready; }
