#include "Dashboard.h"
#include "OLED.h"
#include <stdio.h>
#include <string.h>
#include "dashboard_tiles.inc"

static void Text(int x, int y, const char *s)
{
    OLED_ShowString(x, y, (char *)s, OLED_6X8);
}

static void Right(int edge, int y, const char *s)
{
    int x = edge - (int)strlen(s) * 6;
    if (x >= 0) Text(x, y, s);
}

static void Header(const char *page, const char *status)
{
    Text(2, 1, page);
    OLED_ReverseArea(0, 0, (uint8_t)(4U + strlen(page) * 6U), 10);
    Right(128, 1, status);
}

static uint8_t Fresh(const CarReadings *car, uint8_t field, uint32_t now)
{
    uint8_t i = field - CAR_TELEM_VOLTAGE;
    return i < CAR_TELEM_FIELDS && (car->seen & (1U << i)) && now - car->received[i] < CAR_TELEM_STALE_MS;
}

static void Age(char *text, const CarReadings *car, uint8_t field, uint32_t now)
{
    uint8_t index = field - CAR_TELEM_VOLTAGE;
    if (Fresh(car, field, now))
        sprintf(text, "%luMS", (unsigned long)(now - car->received[index]));
    else strcpy(text, (car->seen & (1U << index)) ? "STALE" : "WAIT");
}

static void Fixed2(char *text, int32_t milli, char unit)
{
    uint32_t mag = milli < 0 ? 0U - (uint32_t)milli : (uint32_t)milli;
    uint32_t centi = mag / 10U + (mag % 10U >= 5U);
    sprintf(text, "%s%lu.%02lu%c", milli < 0 ? "-" : "",
            (unsigned long)(centi / 100U), (unsigned long)(centi % 100U), unit);
}

static void PowerValue(char *text, const CarReadings *car, uint8_t field, uint32_t now)
{
    uint16_t raw = car->word[field - CAR_TELEM_VOLTAGE];
    uint8_t voltage = field == CAR_TELEM_VOLTAGE;
    if (!Fresh(car, field, now) || raw == (voltage ? 0xffffU : 0x8000U)) {
        strcpy(text, voltage ? "--.--V" : "--.--A");
        return;
    }
    Fixed2(text, voltage ? (int32_t)raw : (int16_t)raw, voltage ? 'V' : 'A');
}

static const char *Fault(const CarReadings *car, uint32_t now)
{
    uint16_t flags = car->word[CAR_TELEM_FAULT - CAR_TELEM_VOLTAGE];
    if (!Fresh(car, CAR_TELEM_FAULT, now)) return "--";
    if (flags & 0x100U) return "ESTOP";
    switch (flags & 3U) {
    case 1: return "M1 FLT";
    case 2: return "M2 FLT";
    case 3: return "M1+M2";
    default: return "NO FLT";
    }
}

static int clamp(int value,int lo,int hi)
{
    return value < lo ? lo : value > hi ? hi : value;
}

static void Wheel(int x, const char *name, int8_t percent, uint8_t valid)
{
    char text[8]; int zero=x+29, i, tip;
    Text(x, 12, name);
    if (!valid) { OLED_ShowString(x, 20, "--%", OLED_8X16); return; }
    sprintf(text, "%s%d%%", percent > 0 ? "+" : "", (int)percent);
    OLED_ShowString(x, 20, text, OLED_8X16);
    for(i=x+2;i<=x+56;i+=3) OLED_DrawPoint(i,39);
    OLED_DrawLine(zero,36,zero,43);
    /* Same full scale as v1.7 car; old >50% readings are saturated visually,
       but the exact numerical percentage is retained. */
    tip=zero+clamp(percent,-50,50)*27/50;
    if(tip!=zero) OLED_DrawRectangle(tip<zero?tip:zero,37,
        (uint8_t)(tip<zero?zero-tip+1:tip-zero+1),4,OLED_FILLED);
}

static void Pair(int y,const char *label,const char *value)
{
    Text(0,y,label); Right(128,y,value);
}

