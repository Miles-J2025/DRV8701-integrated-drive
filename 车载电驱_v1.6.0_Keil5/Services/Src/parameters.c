#include "parameters.h"
#include "app_config.h"
#include "vehicle_v17_contract.h"
#include "bsp_encoder.h"
#include "power_monitor.h"
#include <limits.h>

#define PAGE_A 0x0800F800UL
#define PAGE_B 0x0800FC00UL
#define LEGACY_MAGIC 0xD170U
#define LEGACY_COMMIT 0x5744U
#define RECORD_MAGIC 0xB170U
#define RECORD_VERSION 1U
#define RECORD_COMMIT 0xA517U
#define PAYLOAD_BYTES 16U
#define WORDS 14U
#define CRC_INDEX 12U
#define COMMIT_INDEX 13U
#define RPM_WINDOW_MS 100U
#define RPM_MAX_GAP_MS 50U
#define RPM_STALE_MS 200U

static AppParameters_t s_parameters;
static V17ConfigStatus s_config;
static V17EncoderStatus s_encoder;
static uint32_t s_page;
static uint16_t s_seq;
static uint8_t s_window_started;
static uint32_t s_window_ms, s_last_tick;
static int64_t s_delta[2];

static uint16_t CrcWord(uint16_t crc, uint16_t word)
{
    unsigned i;
    for (i=0; i<16; ++i) {
        unsigned feedback = ((crc >> 15) ^ (word >> 15)) & 1U;
        crc = (uint16_t)(crc << 1);
        if (feedback) crc ^= 0x1021U;
        word = (uint16_t)(word << 1);
    }
    return crc;
}

static uint16_t RecordCrc(const uint16_t *w)
{
    unsigned i;
    uint16_t crc = 0xFFFFU;
    for (i=0; i<CRC_INDEX; ++i) crc = CrcWord(crc,w[i]);
    return crc;
}

static uint8_t ConfigValid(const V17Config *p)
{
    unsigned i;
    if (!p || p->remote_limit > 500U || p->remote_limit > APP_MOTOR_MAX_DUTY_PERMILLE ||
        (p->wheel_verified & ~3U) || (p->encoder_verified & ~3U)) return 0;
    for (i=0; i<2; ++i) {
        const V17Wheel *w = &p->wheel[i];
        if (w->motor_id > 1U || w->encoder_id > 1U ||
            (w->drive_polarity != 1 && w->drive_polarity != -1) ||
            (w->encoder_sign != 1 && w->encoder_sign != -1) ||
            ((p->encoder_verified & (1U<<i)) && !w->cpr)) return 0;
    }
    return p->wheel[0].motor_id != p->wheel[1].motor_id &&
           p->wheel[0].encoder_id != p->wheel[1].encoder_id;
}

void V17_DataDefaults(V17Config *out)
{
    if (!out) return;
    out->wheel[0].motor_id = APP_VEHICLE_LEFT_MOTOR;
    out->wheel[1].motor_id = APP_VEHICLE_RIGHT_MOTOR;
    out->wheel[0].encoder_id = APP_VEHICLE_LEFT_MOTOR;
    out->wheel[1].encoder_id = APP_VEHICLE_RIGHT_MOTOR;
    out->wheel[0].drive_polarity = APP_VEHICLE_LEFT_POLARITY;
    out->wheel[1].drive_polarity = APP_VEHICLE_RIGHT_POLARITY;
    out->wheel[0].encoder_sign = out->wheel[1].encoder_sign = 1;
    out->wheel[0].cpr = out->wheel[1].cpr = 0;
    out->remote_limit = APP_VEHICLE_DEFAULT_LIMIT;
    out->wheel_verified = out->encoder_verified = 0;
}

