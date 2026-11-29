#ifndef ACK_SESSION_H
#define ACK_SESSION_H
#include "telemetry_protocol.h"
#define ACK_TIMEOUT_MS 1500U /* 从 TxDone 后开始等待 ACK，最多 1500 毫秒。 */
#define ACK_TX_TIMEOUT_MS 1000U /* 本地发射阶段超时上限为 1000 毫秒。 */
#define ACK_RETRY_DELAY_MS 100U /* 失败后至少等待 100 毫秒再重试。 */
#define ACK_MAX_ATTEMPTS 3U /* 总发送次数上限为三次，包含首次发送。 */
typedef enum { ACK_IDLE, ACK_TX, ACK_WAIT, ACK_RETRY, ACK_SUCCESS, ACK_ERROR } AckState; /* 依次为空闲、发射、等 ACK、重试等待、成功及最终失败。 */
typedef struct {
    AckState state;
    TelemetryPacket packet; /* 保存本事务不变的数据，重试时不能换成新读数。 */
    uint32_t started_ms; /* 当前状态起始时刻，用于超时和重试间隔计算。 */
    uint8_t attempts; /* 本事务已安排的发送次数，从 1 开始。 */
} AckSession;
void AckSession_Begin(AckSession *session, const TelemetryPacket *packet, uint32_t now);
void AckSession_TxDone(AckSession *session, uint32_t now);
void AckSession_Failure(AckSession *session, uint32_t now);
void AckSession_Poll(AckSession *session, uint32_t now);
int AckSession_Receive(AckSession *session, const uint8_t *frame, size_t size);
#endif
