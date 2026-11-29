#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "main.h"
#include "spi.h"
#include "sx126x_hal.h"
static uint32_t tick;static unsigned busy,fail_spi,nss=1;
SPI_HandleTypeDef hspi1;
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL radio HAL line %d: %s\n",__LINE__,#x);exit(1);}}while(0)
void HAL_GPIO_WritePin(void *p,uint16_t pin,GPIO_PinState v){if(p==LORA_NSS_GPIO_Port&&pin==LORA_NSS_Pin)nss=v;}
GPIO_PinState HAL_GPIO_ReadPin(void *p,uint16_t pin){(void)p;(void)pin;return (GPIO_PinState)busy;}
uint32_t HAL_GetTick(void){return tick++;}
void HAL_Delay(uint32_t ms){tick+=ms;}
void Timebase_DelayUs(uint16_t us){(void)us;}
HAL_StatusTypeDef HAL_SPI_Transmit(SPI_HandleTypeDef *h,uint8_t *b,uint16_t n,uint32_t t){(void)h;(void)b;(void)n;(void)t;return fail_spi?HAL_ERROR:HAL_OK;}
HAL_StatusTypeDef HAL_SPI_Receive(SPI_HandleTypeDef *h,uint8_t *b,uint16_t n,uint32_t t){(void)h;(void)t;memset(b,0,n);return fail_spi?HAL_ERROR:HAL_OK;}
int main(void){uint8_t cmd=0x80,b[2]={0};
    fail_spi=1;CHECK(sx126x_hal_write(NULL,&cmd,1,b,1)==SX126X_HAL_STATUS_ERROR);CHECK(nss==1);
    fail_spi=0;CHECK(sx126x_hal_write(NULL,&cmd,1,b,1)==SX126X_HAL_STATUS_OK);CHECK(nss==1);
    busy=1;tick=0;CHECK(sx126x_hal_write(NULL,&cmd,1,b,1)==SX126X_HAL_STATUS_ERROR);CHECK(nss==1&&tick<200);
    busy=0;fail_spi=1;CHECK(sx126x_hal_read(NULL,&cmd,1,b,2)==SX126X_HAL_STATUS_ERROR);CHECK(nss==1);
    puts("radio HAL SPI-failure/NSS-release/BUSY-timeout tests passed");return 0;}
