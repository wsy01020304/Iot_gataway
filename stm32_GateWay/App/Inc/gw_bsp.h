#ifndef GW_BSP_H
#define GW_BSP_H
#include "flash_ring.h"
#include "main.h"
void Bsp_Init(void);
int Bsp_LoraTransfer(const uint8_t *tx, uint8_t *rx, uint16_t n);
int Bsp_EspTx(const uint8_t *p, uint16_t n);
int Bsp_EspRxStart(void);
int Bsp_EspHealthy(void);
void Bsp_EspDiagnostics(uint16_t *error, uint16_t *bytes);
int Bsp_ModbusTx(const uint8_t *p, uint16_t n);
void Bsp_ModbusRxStart(void);
int Bsp_FlashProbe(void);
FlashIo Bsp_FlashIo(void);
uint32_t Bsp_Cycles(void);
void Bsp_UartIdleIRQ(UART_HandleTypeDef *h);
#endif
