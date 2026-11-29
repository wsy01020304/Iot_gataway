#ifndef APP_H
#define APP_H
#include "ack_session.h"
#include "dht11.h"
typedef struct {
    AckState state; /* 便于调试时观察当前 DATA/ACK 事务状态。 */
    uint32_t sequence; /* 当前事务序号。 */
    uint8_t attempts, sensor_valid, radio_ready, oled_ready; /* 发送次数和传感器、无线、屏幕的就绪状态。 */
    DHT11Reading reading;
} AppSnapshot;
void App_Init(void); /* 初始化应用状态和外设，并安排首次采样。 */
void App_Process(void); /* 主循环反复调用，推进采样、发送、ACK、恢复和显示。 */
const AppSnapshot *App_GetSnapshot(void); /* 读取应用运行快照供诊断使用。 */
const char *App_StatusText(void); /* 取得 OLED 使用的 waiting、success 或 error 状态文字。 */
#endif
