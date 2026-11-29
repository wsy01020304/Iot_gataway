#include <stdio.h>
#include <stdlib.h>
#include "main.h"
#include "dht11.h"
static uint32_t micros, released_at;
static unsigned pin_high=1, mask, waveform, released, stopped_timer;
static uint8_t wire_bytes[5]={60,0,25,0,85};
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL DHT line %d: %s\n",__LINE__,#x);exit(1);}}while(0)
void HAL_GPIO_WritePin(void *p,uint16_t pin,GPIO_PinState v){
    (void)p;(void)pin;
    if(!v)released=0;
    else if(waveform&&!released){released=1;released_at=micros;}
}
GPIO_PinState HAL_GPIO_ReadPin(void *p,uint16_t pin){
    uint32_t elapsed,high;unsigned bit;(void)p;(void)pin;
    if(!waveform)return (GPIO_PinState)pin_high;
    elapsed=micros-released_at;
    if(elapsed<20)return 1;
    if(elapsed<100)return 0;
    if(elapsed<180)return 1;
    elapsed-=180;
    for(bit=0;bit<40;++bit){
        if(elapsed<50)return 0;
        elapsed-=50;
        high=(wire_bytes[bit/8]&(0x80U>>(bit%8)))?70:27;
        if(elapsed<high)return 1;
        elapsed-=high;
    }
    return 0;
}
void HAL_Delay(uint32_t ms){micros+=ms*1000;}
uint32_t __get_PRIMASK(void){return mask;}
void __disable_irq(void){mask=1;}
void __set_PRIMASK(uint32_t m){mask=m;}
uint16_t Timebase_Micros(void){if(stopped_timer)return (uint16_t)micros;return (uint16_t)micros++;}
void Timebase_DelayUs(uint16_t us){micros+=us;}
int main(void){
    uint8_t b[5]={60,0,25,0,85};DHT11Reading r;
    CHECK(DHT11_Decode(b,&r)==DHT11_OK);CHECK(r.temperature_x10==250&&r.humidity_x10==600);
    b[4]++;CHECK(DHT11_Decode(b,&r)==DHT11_CHECKSUM);b[4]--;
    b[0]=101;b[4]=(uint8_t)(101+25);CHECK(DHT11_Decode(b,&r)==DHT11_RANGE);
    pin_high=1;mask=0;CHECK(DHT11_Read(&r)==DHT11_TIMEOUT);CHECK(mask==0);
    pin_high=0;mask=1;CHECK(DHT11_Read(&r)==DHT11_TIMEOUT);CHECK(mask==1);
    mask=0;waveform=1;micros=65500;CHECK(DHT11_Read(&r)==DHT11_OK);
    CHECK(r.temperature_x10==250&&r.humidity_x10==600&&mask==0);
    wire_bytes[4]++;CHECK(DHT11_Read(&r)==DHT11_CHECKSUM);CHECK(mask==0);
    waveform=0;pin_high=1;stopped_timer=1;CHECK(DHT11_Read(&r)==DHT11_TIMEOUT);CHECK(mask==0);
    puts("DHT11 checksum/range/disconnected-line/IRQ-restoration tests passed");return 0;
}

