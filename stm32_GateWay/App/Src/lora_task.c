#include "gateway.h"
#include "gw_bsp.h"
#include "task.h"
#include <string.h>
typedef enum
{
    LORA_RESET_LOW,
    LORA_RESET_HIGH,
    LORA_INIT,
    LORA_VERIFY,
    LORA_RX_START,
    LORA_RX,
    LORA_READ,
    LORA_ACK_DELAY,
    LORA_TX,
    LORA_WAIT_TX,
    LORA_ERROR
} LoRaState;
typedef struct
{
    uint8_t size;
    uint8_t bytes[10];
} RadioCommand;
/* SX1262: 915 MHz SF7 BW125 CR4/5, explicit header, CRC, standard IQ. */
static const RadioCommand init_commands[] = {{2, {0x80, 0}},
                                             {2, {0x96, 0}},
                                             {2, {0x8a, 1}},
                                             {2, {0x89, 0x7f}},
                                             {3, {0x98, 0xe1, 0xe9}},
                                             {5, {0x86, 0x39, 0x30, 0, 0}},
                                             {4, {0x0d, 0x08, 0xe7, 0x38}},
                                             {5, {0x95, 4, 7, 0, 1}},
                                             {3, {0x8e, 14, 4}},
                                             {3, {0x8f, 0, 128}},
                                             {5, {0x8b, 7, 4, 1, 0}},
                                             {7, {0x8c, 0, 8, 0, 16, 1, 0}},
                                             {5, {0x0d, 0x07, 0x40, 0x14, 0x24}},
                                             {2, {0x9d, 1}},
                                             {2, {0x93, 0x20}},
                                             {9, {0x08, 0x02, 0x63, 0x02, 0x63, 0, 0, 0, 0}},
                                             {4, {0x0d, 0x08, 0xac, 0x96}},
                                             {3, {0x07, 0, 0}},
                                             {3, {0x02, 0xff, 0xff}}};
