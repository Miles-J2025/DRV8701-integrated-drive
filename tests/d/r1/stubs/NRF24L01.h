#include <stdint.h>
extern uint8_t NRF24L01_TxPacket[4], NRF24L01_RxPacket[4];
uint8_t NRF24L01_Send(void);
uint8_t NRF24L01_Receive(void);
