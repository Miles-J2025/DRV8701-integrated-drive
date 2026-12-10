#include "power_monitor.h"
#include "vehicle_v17_contract.h"
#include "app_config.h"
#include "ina3221.h"
#include "main.h"
#include <string.h>

#define POWER_STALE_MS 300U
static V17PowerStatus s_power;
static uint32_t s_channel_ms[3];
static uint8_t s_ready, s_pending, s_step;

void PowerMonitor_Init(void)
{
    memset(&s_power,0,sizeof(s_power));
    memset(s_channel_ms,0,sizeof(s_channel_ms));
    s_ready=0; s_pending=0; s_step=0;
}

void PowerMonitor_Task100ms(void)
{
#if APP_FEATURE_INA3221
    /* Request a sweep, without any bus operation in the 100 ms task. */
    if (!s_pending) { s_pending=1; s_step=0; }
#endif
}

/* A calls V17_DataTick10ms once per control cycle. The sweep uses one
   readiness check and at most one channel per tick, no retry burst. */
void PowerMonitor_Service10ms(void)
{
#if APP_FEATURE_INA3221
    Ina3221Sample_t sample;
    unsigned i;
    uint8_t bit;
    uint32_t now;
    HAL_StatusTypeDef status;
    if (!s_pending) return;
    if (!s_ready) {
        s_ready=Ina3221_Init(&hi2c2,0x40U)==HAL_OK;
        s_pending=0;
        return;
    }
    if (!s_step) {
        status=Ina3221_ConversionReady();
        if (status==HAL_OK) s_step=1;
        else {
            s_pending=0;
            if (!Ina3221_IsReady()) { s_ready=0; s_power.valid=0; }
        }
        return;
    }
    i=s_step-1U;
    bit=(uint8_t)(1U<<i);
    if (Ina3221_ReadChannel((uint8_t)i,&sample)!=HAL_OK) {
        s_power.valid&=(uint8_t)~bit;
        if (!Ina3221_IsReady()) {
            s_ready=0; s_power.valid=0; s_pending=0;
            return;
        }
    } else {
        now=HAL_GetTick();
        s_power.mv[i]=sample.bus_mv[i];
        s_power.ma[i]=sample.current_ma[i];
        s_power.mw[i]=(int32_t)((int64_t)s_power.mv[i]*s_power.ma[i]/1000LL);
        s_channel_ms[i]=now;
        s_power.sample_ms=now;
        s_power.valid|=bit;
        /* Nominal shunts are documented, not physically calibrated. */
        s_power.calibrated=0;
    }
    if (++s_step>3U) s_pending=0;
#endif
}

void V17_GetPower(V17PowerStatus *out)
{
    unsigned i;
    uint32_t now;
    if (!out) return;
    *out=s_power;
    now=HAL_GetTick();
    for (i=0;i<3;++i)
        if (now-s_channel_ms[i]>POWER_STALE_MS) out->valid&=(uint8_t)~(1U<<i);
}

void PowerMonitor_GetStatus(PowerStatus_t *status)
{
    V17PowerStatus p;
    unsigned i;
    if (!status) return;
    V17_GetPower(&p);
    status->ready=s_ready;
    status->sample_valid=p.valid==7U;
    for (i=0;i<3;++i) {
        status->bus_mv[i]=p.mv[i];
        status->current_ma[i]=p.ma[i];
    }
}
