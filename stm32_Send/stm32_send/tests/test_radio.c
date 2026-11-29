#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "main.h"
#include "sx126x_hal.h"
#include "lora_radio.h"
static uint8_t registers[8192],fifo[256];
static uint16_t irq;static uint32_t tick;static int responsive=1,transport_error,rxen,fail_cleanup;
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL radio line %d: %s\n",__LINE__,#x);exit(1);}}while(0)
uint32_t HAL_GetTick(void){return tick;}
void HAL_GPIO_WritePin(void *port,uint16_t pin,GPIO_PinState v){(void)port;if(pin==LORA_RXEN_Pin)rxen=v;}
sx126x_hal_status_t sx126x_hal_reset(const void *ctx){(void)ctx;memset(registers,0,sizeof(registers));irq=0;return SX126X_HAL_STATUS_OK;}
sx126x_hal_status_t sx126x_hal_wakeup(const void *ctx){(void)ctx;return SX126X_HAL_STATUS_OK;}
sx126x_hal_status_t sx126x_hal_write(const void *ctx,const uint8_t *c,uint16_t n,const uint8_t *data,uint16_t len){
    unsigned addr;(void)ctx;(void)n;if(transport_error)return SX126X_HAL_STATUS_ERROR;
    if(c[0]==0x0D){addr=((unsigned)c[1]<<8)|c[2];if(fail_cleanup&&addr==0x902)return SX126X_HAL_STATUS_ERROR;CHECK(addr+len<=sizeof(registers));memcpy(registers+addr,data,len);}
    else if(c[0]==0x0E){CHECK((unsigned)c[1]+len<=sizeof(fifo));memcpy(fifo+c[1],data,len);}
    else if(c[0]==0x02)irq&=(uint16_t)~(((uint16_t)c[1]<<8)|c[2]);
    else if(c[0]==0x83)CHECK(rxen==0);
    else if(c[0]==0x82)CHECK(rxen==1);
    return SX126X_HAL_STATUS_OK;
}
sx126x_hal_status_t sx126x_hal_read(const void *ctx,const uint8_t *c,uint16_t n,uint8_t *data,uint16_t len){
    unsigned addr;(void)ctx;(void)n;if(transport_error)return SX126X_HAL_STATUS_ERROR;memset(data,0,len);
    if(!responsive)return SX126X_HAL_STATUS_OK;
    if(c[0]==0xC0)data[0]=0x24;
    else if(c[0]==0x1D){addr=((unsigned)c[1]<<8)|c[2];CHECK(addr+len<=sizeof(registers));memcpy(data,registers+addr,len);}
    else if(c[0]==0x12){data[0]=(uint8_t)(irq>>8);data[1]=(uint8_t)irq;}
    else if(c[0]==0x13){data[0]=16;data[1]=128;}
    else if(c[0]==0x1E)memcpy(data,fifo+c[1],len);
    return SX126X_HAL_STATUS_OK;
}
int main(void){uint8_t frame[16]={0x54,0x48},out[16],size;
    responsive=0;CHECK(!Radio_Init());CHECK(rxen==0);
    responsive=1;CHECK(Radio_Init());CHECK(registers[0x740]==0x14&&registers[0x741]==0x24);
    CHECK(Radio_Send(frame));irq=1;Radio_NotifyIrq();CHECK(Radio_Poll(out,&size)==RADIO_TX_DONE);
    CHECK(Radio_Receive(1500));CHECK(rxen==1);memcpy(fifo+128,frame,16);
    registers[0x902]=1;registers[0x944]=0;
    irq=2;Radio_NotifyIrq();CHECK(Radio_Poll(out,&size)==RADIO_RX_DONE);CHECK(size==16&&memcmp(frame,out,16)==0&&rxen==0);
    CHECK(registers[0x902]==0&&(registers[0x944]&2)!=0);
    CHECK(Radio_Receive(100));registers[0x902]=1;registers[0x944]=0;
    irq=0x42;Radio_NotifyIrq();CHECK(Radio_Poll(out,&size)==RADIO_BAD_PACKET&&size==0&&rxen==0);
    CHECK(registers[0x902]==0&&(registers[0x944]&2)!=0);
    CHECK(Radio_Receive(100));fail_cleanup=1;irq=2;Radio_NotifyIrq();CHECK(Radio_Poll(out,&size)==RADIO_FAULT&&rxen==0);fail_cleanup=0;
    CHECK(Radio_Receive(100));transport_error=1;Radio_NotifyIrq();CHECK(Radio_Poll(out,&size)==RADIO_FAULT);CHECK(rxen==0);
    puts("SX1262 probe/configuration/TX/RX/CRC-error/fault RF-switch tests passed");return 0;
}
