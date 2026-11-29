#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "app.h"
#include "lora_radio.h"
#include "app_config.h"
static uint32_t now;static unsigned radio_ok=1,sensor_ok=1,send_count,rx_count;
static int16_t temperature=250;
static RadioEvent event;static uint8_t incoming[16],sent[16];
static char screen[4][17];
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL app line %d: %s\n",__LINE__,#x);exit(1);}}while(0)
uint32_t HAL_GetTick(void){return now;}
DHT11Status DHT11_Read(DHT11Reading *r){if(!sensor_ok)return DHT11_TIMEOUT;r->temperature_x10=temperature;r->humidity_x10=600;return DHT11_OK;}
int OLED_Init(void){return 1;}
int OLED_WriteLine(uint8_t row,const char *text){snprintf(screen[row],17,"%s",text);return 1;}
int Radio_Init(void){return (int)radio_ok;}
int Radio_Standby(void){return (int)radio_ok;}
int Radio_Send(const uint8_t *f){++send_count;memcpy(sent,f,16);return (int)radio_ok;}
int Radio_Receive(uint32_t timeout){CHECK(timeout>0&&timeout<=1500);++rx_count;return (int)radio_ok;}
RadioEvent Radio_Poll(uint8_t *f,uint8_t *size){RadioEvent e=event;event=RADIO_NONE;*size=0;if(e==RADIO_RX_DONE){memcpy(f,incoming,16);*size=16;}return e;}
static void step(uint32_t ms,RadioEvent e){now=ms;event=e;App_Process();}
static void make_ack(int wrong){TelemetryPacket p;CHECK(Telemetry_Decode(&p,sent,16));p.type=TELEMETRY_ACK;if(wrong)p.sequence++;CHECK(Telemetry_Encode(incoming,&p));}
int main(void){const AppSnapshot *s;TelemetryPacket packet;
    App_Init();CHECK(strcmp(App_StatusText(),"waiting")==0);
    step(999,RADIO_NONE);CHECK(send_count==0);
    step(1000,RADIO_NONE);s=App_GetSnapshot();CHECK(send_count==1&&s->state==ACK_TX);
    step(1020,RADIO_TX_DONE);CHECK(App_GetSnapshot()->state==ACK_WAIT);CHECK(strcmp(App_StatusText(),"waiting")==0);
    CHECK(strstr(screen[0],"25.0")!=NULL&&strstr(screen[1],"60.0")!=NULL);
    make_ack(1);step(1050,RADIO_RX_DONE);CHECK(App_GetSnapshot()->state==ACK_WAIT&&rx_count==2);
    make_ack(0);step(1080,RADIO_RX_DONE);CHECK(App_GetSnapshot()->state==ACK_SUCCESS);CHECK(strcmp(App_StatusText(),"success")==0);
    step(3000,RADIO_NONE);CHECK(send_count==2);step(3020,RADIO_TX_DONE);
    temperature=310;step(4520,RADIO_NONE);CHECK(App_GetSnapshot()->state==ACK_RETRY);
    step(4620,RADIO_NONE);CHECK(send_count==3&&App_GetSnapshot()->attempts==2);
    CHECK(Telemetry_Decode(&packet,sent,16)&&packet.temperature_x10==250); /* Retries keep the old snapshot. */
    step(4640,RADIO_TX_DONE);step(5000,RADIO_NONE);CHECK(App_GetSnapshot()->reading.temperature_x10==310);
    step(6140,RADIO_NONE);step(6240,RADIO_NONE);CHECK(send_count==4&&App_GetSnapshot()->attempts==3);
    step(6260,RADIO_TX_DONE);step(7760,RADIO_NONE);CHECK(App_GetSnapshot()->state==ACK_ERROR);
    CHECK(strcmp(App_StatusText(),"error")==0);step(7800,RADIO_NONE);CHECK(send_count==4);
    sensor_ok=0;radio_ok=1;send_count=0;now=0;App_Init();step(1000,RADIO_NONE);
    CHECK(send_count==0&&!App_GetSnapshot()->sensor_valid&&strcmp(App_StatusText(),"error")==0);
    sensor_ok=1;radio_ok=0;send_count=0;now=0;App_Init();step(1000,RADIO_NONE);
    CHECK(send_count==0&&strcmp(App_StatusText(),"error")==0);
    sensor_ok=1;radio_ok=1;send_count=0;now=0;App_Init();step(1000,RADIO_NONE);step(1020,RADIO_TX_DONE);
    make_ack(0);step(2520,RADIO_RX_DONE);CHECK(App_GetSnapshot()->state==ACK_RETRY);CHECK(strcmp(App_StatusText(),"success")!=0);
    puts("application ACK-only-success/retry/snapshot/sensor-failure/radio-failure tests passed");return 0;
}
