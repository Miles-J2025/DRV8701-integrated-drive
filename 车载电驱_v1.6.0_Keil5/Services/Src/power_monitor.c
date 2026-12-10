#include "power_monitor.h"
#include "vehicle_v17_contract.h"
#include "app_config.h"
#include "ina3221.h"
#include "main.h"
#include <string.h>

#define POWER_STALE_MS 500U
static V17PowerStatus s_power;
static uint32_t s_channel_ms[3];
static uint8_t s_ready, s_next;

void PowerMonitor_Init(void)
{
    memset(&s_power,0,sizeof(s_power));
    memset(s_channel_ms,0,sizeof(s_channel_ms));
    s_ready=0; s_next=0;
}

/* One channel per control-side call; app retains 100 ms scheduling.
   No retry loop or all-channel burst on a failing bus. */
void PowerMonitor_Task100ms(void)
{
#if APP_FEATURE_INA3221
    Ina3221Sample_t sample;
    unsigned i=s_next;
    uint8_t bit=(uint8_t)(1U<<i);
    uint32_t now;
    if (!s_ready) {
        s_ready=Ina3221_Init(&hi2c2,0x40U)==HAL_OK;
        return;
    }
    s_next=(uint8_t)((i+1U)%3U);
    if (Ina3221_ReadChannel((uint8_t)i,&sample)!=HAL_OK) {
        s_power.valid&=(uint8_t)~bit;
        if (!Ina3221_IsReady()) { s_ready=0; s_power.valid=0; }
        return;
    }
    now=HAL_GetTick();
    s_power.mv[i]=sample.bus_mv[i];
    s_power.ma[i]=sample.current_ma[i];
    s_power.mw[i]=(int32_t)((int64_t)s_power.mv[i]*s_power.ma[i]/1000LL);
    s_channel_ms[i]=now;
    s_power.sample_ms=now;
    s_power.valid|=bit;
    /* Hardware nominal shunts are documented, not physically calibrated. */
    s_power.calibrated=0;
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
