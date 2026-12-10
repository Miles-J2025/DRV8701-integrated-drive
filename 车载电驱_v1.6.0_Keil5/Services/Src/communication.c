#include "communication.h"
#include "app_config.h"
#include "communication_config.h"
#include "car_telemetry.h"
#include "firmware_version.h"
#include "main.h"
#include "motor_control.h"
#include "fault_manager.h"
#include "vehicle_v17_contract.h"
#include "vehicle_control.h"
#include "bsp_buzzer.h"
#include "bsp_input.h"
#include "nrf24l01.h"
#include <string.h>
#include <stdlib.h>

static uint8_t s_uart_rx_byte;
static volatile uint8_t s_rx_head;
static volatile uint8_t s_rx_tail;
static uint8_t s_rx_buffer[COMM_UART_RX_BUFFER_SIZE];
static volatile uint16_t s_tx_head;
static volatile uint16_t s_tx_tail;
static volatile uint16_t s_tx_chunk;
static volatile uint8_t s_tx_busy;
static uint8_t s_tx_buffer[COMM_UART_TX_BUFFER_SIZE];
static char s_command[COMM_COMMAND_BUFFER_SIZE];
static uint8_t s_command_length, s_drop_line;
static volatile uint8_t s_rx_overflow;
static uint8_t s_radio_ready;
static uint8_t s_radio_seen;
static uint32_t s_radio_tick;

uint8_t Communication_GetRadioAge(uint32_t *age_ms)
{
    if(age_ms) *age_ms = s_radio_seen ? HAL_GetTick() - s_radio_tick : UINT32_MAX;
    return s_radio_seen;
}

static void Comm_TxKick(void)
{
    uint16_t length;
    uint32_t primask = __get_PRIMASK();
    __disable_irq();
    if ((s_tx_busy != 0U) || (s_tx_tail == s_tx_head))
    {
        if (primask == 0U) __enable_irq();
        return;
    }
    length = (s_tx_head > s_tx_tail) ? (uint16_t)(s_tx_head - s_tx_tail) :
                                      (uint16_t)(COMM_UART_TX_BUFFER_SIZE - s_tx_tail);
    s_tx_chunk = length;
    s_tx_busy = 1U;
    if (primask == 0U) __enable_irq();
    if (HAL_UART_Transmit_IT(&huart1, &s_tx_buffer[s_tx_tail], length) != HAL_OK) s_tx_busy = 0U;
}

void Communication_SendText(const char *text)
{
#if APP_FEATURE_UART_CLI
    while (*text != '\0')
    {
        uint16_t next;
        uint32_t primask = __get_PRIMASK();
        __disable_irq();
        next = (uint16_t)((s_tx_head + 1U) % COMM_UART_TX_BUFFER_SIZE);
        if (next == s_tx_tail)
        {
            if (primask == 0U) __enable_irq();
            break;
        }
        s_tx_buffer[s_tx_head] = (uint8_t)*text++;
        s_tx_head = next;
        if (primask == 0U) __enable_irq();
    }
    Comm_TxKick();
#else
    (void)text;
#endif
}

static void Comm_SendInt(int32_t value)
{
    char text[14];
    uint8_t index = (uint8_t)(sizeof(text) - 1U);
    uint32_t magnitude;
    text[index] = '\0';
    if (value < 0) magnitude = (uint32_t)(-(value + 1)) + 1U;
    else magnitude = (uint32_t)value;
    do
    {
        text[--index] = (char)('0' + (magnitude % 10U));
        magnitude /= 10U;
    } while (magnitude != 0U);
    if (value < 0) text[--index] = '-';
    Communication_SendText(&text[index]);
}

