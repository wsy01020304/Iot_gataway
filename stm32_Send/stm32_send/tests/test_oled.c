#include <stdio.h>
#include <stdlib.h>
#include "main.h"
#include "oled.h"
static unsigned writes, stuck_clock, nack;static uint16_t micros;
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL OLED line %d: %s\n",__LINE__,#x);exit(1);}}while(0)
void HAL_GPIO_WritePin(void *p,uint16_t pin,GPIO_PinState v){(void)p;(void)pin;(void)v;++writes;}
GPIO_PinState HAL_GPIO_ReadPin(void *p,uint16_t pin){(void)p;return pin==OLED_SCL_Pin?(stuck_clock?0:1):(nack?1:0);}
void HAL_Delay(uint32_t ms){(void)ms;}
uint16_t Timebase_Micros(void){return micros++;}
void Timebase_DelayUs(uint16_t us){micros=(uint16_t)(micros+us);}
int main(void){
    nack=1;CHECK(!OLED_Init());CHECK(writes<1000);nack=0;writes=0;
    CHECK(OLED_Init());CHECK(OLED_WriteLine(0,"Temp:25.0 C"));CHECK(OLED_WriteLine(3,"success"));
    CHECK(OLED_WriteLine(1,"this text is longer than sixteen columns"));
    CHECK(!OLED_WriteLine(4,"bad row"));CHECK(!OLED_WriteLine(0,NULL));
    stuck_clock=1;writes=0;CHECK(!OLED_WriteLine(0,"clock stuck"));CHECK(writes<1000);
    puts("OLED ACK/missing-device/clock-timeout/row-bounds tests passed");return 0;
}
