#include "gateway.h"
#include "gateway_config.h"
#include "gw_bsp.h"
#include "usart.h"
#include "task.h"
#include <string.h>
/* Wire register addresses are zero-based, big endian. All values are snapshots. */
static void put32(uint16_t *r, uint32_t v)
{
    r[0] = (uint16_t)(v >> 16);
    r[1] = (uint16_t)v;
}
static void reply(const uint8_t *frame, size_t length)
{
    GwStatus s;
    GwHealth health;
    /* 仅本任务使用，静态寄存器表避免大诊断表占用任务栈。 */
    static uint16_t regs[560];
    uint8_t out[256];
    size_t n, i;
    Gw_StatusRead(&s);
    Gw_HealthRead(&health);
    /* 读取状态快照后再组帧，不持状态锁等待串口发送。 */
    regs[0] = 0x0100;
    regs[1] = (uint16_t)((s.lora_seen && HAL_GetTick() - s.lora_tick < GW_LORA_STALE_MS) ? 1 : 0);
    regs[2] = s.mqtt_connected;
    regs[3] = 1;
    regs[4] = s.have_sample ? s.latest.node : 0;
    regs[5] = (uint16_t)(int16_t)(s.latest.temperature * 10);
    regs[6] = (uint16_t)(s.latest.humidity * 10);
    put32(regs + 7, s.latest.sequence);
    put32(regs + 9, s.rx_count);
    put32(regs + 11, s.invalid);
    put32(regs + 13, s.suppressed);
    put32(regs + 15, s.flash_blocks);
    put32(regs + 17, s.cloud_count);
    regs[19] = s.have_mirror;
    regs[20] = s.mirror.node;
    regs[21] = (uint16_t)(int16_t)(s.mirror.temperature * 10);
    regs[22] = (uint16_t)(s.mirror.humidity * 10);
    put32(regs + 23, s.mirror.sequence);
    put32(regs + 25, s.mirror_block);
    regs[27] = s.mirror_index;
    put32(regs + 28, s.queue_drops);
    put32(regs + 30, s.flash_errors);
    regs[32] = s.flash_write_inhibited;
    regs[33] = s.flash_failure_streak;
    put32(regs + 34, s.flash_erases);
    put32(regs + 36, s.flash_blank_skips);
    put32(regs + 38, s.flash_write_failures);
    put32(regs + 40, health.heap_free);
    put32(regs + 42, health.heap_min);
    for (i = 0; i < GW_TASK_COUNT; ++i)
    {
        regs[44 + i] = health.stack_free[i];
        regs[50 + i] = health.priority[i];
    }
    put32(regs + 56, s.ring_full);
    put32(regs + 58, s.flash_corrupt);
    regs[60] = s.esp_state;
    regs[61] = s.esp_at_step;
    regs[62] = s.esp_uart_diag;
    regs[63] = s.esp_rx_bytes;
    regs[64] = s.esp_probe_used;
    for (i = 0; i < sizeof s.esp_probe / 2; ++i)
        regs[65 + i] = (uint16_t)((s.esp_probe[2 * i] << 8) | s.esp_probe[2 * i + 1]);
    regs[321] = s.esp_mqtt_probe_used;
    regs[322] = s.esp_failure_state;
    for (i = 0; i < sizeof s.esp_mqtt_probe / 2; ++i)
        regs[323 + i] = (uint16_t)((s.esp_mqtt_probe[2 * i] << 8) | s.esp_mqtt_probe[2 * i + 1]);
    regs[355] = s.lora_state;
    regs[356] = s.lora_init_step;
    regs[357] = s.lora_irq;
    regs[358] = s.lora_sync;
    put32(regs + 359, s.lora_bus_errors);
    regs[361] = s.reset_reason;
    regs[362] = s.reset_irq;
    regs[363] = s.reset_count;
    regs[364] = s.reset_tag;
    regs[365] = s.reset_line;
    regs[366] = s.reset_flags;
    put32(regs + 367, s.reset_cfsr);
    put32(regs + 369, s.reset_pc);
    regs[390] = 0x0200; /* 扩展接口版本；旧兼容区0号寄存器保持原值。 */
    regs[391] = GW_NODES;
    for (i = 0; i < GW_NODES; ++i)
    {
        uint16_t *r = regs + 400 + i * 10; /* 每槽10个寄存器，槽号不等于节点ID。 */
        const GwSample *v = &s.nodes[i];
        r[0] = s.node_used[i]; r[1] = v->node;
        r[2] = (uint16_t)(int16_t)(v->temperature * 10);
        r[3] = (uint16_t)(v->humidity * 10);
        put32(r + 4, v->sequence); put32(r + 6, v->tick);
        put32(r + 8, HAL_GetTick() - v->tick); /* 数据年龄单位ms；上位机忽略无效槽，tick不是UTC。 */
    }
    n = Mb_Reply(frame, length, GW_MODBUS_ADDRESS, regs, 560, out, sizeof out);
    /* 只有合法本站请求才生成响应；串口助手必须主动发Modbus请求。 */
    if (n)
    {
        Gw_StatusLock();
        gw_status.modbus_seen = 1;
        gw_status.modbus_tick = HAL_GetTick();
        Gw_StatusUnlock();
        (void)Bsp_ModbusTx(out, (uint16_t)n);
    }
}
void Modbus_Task(void *arg)
{
    typedef enum
    {
        MB_IDLE,
        MB_RECEIVING,
        MB_DISCARD
    } MbState;
    MbState state = MB_IDLE;
    uint8_t frame[256];
    size_t length = 0;
    ModbusByte b;
    uint32_t last = 0, gap;
    unsigned batch = 0;
    (void)arg;
    Bsp_ModbusRxStart();
    for (;;)
    {
        if (xQueueReceive(gw_modbus_bytes, &b, pdMS_TO_TICKS(1)) == pdTRUE)
        {
            gap = b.cycles - last;
            /* 72MHz下126000周期为t3.5=1750us，54000周期为t1.5=750us。 */
            if (state != MB_IDLE && gap >= 126000UL)
            {
                if (state == MB_RECEIVING)
                    reply(frame, length);
                length = 0;
                state = MB_IDLE;
            }
            else if (state == MB_RECEIVING && gap > 54000UL)
                state = MB_DISCARD;
            /* 帧内间隔超限则丢弃整帧，直到下一次完整帧间静默。 */
            switch (state)
            {
            case MB_IDLE:
                length = 0;
                state = MB_RECEIVING; /* fall through */
            case MB_RECEIVING:
                if (length < sizeof frame)
                    frame[length++] = b.byte;
                else
                    state = MB_DISCARD;
                break;
            case MB_DISCARD:
                break;
            default:
                state = MB_IDLE;
                break;
            }
            last = b.cycles;
        }
        else if (state != MB_IDLE && (uint32_t)(Bsp_Cycles() - last) >= 126000UL)
        {
            if (state == MB_RECEIVING)
                reply(frame, length);
            length = 0;
            state = MB_IDLE;
        }
        if (huart2.RxState == HAL_UART_STATE_READY)
            Bsp_ModbusRxStart();
        /* 32 bytes/ms exceeds 115200/8N1 wire throughput, while bounding
         * high-priority ready time under a sustained receive backlog. */
        if (++batch >= 32)
        {
            batch = 0;
            osDelay(1);
        }
    }
}