static osThreadId_t lora_thread;
static int command(const uint8_t *p, uint16_t n, uint8_t *answer)
{
    uint8_t rx[32];
    int ok = Bsp_LoraTransfer(p, answer ? answer : rx, n);
    if (!ok)
    {
        Gw_StatusLock();
        gw_status.lora_bus_errors++;
        Gw_StatusUnlock();
    }
    return ok;
}
static int standby(void)
{
    const uint8_t p[] = {0x80, 0};
    HAL_GPIO_WritePin(LORA_RXEN_GPIO_Port, LORA_RXEN_Pin, GPIO_PIN_RESET);
    return command(p, sizeof p, 0);
}
void HAL_GPIO_EXTI_Callback(uint16_t pin)
{
    /* 中断只通知任务，不在ISR访问SPI或获取阻塞互斥锁。 */
    if (pin == LORA_DIO1_Pin && lora_thread)
        (void)osThreadFlagsSet(lora_thread, 1);
}
void LoRa_Task(void *arg)
{
    LoRaState state = LORA_RESET_LOW;
    uint32_t due = 0, last_poll = 0;
    unsigned init_index = 0;
    uint8_t frame[16], tx[32], rx[32] = {0};
    GwRecent recent = {0};
    GwSample sample;
    int ok;
    uint16_t irq = 0;
    uint8_t duplicate;
    (void)arg;
    taskENTER_CRITICAL();
    lora_thread = osThreadGetId();
    taskEXIT_CRITICAL();
    /* 任务句柄交给ISR前用临界区发布，后续保持不变。 */
    for (;;)
    {
        switch (state)
        {
        case LORA_RESET_LOW:
            HAL_GPIO_WritePin(LORA_RXEN_GPIO_Port, LORA_RXEN_Pin, GPIO_PIN_RESET);
            HAL_GPIO_WritePin(LORA_RESET_GPIO_Port, LORA_RESET_Pin, GPIO_PIN_RESET);
            due = HAL_GetTick() + 10;
            state = LORA_RESET_HIGH;
            break;
        case LORA_RESET_HIGH:
            if ((int32_t)(HAL_GetTick() - due) >= 0)
            {
                HAL_GPIO_WritePin(LORA_RESET_GPIO_Port, LORA_RESET_Pin, GPIO_PIN_SET);
                due = HAL_GetTick() + 20;
                init_index = 0;
                state = LORA_INIT;
            }
            break;
        case LORA_INIT:
            /* 每轮推进一条初始化命令，硬件等待有超时。 */
            if ((int32_t)(HAL_GetTick() - due) < 0)
                break;
            if (init_index < sizeof init_commands / sizeof init_commands[0])
            {
                const RadioCommand *c = &init_commands[init_index++];
                if (!command(c->bytes, c->size, 0))
                    state = LORA_ERROR;
            }
            else
                state = LORA_VERIFY;
            break;
        case LORA_VERIFY:
        {
            const uint8_t q[] = {0x1d, 7, 0x40, 0, 0, 0};
            ok = command(q, sizeof q, rx) && rx[4] == 0x14 && rx[5] == 0x24;
            Gw_StatusLock();
            gw_status.lora_sync = (uint16_t)((rx[4] << 8) | rx[5]);
            Gw_StatusUnlock();
        }
            /* Tx clamp workaround preserves unrelated register bits. */
            if (ok)
            {
                const uint8_t q[] = {0x1d, 8, 0xd8, 0, 0};
                ok = command(q, sizeof q, rx);
                tx[0] = 0x0d;
                tx[1] = 8;
                tx[2] = 0xd8;
                tx[3] = (uint8_t)(rx[4] | 0x1e);
                ok = ok && command(tx, 4, 0);
            }
            state = ok ? LORA_RX_START : LORA_ERROR;
            break;
        case LORA_RX_START:
        {
            const uint8_t clear[] = {2, 0xff, 0xff}, q[] = {0x82, 0xff, 0xff, 0xff};
            ok = standby() && command(clear, 3, 0);
            HAL_GPIO_WritePin(LORA_RXEN_GPIO_Port, LORA_RXEN_Pin, GPIO_PIN_SET);
            ok = ok && command(q, 4, 0);
            state = ok ? LORA_RX : LORA_ERROR;
            last_poll = HAL_GetTick();
        }
        break;
        case LORA_RX:
        case LORA_WAIT_TX:
            if (state == LORA_WAIT_TX && (int32_t)(HAL_GetTick() - due) >= 0)
            {
                state = LORA_ERROR;
                break;
            }
            (void)osThreadFlagsWait(1, osFlagsWaitAny, 5);
            if (HAL_GPIO_ReadPin(LORA_DIO1_GPIO_Port, LORA_DIO1_Pin) == GPIO_PIN_RESET &&
                HAL_GetTick() - last_poll < 50)
                break;
            last_poll = HAL_GetTick();
            {
                const uint8_t q[] = {0x12, 0, 0, 0};
                ok = command(q, sizeof q, rx);
            }
            if (!ok)
            {
                state = LORA_ERROR;
                break;
            }
            irq = (uint16_t)((rx[2] << 8) | rx[3]);
            if (irq)
            {
                tx[0] = 2;
                tx[1] = (uint8_t)(irq >> 8);
                tx[2] = (uint8_t)irq;
                if (!command(tx, 3, 0))
                {
                    state = LORA_ERROR;
                    break;
                }
            }
            if (irq & 0x0260)
            {
                state = LORA_RX_START;
                break;
            }
            if (state == LORA_WAIT_TX)
            {
                if (irq & 1)
                    state = LORA_RX_START;
            }
            else if (irq & 2)
                state = LORA_READ;
            break;
        case LORA_READ:
            if (!standby())
            {
                state = LORA_ERROR;
                break;
            }
            {
                const uint8_t q[] = {0x13, 0, 0, 0};
                ok = command(q, 4, rx);
            }
            if (!ok)
            {
                state = LORA_ERROR;
                break;
            }
            if (rx[2] != 16)
            {
                state = LORA_RX_START;
                break;
            }
            memset(tx, 0, 19);
            tx[0] = 0x1e;
            tx[1] = rx[3];
            if (!command(tx, 19, rx))
            {
                state = LORA_ERROR;
                break;
            }
            memcpy(frame, rx + 3, 16);
            if (!Gw_Decode(frame, &sample) || !Gw_Valid(&sample))
            {
                Gw_StatusLock();
                gw_status.invalid++;
                Gw_StatusUnlock();
                state = LORA_RX_START;
                break;
            }
            sample.tick = HAL_GetTick(); /* 记录网关接收时间，供实时快照显示数据年龄。 */
            Gw_StatusLock();
            gw_status.lora_seen = 1;
            gw_status.lora_tick = sample.tick;
            gw_status.rx_count++;
            Gw_StatusUnlock();
            /* Exact short-lived packet deduplication; retries still receive ACK. */
            duplicate = (uint8_t)Gw_DedupCheck(&recent, frame, sample.tick);
            if (!duplicate && osMessageQueuePut(gw_raw_queue, &sample, 0, 0) != osOK)
            {
                Gw_StatusLock();
                gw_status.queue_drops++;
                Gw_StatusUnlock();
                state = LORA_RX_START;
                break;
            }
            /* 成功入队或确认是重试包才回ACK；ACK不表示已经落盘。 */
            Gw_DedupRemember(&recent, frame, sample.tick);
            Gw_Ack(frame); /* 保留节点/序号/温湿度，仅修改ACK类型并重算应用CRC。 */
            due = HAL_GetTick() + 25;
            /* 给发送端留出切换到接收的时间，延时由状态机推进。 */
            state = LORA_ACK_DELAY;
            break;
        case LORA_ACK_DELAY:
            if ((int32_t)(HAL_GetTick() - due) >= 0)
                state = LORA_TX;
            break;
        case LORA_TX:
            tx[0] = 0x0e;
            tx[1] = 0;
            memcpy(tx + 2, frame, 16);
            ok = command(tx, 18, 0);
            {
                const uint8_t q[] = {0x83, 0, 0xfa, 0};
                ok = ok && command(q, 4, 0);
            } /* 1000 ms in 15.625 us units */
            due = HAL_GetTick() + 1100;
            state = ok ? LORA_WAIT_TX : LORA_ERROR;
            break;
        case LORA_ERROR:
            HAL_GPIO_WritePin(LORA_RXEN_GPIO_Port, LORA_RXEN_Pin, GPIO_PIN_RESET);
            osDelay(500);
            state = LORA_RESET_LOW;
            break;
        default:
            state = LORA_ERROR;
            break;
        }
        /* 只读诊断区分SPI初始化失败与已进入接收但收不到空中报文。 */
        Gw_StatusLock();
        gw_status.lora_state = (uint16_t)state;
        gw_status.lora_init_step = (uint16_t)init_index;
        gw_status.lora_irq = irq;
        Gw_StatusUnlock();
        osDelay(1);
    }
}