static void Encode(const V17Config *p, uint16_t seq, uint16_t *w)
{
    unsigned i;
    w[0]=RECORD_MAGIC; w[1]=RECORD_VERSION; w[2]=PAYLOAD_BYTES; w[3]=seq;
    for (i=0; i<2; ++i) {
        unsigned k=4U+3U*i;
        w[k]=(uint16_t)(p->wheel[i].motor_id | ((uint16_t)p->wheel[i].encoder_id<<8));
        w[k+1]=(uint16_t)((uint8_t)p->wheel[i].drive_polarity |
                          ((uint16_t)(uint8_t)p->wheel[i].encoder_sign<<8));
        w[k+2]=p->wheel[i].cpr;
    }
    w[10]=p->remote_limit;
    w[11]=(uint16_t)(p->wheel_verified | ((uint16_t)p->encoder_verified<<8));
    w[12]=RecordCrc(w); w[13]=RECORD_COMMIT;
}

static uint8_t Decode(const uint16_t *w, V17Config *p)
{
    unsigned i;
    if (w[0]!=RECORD_MAGIC || w[1]!=RECORD_VERSION || w[2]!=PAYLOAD_BYTES ||
        w[COMMIT_INDEX]!=RECORD_COMMIT || w[CRC_INDEX]!=RecordCrc(w)) return 0;
    for (i=0; i<2; ++i) {
        unsigned k=4U+3U*i;
        unsigned dp=w[k+1]&255U, es=w[k+1]>>8;
        if ((dp!=1U && dp!=255U) || (es!=1U && es!=255U)) return 0;
        p->wheel[i].motor_id=(uint8_t)w[k];
        p->wheel[i].encoder_id=(uint8_t)(w[k]>>8);
        p->wheel[i].drive_polarity=dp==1U?1:-1;
        p->wheel[i].encoder_sign=es==1U?1:-1;
        p->wheel[i].cpr=w[k+2];
    }
    p->remote_limit=w[10];
    p->wheel_verified=(uint8_t)w[11];
    p->encoder_verified=(uint8_t)(w[11]>>8);
    return ConfigValid(p);
}

static uint8_t FlashCapacityOK(void)
{
    /* F103 medium density factory size register, in KiB. Both linker
       scripts reserve the last two pages of the first 64 KiB. */
    uint16_t kb=*(const volatile uint16_t *)(uintptr_t)0x1FFFF7E0UL;
    return kb==64U || kb==128U;
}

static void ReadWords(uint32_t page, uint16_t *w)
{
    unsigned i;
    const volatile uint16_t *src=(const volatile uint16_t *)(uintptr_t)page;
    for (i=0; i<WORDS; ++i) w[i]=src[i];
}

/* Return format 2=new, 1=legacy, 0=invalid. */
static uint8_t ReadRecord(uint32_t page,V17Config *p,uint16_t *seq)
{
    uint16_t w[WORDS], setting;
    ReadWords(page,w);
    if (Decode(w,p)) { *seq=w[3]; return 2; }
    if (w[3]!=LEGACY_COMMIT || w[1]<LEGACY_MAGIC || w[1]>LEGACY_MAGIC+4U ||
        w[2]!=CrcWord(CrcWord(0xFFFFU,w[0]),w[1])) return 0;
    V17_DataDefaults(p);
    setting=(uint16_t)(w[1]-LEGACY_MAGIC);
    if (setting!=4U) {
        p->wheel[0].drive_polarity=(setting&1U)?-1:1;
        p->wheel[1].drive_polarity=(setting&2U)?-1:1;
    }
    *seq=w[0];
    return ConfigValid(p)?1U:0U;
}

static uint8_t Newer(uint16_t a,uint16_t b)
{
    uint16_t diff=(uint16_t)(a-b);
    return diff!=0U && diff<0x8000U;
}

static void ResetEstimate(void)
{
    s_window_started=0;
    s_encoder.rpm_valid=0;
    s_encoder.rpm[0]=s_encoder.rpm[1]=0;
    s_delta[0]=s_delta[1]=0;
}

