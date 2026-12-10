#ifndef HANDSET_ROCKER_H
#define HANDSET_ROCKER_H
#include <stdint.h>
void Rocker_Init(void);
/* Returns 1 only for a completed, valid ADC scan. Never synthesize neutral. */
uint8_t Rocker_ReadPacket(uint8_t *packet);
#endif