void Dashboard_Draw(uint8_t page, int8_t throttle, int8_t steer,
                    uint8_t acknowledged, const CarReadings *car, uint32_t now)
{
    char volts[16], text[20], amps[16];
    const char *fault=Fault(car,now);
    uint8_t fault_valid=Fresh(car,CAR_TELEM_FAULT,now);
    uint16_t wheels=car->word[CAR_TELEM_WHEELS-CAR_TELEM_VOLTAGE];
    uint8_t wheels_valid=Fresh(car,CAR_TELEM_WHEELS,now);
    uint8_t map_valid=Fresh(car,CAR_TELEM_MAPPING,now);
    uint8_t map=(uint8_t)car->word[CAR_TELEM_MAPPING-CAR_TELEM_VOLTAGE];
    const char *head= car->adc_invalid?"ADC WAIT":fault_valid && strcmp(fault,"NO FLT") ? fault :
        acknowledged ? "ACK OK" : "NO ACK";
    OLED_Clear();
    PowerValue(volts,car,CAR_TELEM_VOLTAGE,now);
    PowerValue(amps,car,CAR_TELEM_CURRENT,now);
    if (page==0) {
        int t=throttle, s=steer;
        if(map_valid) {
            if(!(map&CAR_MAP_THROTTLE_SECOND)) { t=steer; s=throttle; }
            if(map&CAR_MAP_THROTTLE_INVERT) t=-t;
            if(map&CAR_MAP_STEERING_INVERT) s=-s;
        }
        Header("DRIVE 1/3",head);
        if(car->adc_invalid) { Text(20,28,"ADC UNAVAILABLE"); }
        else {
            OLED_ShowImage(0,16,50,32,throttle_tiles[clamp(t,-5,5)+5]);
            OLED_ShowImage(58,16,68,32,steer_tiles[clamp(s,-5,5)+5]);
        }
        OLED_DrawLine(0,54,127,54);
        if(Fresh(car,CAR_TELEM_LIMIT,now) && car->word[CAR_TELEM_LIMIT-CAR_TELEM_VOLTAGE]<=500U)
            sprintf(text,"LIM %u%%",(unsigned)car->word[CAR_TELEM_LIMIT-CAR_TELEM_VOLTAGE]/10U);
        else strcpy(text,"LIM --");
        Text(0,56,text); Right(128,56,map_valid?"MAP OK":"MAP --");
    } else if(page==1) {
        Header("CAR 2/3",head);
        Wheel(1,"LEFT",(int8_t)wheels,wheels_valid);
        Wheel(66,"RIGHT",(int8_t)(wheels>>8),wheels_valid);
        OLED_DrawLine(63,12,63,44); OLED_DrawLine(0,46,127,46);
        Text(0,48,volts); Right(128,48,amps);
        if(Fresh(car,CAR_TELEM_POWER,now) && car->word[CAR_TELEM_POWER-CAR_TELEM_VOLTAGE]!=0x8000U)
            Fixed2(text,(int32_t)(int16_t)car->word[CAR_TELEM_POWER-CAR_TELEM_VOLTAGE]*100,'W');
        else strcpy(text,"--W");
        Text(0,56,text); Right(128,56,"EST");
    } else {
        Header("LINK 3/3",head);
        if(car->ack_count) sprintf(text,"%u%% %u TX",(unsigned)car->ack_success*100U/car->ack_count,(unsigned)car->ack_count);
        else strcpy(text,"--");
        Pair(12,"ACK RATE",text);
        Age(text,car,CAR_TELEM_WHEELS,now); Pair(22,"PWM AGE",text);
        Age(text,car,CAR_TELEM_FAULT,now); Pair(32,"FLT AGE",text);
        if(Fresh(car,CAR_TELEM_RPM_L,now) && car->word[CAR_TELEM_RPM_L-CAR_TELEM_VOLTAGE]!=0x8000U)
            sprintf(text,"%d",(int)(int16_t)car->word[CAR_TELEM_RPM_L-CAR_TELEM_VOLTAGE]);
        else strcpy(text,"--");
        Pair(42,"RPM L",text);
        if(Fresh(car,CAR_TELEM_RPM_R,now) && car->word[CAR_TELEM_RPM_R-CAR_TELEM_VOLTAGE]!=0x8000U)
            sprintf(text,"%d",(int)(int16_t)car->word[CAR_TELEM_RPM_R-CAR_TELEM_VOLTAGE]);
        else strcpy(text,"--");
        Pair(54,"RPM R",text);
    }
}
