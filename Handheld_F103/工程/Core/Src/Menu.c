#include "main.h"
#include "Menu.h"
#include "Key.h"
#include "NRF24L01.h"
#include "OLED.h"
#include "Rocker.h"
#include "Dashboard.h"

static CarReadings car;
static uint32_t last_tx, last_draw, requested_at;
static uint8_t page, field_index, token, pending, request_next = 1;
static uint8_t ack, lcd_row = 8;
static uint8_t ack_ring[100], ack_next;

static void RecordAck(uint8_t success)
{
    if (car.ack_count == 100U) car.ack_success -= ack_ring[ack_next];
    else ++car.ack_count;
    ack_ring[ack_next] = success;
    car.ack_success += success;
    ack_next = (uint8_t)((ack_next + 1U) % 100U);
}

static int8_t SignedGear(uint8_t code)
{
    return (code & 0x10U) ? -(int8_t)(code & 0x0fU) : (int8_t)code;
}

static void ReceiveReply(uint32_t now)
{
    const uint8_t *p = NRF24L01_RxPacket;
    uint8_t field;
    if (NRF24L01_Receive() != 1 || !pending) return;
    if (now - requested_at >= 50U || p[0] != pending || p[1] != token) return;
    field = pending - CAR_TELEM_VOLTAGE;
    if (pending == CAR_TELEM_WHEELS &&
        ((int8_t)p[2] < -100 || (int8_t)p[2] > 100 || (int8_t)p[3] < -100 || (int8_t)p[3] > 100)) return;
    if (pending == CAR_TELEM_FAULT && ((p[2] & ~3U) || p[3] > 1U)) return;
    if (pending == CAR_TELEM_MAPPING && ((p[2] & ~7U) || p[3])) return;
    car.word[field] = (uint16_t)(p[2] | ((uint16_t)p[3] << 8));
    car.seen |= (uint16_t)(1U << field);
    car.received[field] = now;
    pending = 0;
}

void Handset_Init(void)
{
    Rocker_Init();
    last_tx = HAL_GetTick() - 25U;
    last_draw = HAL_GetTick() - 100U;
}

void Handset_Task(void)
{
    uint32_t now = HAL_GetTick();
    uint8_t key;
    ReceiveReply(now);
    if (now - last_tx >= 25U) {
        last_tx = now;
        car.adc_invalid = !Rocker_ReadPacket(NRF24L01_TxPacket);
        NRF24L01_TxPacket[2] = NRF24L01_TxPacket[3] = 0;
        if (!car.adc_invalid) {
            if (request_next) {
                pending = CAR_TELEM_VOLTAGE + field_index;
                field_index = (field_index + 1U) % CAR_TELEM_FIELDS;
                NRF24L01_TxPacket[2] = pending;
                NRF24L01_TxPacket[3] = ++token;
                requested_at = now;
            }
            request_next ^= 1U;
            ack = NRF24L01_Send() == 1U;
            RecordAck(ack);
        } else {
            /* No valid sample: no command, no fake ACK sample. Car owns expiry. */
            ack = 0;
        }
    }
    key = Key_GetNum();
    if (key) {
        page = (uint8_t)((page + (key == 1U ? 2U : 1U)) % 3U);
        last_draw = now - 100U;
        lcd_row = 8;
    }
    if (lcd_row == 8 && now - last_draw >= 100U) {
        last_draw = now;
        Dashboard_Draw(page, SignedGear(NRF24L01_TxPacket[1]),
                       SignedGear(NRF24L01_TxPacket[0]), ack, &car, now);
        lcd_row = 0;
    }
    /* Transfer one SSD1306 page per pass so keys and radio keep being polled. */
    if (lcd_row < 8) {
        OLED_UpdateArea(0, lcd_row * 8, 128, 8);
        ++lcd_row;
    }
    HAL_Delay(1);
}
