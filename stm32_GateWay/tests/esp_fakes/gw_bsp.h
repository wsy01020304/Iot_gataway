#include "gateway.h"
int Bsp_EspTx(const uint8_t *data, uint16_t length);
int Bsp_EspRxStart(void);
int Bsp_EspHealthy(void);
void Bsp_EspDiagnostics(uint16_t *error, uint16_t *bytes);
