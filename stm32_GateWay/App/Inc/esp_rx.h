#ifndef ESP_RX_H
#define ESP_RX_H
#include "gw_core.h"
typedef struct
{
    char line[256];
    size_t used;
    uint32_t ipd;
    MqttParser mqtt;
    uint16_t puback;
    uint16_t suback, echo_packet_id;
    const char *expected_topic, *expected_payload;
    uint8_t echo_matched;
    uint8_t ok, send_ok, prompt, connack, pong, error, ready;
} EspRx;
void EspRx_Feed(EspRx *r, uint8_t byte);
#endif