void Parameters_Init(void)
{
    V17Config a,b;
    uint16_t sa=0,sb=0;
    uint8_t fa=0,fb=0,format=0;
    V17_DataDefaults(&s_config.active);
    s_config.generation=0; s_config.dirty=0; s_config.storage_valid=0;
    s_page=0; s_seq=0;
    if (FlashCapacityOK()) {
        fa=ReadRecord(PAGE_A,&a,&sa);
        fb=ReadRecord(PAGE_B,&b,&sb);
        if (fa && (!fb || !Newer(sb,sa))) {
            s_page=PAGE_A; s_seq=sa; s_config.active=a; format=fa;
        } else if (fb) {
            s_page=PAGE_B; s_seq=sb; s_config.active=b; format=fb;
        }
    }
    s_config.storage_valid=(format!=0);
    s_config.dirty=(format==1);
    s_parameters.default_duty[0]=s_parameters.default_duty[1]=APP_MOTOR_DEFAULT_DUTY_PERMILLE;
    s_parameters.max_duty[0]=s_parameters.max_duty[1]=APP_MOTOR_MAX_DUTY_PERMILLE;
    s_parameters.encoder_cpr[0]=s_parameters.encoder_cpr[1]=0;
    s_parameters.current_limit_ma[0]=s_parameters.current_limit_ma[1]=0;
    ResetEstimate();
}

void V17_GetConfig(V17ConfigStatus *out)
{
    if (out) *out=s_config;
}

V17Result V17_DataApply(const V17Config *candidate)
{
    if (!ConfigValid(candidate)) return V17_INVALID;
    s_config.active=*candidate;
    ++s_config.generation;
    s_config.dirty=1;
    ResetEstimate();
    return V17_OK;
}

V17Result V17_DataSave(void)
{
    uint32_t target=s_page==PAGE_A?PAGE_B:PAGE_A,error=0;
    uint16_t w[WORDS],actual[WORDS],seq=(uint16_t)(s_seq+1U);
    FLASH_EraseInitTypeDef erase={0};
    HAL_StatusTypeDef status;
    unsigned i;
    V17Config checked;
    if (!ConfigValid(&s_config.active)) return V17_INVALID;
    if (!s_config.dirty && s_config.storage_valid) return V17_OK;
    if (!FlashCapacityOK()) return V17_IO_ERROR;
    Encode(&s_config.active,seq,w);
    if (HAL_FLASH_Unlock()!=HAL_OK) return V17_IO_ERROR;
    erase.TypeErase=FLASH_TYPEERASE_PAGES; erase.PageAddress=target; erase.NbPages=1;
    status=HAL_FLASHEx_Erase(&erase,&error);
    for (i=0; status==HAL_OK && i<COMMIT_INDEX; ++i)
        status=HAL_FLASH_Program(FLASH_TYPEPROGRAM_HALFWORD,target+2U*i,w[i]);
    ReadWords(target,actual);
    for (i=0; i<COMMIT_INDEX; ++i)
        if (actual[i]!=w[i]) status=HAL_ERROR;
    if (actual[COMMIT_INDEX]!=0xFFFFU) status=HAL_ERROR;
    if (status==HAL_OK)
        status=HAL_FLASH_Program(FLASH_TYPEPROGRAM_HALFWORD,target+2U*COMMIT_INDEX,w[COMMIT_INDEX]);
    (void)HAL_FLASH_Lock();
    ReadWords(target,actual);
    /* A fully committed, byte-identical record is authoritative even if
       the last program operation returned an error after writing it. */
    for (i=0; i<WORDS; ++i) if (actual[i]!=w[i]) return V17_IO_ERROR;
    if (!Decode(actual,&checked)) return V17_IO_ERROR;
    s_page=target; s_seq=seq; s_config.dirty=0; s_config.storage_valid=1;
    return V17_OK;
}

/* Deprecated legacy read interfaces retained for staged linking. No legacy
   writer may bypass A's V17_DataApply/V17_DataSave authorization path. */
const AppParameters_t *Parameters_Get(void) { return &s_parameters; }
HAL_StatusTypeDef Parameters_Set(const AppParameters_t *p) { (void)p; return HAL_ERROR; }
HAL_StatusTypeDef Parameters_Save(void) { return HAL_ERROR; }
HAL_StatusTypeDef Parameters_SaveWheelMask(uint8_t mask) { (void)mask; return HAL_ERROR; }
uint8_t Parameters_DefaultWheelMask(void)
{
    return (APP_VEHICLE_LEFT_POLARITY<0?1U:0U)|(APP_VEHICLE_RIGHT_POLARITY<0?2U:0U);
}
uint8_t Parameters_WheelMask(void)
{
    return (s_config.active.wheel[0].drive_polarity<0?1U:0U)|
           (s_config.active.wheel[1].drive_polarity<0?2U:0U);
}