static void Comm_KeyInt(const char *key,int32_t n)
{
    Communication_SendText(key); Comm_SendInt(n);
}
static void Comm_Result(V17Result r)
{
    if(r==V17_OK) Communication_SendText("OK\r\n");
    else { Comm_KeyInt("ERR RESULT=",r); Communication_SendText("\r\n"); }
}
static void Comm_Control(void)
{
    V17ControlStatus v;
    V17ConfigStatus cfg;
    V17_GetControl(&v); V17_GetConfig(&cfg);
    Comm_KeyInt("MODE=",v.mode); Comm_KeyInt(" PERMIT=",v.permit);
    Comm_KeyInt(" STOP=",v.stop_reasons); Comm_KeyInt(" LIM=",cfg.active.remote_limit);
    Comm_KeyInt(" L=",v.applied_lr[0]); Comm_KeyInt(" R=",v.applied_lr[1]);
    Comm_KeyInt(" RX_VALID=",v.rx_valid);
    Comm_KeyInt(" RX_AGE=",v.rx_age_ms>INT32_MAX?-1:(int32_t)v.rx_age_ms);
    Comm_KeyInt(" DRIVE_AGE=",v.drive_age_ms>INT32_MAX?-1:(int32_t)v.drive_age_ms);
    Communication_SendText("\r\n");
}
static void Comm_Encoder(void)
{
    V17EncoderStatus e; unsigned i;
    V17_GetEncoder(&e);
    for(i=0;i<2;i++) {
        Communication_SendText(i?"R ":"L ");
        Comm_KeyInt("CNT=",e.count[i]); Comm_KeyInt(" RPM_VALID=",!!(e.rpm_valid&(1U<<i)));
        if(e.rpm_valid&(1U<<i)) Comm_KeyInt(" RPM=",e.rpm[i]);
        else Communication_SendText(" RPM=--");
        Communication_SendText("\r\n");
    }
}
static void Comm_Parameters(void)
{
    V17ConfigStatus cfg; unsigned i;
    V17_GetConfig(&cfg);
    Comm_KeyInt("LIM=",cfg.active.remote_limit);
    Comm_KeyInt(" DIRTY=",cfg.dirty); Comm_KeyInt(" STORAGE=",cfg.storage_valid);
    Comm_KeyInt(" WHEEL_OK=",cfg.active.wheel_verified);
    Comm_KeyInt(" ENC_OK=",cfg.active.encoder_verified);
    Communication_SendText("\r\n");
    for(i=0;i<2;i++) {
        V17Wheel *w=&cfg.active.wheel[i];
        Communication_SendText(i?"R ":"L ");
        Comm_KeyInt("MOTOR=",w->motor_id+1); Comm_KeyInt(" POL=",w->drive_polarity);
        Comm_KeyInt(" ENC=",w->encoder_id+1); Comm_KeyInt(" SIGN=",w->encoder_sign);
        Comm_KeyInt(" CPR=",w->cpr); Communication_SendText("\r\n");
    }
}
/* Strict decimal 0..500: no sign, whitespace, suffix, or overflow. */
static uint8_t Comm_ParseLimit(const char *s,int32_t *out)
{
    uint32_t n=0;
    if(!*s) return 0;
    for(;*s;s++) {
        if(*s<'0' || *s>'9') return 0;
        n=n*10U+(uint32_t)(*s-'0');
        if(n>500U) return 0;
    }
    *out=(int32_t)n; return 1;
}
static void Comm_Process(char *command)
{
    char *p; int32_t limit;
    V17ControlStatus v;
    for(p=command;*p;p++) if(*p>='a'&&*p<='z') *p=(char)(*p-'a'+'A');
    V17_GetControl(&v);
    if(!strcmp(command,"HELP") || !strcmp(command,"?"))
        Communication_SendText("STATUS? CAR? PARAM? ENC? DIAG? LIMIT n STOP CAR STOP ESTOP FAULT? FAULT CLEAR SAVE PWR? KEYS? BEEP BEEP? NRF? VER?\r\n");
    else if(!strcmp(command,"STATUS?") || !strcmp(command,"CAR?")) Comm_Control();
    else if(!strcmp(command,"ENC?")) Comm_Encoder();
    else if(!strcmp(command,"PARAM?")) Comm_Parameters();
    else if(!strcmp(command,"DIAG?")) {
        uint32_t gap,overruns; VehicleControl_GetTiming(&gap,&overruns);
        Comm_KeyInt("MAX_CONTROL_GAP_MS=",gap>INT32_MAX?INT32_MAX:(int32_t)gap);
        Comm_KeyInt(" OVERRUNS=",overruns>INT32_MAX?INT32_MAX:(int32_t)overruns);
        Communication_SendText("\r\n");
    }
    else if(!strcmp(command,"STOP") || !strcmp(command,"CAR STOP"))
        Comm_Result(V17_Request(V17_DISARM,1,v.context));
    else if(!strcmp(command,"ESTOP")) {
        V17_StopFromISR(V17_STOP_ESTOP); Comm_Result(V17_OK);
    }
    else if(!strcmp(command,"ESTOP CLEAR"))
        Communication_SendText("ERR LOCAL UNLOCK REQUIRED\r\n");
    else if(!strncmp(command,"LIMIT ",6)) {
        if(Comm_ParseLimit(command+6,&limit)) Comm_Result(V17_Request(V17_LIMIT,limit,v.context));
        else Communication_SendText("ERR LIMIT RANGE/FORMAT\r\n");
    }
    else if(!strcmp(command,"SAVE")) Comm_Result(V17_Request(V17_SAVE,1,v.context));
    else if(!strcmp(command,"FAULT CLEAR")) Comm_Result(V17_Request(V17_FAULT_CLEAR,1,v.context));
    else if(!strcmp(command,"FAULT?")) {
        Comm_KeyInt("FAULT ACTIVE=",v.active_faults); Comm_KeyInt(" LATCHED=",v.latched_faults);
        Comm_KeyInt(" STOP=",v.stop_reasons); Communication_SendText("\r\n");
    }
    else if(!strcmp(command,"PWR?")) {
        V17PowerStatus power; unsigned i; V17_GetPower(&power);
        for(i=0;i<3;i++) {
            Communication_SendText(i==0?"5V":i==1?"VHV":"VMT");
            if(power.valid&(1U<<i)) {
                Comm_KeyInt(" MV=",power.mv[i]); Comm_KeyInt(" MA=",power.ma[i]);
                Comm_KeyInt(" MW=",power.mw[i]);
                Comm_KeyInt(" CAL=",!!(power.calibrated&(1U<<i)));
            } else Communication_SendText(" --");
            Communication_SendText("\r\n");
        }
    }
    else if(!strcmp(command,"KEYS?")) {
        Comm_KeyInt("KEYS HELD=",BspInput_GetHeld()); Communication_SendText("\r\n");
    }
    else if(!strcmp(command,"BEEP?")) {
        Comm_KeyInt("BEEP MS=",BspBuzzer_RemainingMs()); Communication_SendText("\r\n");
    }
    else if(!strcmp(command,"BEEP")) Communication_SendText(BspBuzzer_Beep(100U)?"OK\r\n":"BUSY\r\n");
    else if(!strcmp(command,"NRF?")) Communication_SendText(s_radio_ready?"NRF READY\r\n":"NRF OFFLINE\r\n");
    else if(!strcmp(command,"VER?")) Communication_SendText(FW_PRODUCT_NAME " " FW_VERSION_STRING "\r\n");
    else if(*command) Communication_SendText("ERR UNKNOWN\r\n");
}
void Communication_Init(void)
{
    s_rx_head=s_rx_tail=s_rx_overflow=s_drop_line=s_command_length=0;
    s_tx_head=s_tx_tail=s_tx_chunk=s_tx_busy=0;
    s_radio_ready=s_radio_seen=0;
#if APP_FEATURE_UART_CLI
    (void)HAL_UART_Receive_IT(&huart1,&s_uart_rx_byte,1U);
    Communication_SendText("\r\n" FW_PRODUCT_NAME " " FW_VERSION_STRING " READY\r\n");
#endif
#if APP_FEATURE_NRF24L01 && COMM_NRF_JOYSTICK
    s_radio_ready=Nrf24_Init(&hspi2)==HAL_OK;
#endif
}
void Communication_UartRxComplete(void)
{
    uint8_t next=(uint8_t)((s_rx_head+1U)%COMM_UART_RX_BUFFER_SIZE);
    if(next!=s_rx_tail && !s_rx_overflow) {
        s_rx_buffer[s_rx_head]=s_uart_rx_byte; s_rx_head=next;
    } else s_rx_overflow=1U;
    (void)HAL_UART_Receive_IT(&huart1,&s_uart_rx_byte,1U);
}
#if APP_FEATURE_NRF24L01 && COMM_NRF_JOYSTICK
static void Comm_ReplyTelemetry(uint8_t field,uint8_t token)
{
    uint8_t reply[4]={field,token,0,0};
    if(field==CAR_TELEM_VOLTAGE || field==CAR_TELEM_CURRENT) {
        V17PowerStatus p; int32_t value; V17_GetPower(&p);
        if(field==CAR_TELEM_VOLTAGE) {
            value=p.mv[2];
            if(!(p.valid&4U) || value<0 || value>=65535) value=65535;
        } else {
            value=p.ma[2];
            if(!(p.valid&4U) || value<-32767 || value>32767) value=-32768;
        }
        reply[2]=(uint8_t)value; reply[3]=(uint8_t)((uint16_t)value>>8);
    } else if(field==CAR_TELEM_WHEELS || field==CAR_TELEM_FAULT) {
        V17ControlStatus v; V17_GetControl(&v);
        if(field==CAR_TELEM_WHEELS) {
            reply[2]=(uint8_t)(v.applied_lr[0]/10); reply[3]=(uint8_t)(v.applied_lr[1]/10);
        } else {
            reply[2]=v.active_faults|v.latched_faults; reply[3]=v.stop_reasons!=0;
        }
    } else if(field==CAR_TELEM_MAPPING) {
        reply[2]=(APP_RC_THROTTLE_BYTE?CAR_MAP_THROTTLE_SECOND:0U)|
            (APP_RC_THROTTLE_SIGN<0?CAR_MAP_THROTTLE_INVERT:0U)|
            (APP_RC_STEERING_SIGN<0?CAR_MAP_STEERING_INVERT:0U);
    } else if(field>=CAR_TELEM_LIMIT && field<=CAR_TELEM_POWER) {
        int32_t value=-32768;
        if(field==CAR_TELEM_LIMIT) {
            V17ConfigStatus c; V17_GetConfig(&c); value=c.active.remote_limit;
        } else if(field==CAR_TELEM_RPM_L || field==CAR_TELEM_RPM_R) {
            V17EncoderStatus e; uint8_t i=(uint8_t)(field-CAR_TELEM_RPM_L); V17_GetEncoder(&e);
            if((e.rpm_valid&(1U<<i)) && HAL_GetTick()-e.sample_ms<=500U &&
                e.rpm[i]>=-32767 && e.rpm[i]<=32767) value=e.rpm[i];
        } else {
            V17PowerStatus p; V17_GetPower(&p);
            if(p.valid&4U) {
                int32_t units=p.mw[2]/100;
                if(units>=-32767 && units<=32767) value=units;
            }
        }
        reply[2]=(uint8_t)value; reply[3]=(uint8_t)((uint16_t)value>>8);
    } else return;
    (void)Nrf24_SendTelemetry(reply,sizeof(reply));
}
#endif
void Communication_Task10ms(void)
{
    unsigned budget=32;
    while(budget--) {
        char ch; uint32_t p=__get_PRIMASK(); __disable_irq();
        if(s_rx_overflow) {
            s_rx_tail=s_rx_head; s_rx_overflow=0; s_drop_line=1; s_command_length=0;
        }
        if(s_rx_tail==s_rx_head) { __set_PRIMASK(p); break; }
        ch=(char)s_rx_buffer[s_rx_tail];
        s_rx_tail=(uint8_t)((s_rx_tail+1U)%COMM_UART_RX_BUFFER_SIZE);
        __set_PRIMASK(p);
        if(ch=='\r'||ch=='\n') {
            if(!s_drop_line && s_command_length) {
                s_command[s_command_length]='\0'; Comm_Process(s_command);
            }
            s_drop_line=s_command_length=0;
        } else if(!s_drop_line) {
            if(ch<32 || ch>126 || s_command_length>=COMM_COMMAND_BUFFER_SIZE-1U) {
                s_drop_line=1; s_command_length=0;
            } else s_command[s_command_length++]=ch;
        }
    }
#if APP_FEATURE_NRF24L01 && COMM_NRF_JOYSTICK
    if(s_radio_ready) {
        uint8_t payload[COMM_NRF_PAYLOAD_SIZE], packet, field=0, token=0, have=0;
        int16_t t=0,a=0;
        for(packet=0;packet<3;packet++) {
            int16_t nt,na;
            uint8_t n=Nrf24_Receive(payload,sizeof(payload));
            if(!n) break;
            if(!VehicleControl_DecodeJoystick(payload,n,&nt,&na)) {
                VehicleControl_InvalidFrame(); have=0; field=0; continue;
            }
            t=nt; a=na; have=1;
            /* Latest valid command wins; an older neutral in this batch cannot
             * enable driving if the newest command is non-neutral. The former
             * multi-frame ARM qualification has been removed. */
            field=(payload[2]>=CAR_TELEM_VOLTAGE && payload[2]<=CAR_TELEM_POWER)?payload[2]:0;
            token=payload[3];
        }
        if(have) {
            s_radio_tick=HAL_GetTick(); s_radio_seen=1;
            (void)VehicleControl_SetRemoteCommand(t,a);
        }
        if(field) Comm_ReplyTelemetry(field,token);
    }
#endif
}
uint8_t Communication_IsRadioReady(void) { return s_radio_ready; }
void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
{
    if(huart->Instance==USART1) Communication_UartRxComplete();
}
void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart)
{
    if(huart->Instance==USART1) {
        s_rx_overflow=1U; (void)HAL_UART_Receive_IT(&huart1,&s_uart_rx_byte,1U);
    }
}
void HAL_UART_TxCpltCallback(UART_HandleTypeDef *huart)
{
    if(huart->Instance==USART1) {
        s_tx_tail=(uint16_t)((s_tx_tail+s_tx_chunk)%COMM_UART_TX_BUFFER_SIZE);
        s_tx_busy=0U; Comm_TxKick();
    }
}
