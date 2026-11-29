#include "ack_session.h"
void AckSession_Begin(AckSession *s,const TelemetryPacket *p,uint32_t now)
{
    s->packet=*p;s->state=ACK_TX;s->attempts=1;s->started_ms=now; /* 冻结本笔数据并进入首次发射，尝试次数从 1 开始。 */
}
void AckSession_TxDone(AckSession *s,uint32_t now)
{
    if(s->state==ACK_TX){s->state=ACK_WAIT;s->started_ms=now;} /* 本地发射完成后开始 ACK 计时，此时还不是成功。 */
}
void AckSession_Failure(AckSession *s,uint32_t now)
{
    if(s->state==ACK_TX||s->state==ACK_WAIT){s->state=(s->attempts<ACK_MAX_ATTEMPTS)?ACK_RETRY:ACK_ERROR;s->started_ms=now;} /* 未达到三次则进入重试等待，否则结束并报错。 */
}
void AckSession_Poll(AckSession *s,uint32_t now)
{
    uint32_t elapsed=now-s->started_ms; /* 无符号差值用于处理毫秒计数器回绕。 */
    if((s->state==ACK_TX&&elapsed>=ACK_TX_TIMEOUT_MS)||(s->state==ACK_WAIT&&elapsed>=ACK_TIMEOUT_MS))AckSession_Failure(s,now); /* 分别检查发射 1000 毫秒超时和 ACK 1500 毫秒超时。 */
    else if(s->state==ACK_RETRY&&elapsed>=ACK_RETRY_DELAY_MS){++s->attempts;s->state=ACK_TX;s->started_ms=now;} /* 重试间隔达到 100 毫秒后递增次数，重新进入发射状态。 */
}
int AckSession_Receive(AckSession *s,const uint8_t *frame,size_t size)
{
    TelemetryPacket ack;
    if(s->state!=ACK_WAIT||!Telemetry_Decode(&ack,frame,size)||!Telemetry_MatchesAck(&s->packet,&ack))return 0; /* 只在等待阶段接受通过协议校验且字段全部匹配的 ACK。 */
    s->state=ACK_SUCCESS;return 1; /* 接收端确认收到后才置成功状态，供 OLED 显示 success。 */
}
