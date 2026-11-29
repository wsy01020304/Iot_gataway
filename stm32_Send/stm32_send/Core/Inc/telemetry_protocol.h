#ifndef TELEMETRY_PROTOCOL_H
#define TELEMETRY_PROTOCOL_H
#include <stddef.h>
#include <stdint.h>
#define TELEMETRY_FRAME_SIZE 16U /* 无线应用帧固定为 16 字节，不包含结构体填充。 */
#define TELEMETRY_DATA 1U /* 温湿度数据帧类型。 */
#define TELEMETRY_ACK 2U /* 接收端确认帧类型。 */
typedef struct {
    uint8_t type;
    uint16_t node; /* 节点编号，用于区分不同发送端。 */
    uint32_t sequence; /* 事务序号，同一次重发保持不变，上电后重新累计。 */
    int16_t temperature_x10; /* 温度乘 10，单位为十分之一摄氏度，支持有符号解码。 */
    uint16_t humidity_x10; /* 湿度乘 10，600 表示 60.0%RH。 */
} TelemetryPacket;
uint16_t Telemetry_Crc16(const uint8_t *data, size_t size);
int Telemetry_Encode(uint8_t *out, const TelemetryPacket *packet);
int Telemetry_Decode(TelemetryPacket *packet, const uint8_t *data, size_t size);
int Telemetry_MatchesAck(const TelemetryPacket *data, const TelemetryPacket *ack);
#endif
