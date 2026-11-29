#ifndef TEST_SPI_H
#define TEST_SPI_H
#include <stdint.h>
typedef struct { int unused; } SPI_HandleTypeDef;
extern SPI_HandleTypeDef hspi1;
typedef enum { HAL_OK=0,HAL_ERROR=1 } HAL_StatusTypeDef;
HAL_StatusTypeDef HAL_SPI_Transmit(SPI_HandleTypeDef*,uint8_t*,uint16_t,uint32_t);
HAL_StatusTypeDef HAL_SPI_Receive(SPI_HandleTypeDef*,uint8_t*,uint16_t,uint32_t);
#endif
