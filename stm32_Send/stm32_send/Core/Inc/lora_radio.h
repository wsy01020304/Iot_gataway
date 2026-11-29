#ifndef LORA_RADIO_H
#define LORA_RADIO_H
#include <stdint.h>
#include "telemetry_protocol.h"
typedef enum { RADIO_NONE, RADIO_TX_DONE, RADIO_RX_DONE, RADIO_TIMEOUT, RADIO_BAD_PACKET, RADIO_FAULT } RadioEvent; /* 无线事件依次为无事件、发射完成、接收完成、超时、坏包及硬件故障。 */
int Radio_Init(void); /* 配置 SX1262；返回 1 表示初始化成功，0 表示失败。 */
int Radio_Send(const uint8_t frame[TELEMETRY_FRAME_SIZE]); /* 启动固定 16 字节帧发射，真正完成由 Radio_Poll 报告。 */
int Radio_Receive(uint32_t timeout_ms); /* 开启指定毫秒数的接收窗口，超时后需由上层重新开启。 */
int Radio_Standby(void); /* 回到待机并清理定时接收状态。 */
RadioEvent Radio_Poll(uint8_t frame[TELEMETRY_FRAME_SIZE], uint8_t *size); /* 主循环调用，返回事件并通过 size 输出实际收到的长度。 */
void Radio_NotifyIrq(void); /* 供 EXTI 调用，仅记录待处理标志。 */
#endif