static int64_t ModularDelta(int32_t end,int32_t start)
{
    uint32_t d=(uint32_t)end-(uint32_t)start;
    return d<=INT32_MAX?(int64_t)d:(int64_t)d-4294967296LL;
}

void V17_EncoderRawCounts(int32_t count[2])
{
    uint32_t irq;
    if (!count) return;
    irq=__get_PRIMASK();
    __disable_irq();
    count[0]=BspEncoder_GetCount(MOTOR_1);
    count[1]=BspEncoder_GetCount(MOTOR_2);
    __set_PRIMASK(irq);
}

V17Result V17_EncoderCandidate(const int32_t start[2],const int32_t end[2],
                              uint8_t turns,uint8_t other_encoder,V17Wheel *wheel)
{
    int64_t d[2],absd,cpr;
    unsigned channel;
    if (!start || !end || !wheel || turns<1U || turns>10U ||
        (other_encoder>1U && other_encoder!=255U)) return V17_INVALID;
    d[0]=ModularDelta(end[0],start[0]); d[1]=ModularDelta(end[1],start[1]);
    if ((!d[0] && !d[1]) || (d[0] && d[1])) return V17_INVALID;
    channel=d[0]?0U:1U;
    if (channel==other_encoder) return V17_INVALID;
    absd=d[channel]<0?-d[channel]:d[channel];
    cpr=(absd+turns/2U)/turns;
    if (cpr<1 || cpr>65535) return V17_INVALID;
    wheel->encoder_id=(uint8_t)channel;
    wheel->encoder_sign=d[channel]<0?-1:1;
    wheel->cpr=(uint16_t)cpr;
    return V17_OK;
}

static void UpdateEncoder(uint32_t now_ms)
{
    int32_t raw[2];
    unsigned i;
    uint32_t elapsed=now_ms-s_last_tick;
    V17_EncoderRawCounts(raw);
    if (!s_window_started || elapsed>RPM_MAX_GAP_MS) {
        ResetEstimate();
        s_window_started=1;
        s_window_ms=now_ms;
        for (i=0;i<2;++i) s_encoder.count[i]=raw[s_config.active.wheel[i].encoder_id];
        s_last_tick=now_ms;
        return;
    }
    if (!elapsed) return;
    for (i=0;i<2;++i) {
        int32_t next=raw[s_config.active.wheel[i].encoder_id];
        s_delta[i]+=ModularDelta(next,s_encoder.count[i]);
        s_encoder.count[i]=next;
    }
    s_last_tick=now_ms;
    elapsed=now_ms-s_window_ms;
    if (elapsed>=RPM_WINDOW_MS) {
        s_encoder.rpm_valid=0;
        for (i=0;i<2;++i) {
            const V17Wheel *w=&s_config.active.wheel[i];
            int64_t rpm=0;
            if (w->cpr && (s_config.active.encoder_verified&(1U<<i))) {
                rpm=s_delta[i]*w->encoder_sign*60000LL/((int64_t)w->cpr*elapsed);
                if (rpm>=INT32_MIN && rpm<=INT32_MAX) s_encoder.rpm_valid|=(uint8_t)(1U<<i);
                else rpm=0;
            }
            s_encoder.rpm[i]=(int32_t)rpm;
            s_delta[i]=0;
        }
        s_window_ms=now_ms; s_encoder.sample_ms=now_ms;
    }
}

void V17_DataTick10ms(uint32_t now_ms)
{
    UpdateEncoder(now_ms);
    PowerMonitor_Service10ms();
}

void V17_GetEncoder(V17EncoderStatus *out)
{
    int32_t raw[2];
    if (!out) return;
    *out=s_encoder;
    V17_EncoderRawCounts(raw);
    out->count[0]=raw[s_config.active.wheel[0].encoder_id];
    out->count[1]=raw[s_config.active.wheel[1].encoder_id];
    if (HAL_GetTick()-out->sample_ms>RPM_STALE_MS ||
        HAL_GetTick()-s_last_tick>RPM_MAX_GAP_MS) out->rpm_valid=0;
}
