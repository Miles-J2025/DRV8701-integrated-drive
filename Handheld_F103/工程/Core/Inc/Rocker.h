#ifndef HANDSET_ROCKER_H
#define HANDSET_ROCKER_H
#include <stdint.h>
void Rocker_Init(void);
void Rocker_ReadPacket(uint8_t *packet);
#endif
