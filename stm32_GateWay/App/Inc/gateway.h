#ifndef GATEWAY_H
#define GATEWAY_H
#include "gw_core.h"
#include "gw_route.h"
#include "cmsis_os2.h"
#include "FreeRTOS.h"
#include "queue.h"
#include "stream_buffer.h"
typedef struct
{
    GwSample latest, mirror;
    GwSample nodes[GW_NODES];
    uint8_t node_used[GW_NODES];
    uint32_t lora_tick, modbus_tick, rx_count, invalid, queue_drops;
    uint32_t suppressed, flash_blocks, flash_errors, ring_full, cloud_count;
    uint32_t mirror_block;
    uint32_t flash_erases, flash_blank_skips, flash_write_failures, flash_corrupt;
    uint16_t mirror_index;
    uint8_t have_sample, have_mirror, lora_seen, modbus_seen, mqtt_connected;
    uint8_t flash_write_inhibited, flash_failure_streak;
    uint16_t esp_state, esp_at_step, esp_uart_diag, esp_rx_bytes;
    uint16_t esp_probe_used;
    uint8_t esp_probe[512]; /* 仅保留首条AT应答，不采集Wi-Fi密码或MQTT报文。 */
    uint16_t esp_mqtt_probe_used, esp_failure_state;
    uint8_t esp_mqtt_probe[64]; /* 仅MQTT握手期间的模块RX，不采集配网阶段。 */
    uint16_t lora_state, lora_init_step, lora_irq, lora_sync;
    uint32_t lora_bus_errors;
    uint16_t reset_reason, reset_irq, reset_count, reset_tag, reset_line, reset_flags;
    uint32_t reset_cfsr, reset_pc;
} GwStatus;

/* Index order is shared by task creation and Modbus runtime diagnostics. */
enum
{
    GW_TASK_LORA,
    GW_TASK_EDGE,
    GW_TASK_FLASH,
    GW_TASK_MQTT,
    GW_TASK_MODBUS,
    GW_TASK_LCD,
    GW_TASK_COUNT
};
typedef struct
{
    uint32_t heap_free, heap_min;
    uint16_t stack_free[GW_TASK_COUNT], priority[GW_TASK_COUNT];
} GwHealth;
typedef struct
{
    uint8_t byte;
    uint32_t cycles;
} ModbusByte;
extern osMessageQueueId_t gw_raw_queue, gw_store_queue, gw_cloud_queue, gw_ack_queue,
    gw_baseline_queue;
extern QueueHandle_t gw_modbus_bytes;
extern StreamBufferHandle_t gw_esp_stream;
void Gateway_Init(void);
void Gw_AssertFailed(void);
void Gw_AssertAt(const char *file, unsigned line);
void Gw_Reset(uint16_t reason);
void Gw_StatusRead(GwStatus *s);
void Gw_HealthRead(GwHealth *health);
void Gw_StatusLock(void);
void Gw_StatusUnlock(void);
extern GwStatus gw_status; /* All task accesses protected by the status mutex. */
void LoRa_Task(void *arg);
void Edge_Task(void *arg);
void Storage_Task(void *arg);
void Esp_Task(void *arg);
void Modbus_Task(void *arg);
void Display_Task(void *arg);
#endif
