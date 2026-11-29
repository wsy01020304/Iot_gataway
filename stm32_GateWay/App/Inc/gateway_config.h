#ifndef GATEWAY_CONFIG_H
#define GATEWAY_CONFIG_H
/* Fill locally; never put real Wi-Fi passwords / cloud keys in shared source. */
#include "gateway_secrets.h"
#ifndef GW_WIFI_SSID
#define GW_WIFI_SSID ""
#endif
#ifndef GW_WIFI_PASSWORD
#define GW_WIFI_PASSWORD ""
#endif
#ifndef GW_MQTT_CLIENT_ID
#define GW_MQTT_CLIENT_ID ""
#endif
#ifndef GW_MQTT_TOPIC
#define GW_MQTT_TOPIC "gateway"
#endif
#define GW_MQTT_HOST "bemfa.com"
#define GW_MQTT_PORT 9501U
/* 巴法云现场无PUBACK但可回传；关闭此项可恢复纯PUBACK模式。 */
#define GW_MQTT_ECHO_CONFIRM 1
#define GW_MODBUS_ADDRESS 1U
#define GW_LORA_STALE_MS 10000U
#define GW_MODBUS_STALE_MS 10000U
/* Upper 8 MB reserved for telemetry; lower 8 MB retained for existing board data. */
#define GW_FLASH_BASE 0x800000UL
#define GW_FLASH_SECTORS 2048U
#endif
