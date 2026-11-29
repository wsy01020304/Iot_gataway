#ifndef TEST_GATEWAY_H
#define TEST_GATEWAY_H
#include "gw_core.h"
typedef void *osMessageQueueId_t;
typedef void *StreamBufferHandle_t;
#include "gw_route.h"
typedef struct
{
    uint8_t mqtt_connected;
    uint32_t cloud_count;
    uint16_t esp_state, esp_at_step, esp_uart_diag, esp_rx_bytes;
    uint16_t esp_probe_used;
    uint8_t esp_probe[512];
    uint16_t esp_mqtt_probe_used, esp_failure_state;
    uint8_t esp_mqtt_probe[64];
} GwStatus;
extern GwStatus gw_status;
extern osMessageQueueId_t gw_cloud_queue, gw_ack_queue, gw_baseline_queue;
extern StreamBufferHandle_t gw_esp_stream;
#define osOK 0
#define ESP_RESET_GPIO_Port 0
#define ESP_RESET_Pin 4
#define GPIO_PIN_RESET 0
#define GPIO_PIN_SET 1
void Gw_StatusLock(void);
void Gw_StatusUnlock(void);
uint32_t HAL_GetTick(void);
void HAL_GPIO_WritePin(unsigned port, unsigned pin, unsigned value);
void osDelay(uint32_t ticks);
size_t xStreamBufferReceive(StreamBufferHandle_t stream, void *p, size_t n, uint32_t timeout);
int xStreamBufferReset(StreamBufferHandle_t stream);
int osMessageQueueGet(osMessageQueueId_t queue, void *message, void *priority, uint32_t timeout);
int osMessageQueuePut(osMessageQueueId_t queue, const void *message, unsigned priority,
                      uint32_t timeout);
void Esp_Task(void *arg);
#endif
