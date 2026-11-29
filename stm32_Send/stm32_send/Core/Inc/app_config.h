#ifndef APP_CONFIG_H
#define APP_CONFIG_H
#define APP_NODE_ID 1U /* 本发送端节点号，ACK 必须原样回显。 */
#define APP_SAMPLE_PERIOD_MS 2000U /* 正常采样间隔为两秒，实际发包还受 ACK 事务影响。 */
#define APP_SENSOR_STARTUP_MS 1000U /* 应用初始化后等待一秒再首次采样。 */
#define APP_RADIO_RECOVERY_MS 3000U /* 无线模块异常时的重初始化间隔。 */
#define APP_RESULT_HOLD_MS 500U /* 每笔事务结果至少显示半秒再启动下一笔。 */
#define LORA_FREQUENCY_HZ 915000000UL /* 工作频率 915 MHz，两端必须一致。 */
#define LORA_POWER_DBM 14 /* 发射功率 14 dBm。 */
/* Both peers must match: SF7, BW125kHz, CR4/5, explicit header, CRC on,
   8-symbol preamble, standard IQ, private sync word 0x1424. */
#define LORA_SF_VALUE 7U /* 扩频因子 SF7，两端必须一致。 */
#define LORA_BW_VALUE 4U /* 本 Semtech 驱动的带宽枚举 4 对应 125 kHz。 */
#define LORA_CR_VALUE 1U /* 本 Semtech 驱动的编码率枚举 1 对应 4/5。 */
#define LORA_SYNC_WORD 0x1424U /* 私有 LoRa 同步字，接收端必须匹配。 */
#endif
