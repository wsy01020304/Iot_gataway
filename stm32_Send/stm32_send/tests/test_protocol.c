#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "ack_session.h"
static unsigned checks;
#define CHECK(x) do { ++checks; if (!(x)) { fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#x);exit(1); } } while(0)
int main(void) {
    TelemetryPacket p={TELEMETRY_DATA,0x1234,0x12345678,-123,678}, q, a;
    uint8_t f[16], bad[16];
    const uint8_t first14[]={0x54,0x48,1,1,0x34,0x12,0x78,0x56,0x34,0x12,0x85,0xFF,0xA6,2};
    AckSession s;
    unsigned j;
    CHECK(Telemetry_Crc16((const uint8_t*)"123456789",9)==0x29B1);
    CHECK(Telemetry_Encode(f,&p)); CHECK(memcmp(f,first14,14)==0);
    CHECK(Telemetry_Decode(&q,f,16)); CHECK(q.temperature_x10==-123 && q.humidity_x10==678);
    CHECK(q.node==p.node && q.sequence==p.sequence);
    CHECK(!Telemetry_Decode(&q,f,15)); CHECK(!Telemetry_Decode(&q,f,17));
    for(j=0;j<16;++j) { memcpy(bad,f,16);bad[j]^=1;CHECK(!Telemetry_Decode(&q,bad,16)); }
    for(j=0;j<4;++j) {
        uint16_t crc;
        memcpy(bad,f,16);bad[j]=(j==3)?3U:(uint8_t)(bad[j]^1U);
        crc=Telemetry_Crc16(bad,14);bad[14]=(uint8_t)crc;bad[15]=(uint8_t)(crc>>8);
        CHECK(!Telemetry_Decode(&q,bad,16)); /* Invalid header/type even with valid CRC. */
    }
    a=p;a.type=TELEMETRY_ACK;CHECK(Telemetry_MatchesAck(&p,&a));
    q=a;q.node++;CHECK(!Telemetry_MatchesAck(&p,&q));q=a;q.sequence++;CHECK(!Telemetry_MatchesAck(&p,&q));
    q=a;q.temperature_x10++;CHECK(!Telemetry_MatchesAck(&p,&q));q=a;q.humidity_x10++;CHECK(!Telemetry_MatchesAck(&p,&q));
    q=a;q.type=TELEMETRY_DATA;CHECK(!Telemetry_MatchesAck(&p,&q));
    q=a;q.type=3;CHECK(!Telemetry_Encode(f,&q));
    CHECK(Telemetry_Encode(f,&a));
    AckSession_Begin(&s,&p,100);CHECK(s.state==ACK_TX && s.attempts==1);
    p.sequence++;CHECK(s.packet.sequence!=p.sequence); /* Owned snapshot, not pointer. */
    CHECK(!AckSession_Receive(&s,f,16)); /* An ACK before TxDone is not accepted. */
    AckSession_TxDone(&s,150);CHECK(s.state==ACK_WAIT);CHECK(s.state!=ACK_SUCCESS);
    memcpy(bad,f,16);bad[6]^=1;CHECK(!AckSession_Receive(&s,bad,16));CHECK(s.state==ACK_WAIT);
    CHECK(AckSession_Receive(&s,f,16));CHECK(s.state==ACK_SUCCESS);
    AckSession_Failure(&s,999);CHECK(s.state==ACK_SUCCESS);
    AckSession_Begin(&s,&p,0xFFFFFF00U);AckSession_TxDone(&s,0xFFFFFF10U);
    AckSession_Poll(&s,0xFFFFFF10U+1499U);CHECK(s.state==ACK_WAIT);
    AckSession_Poll(&s,0xFFFFFF10U+1500U);CHECK(s.state==ACK_RETRY && s.attempts==1);
    AckSession_Poll(&s,0xFFFFFF10U+1599U);CHECK(s.state==ACK_RETRY);
    AckSession_Poll(&s,0xFFFFFF10U+1600U);CHECK(s.state==ACK_TX && s.attempts==2);
    AckSession_Failure(&s,2000);AckSession_Poll(&s,2100);CHECK(s.state==ACK_TX && s.attempts==3);
    AckSession_Failure(&s,2200);CHECK(s.state==ACK_ERROR && s.attempts==3);
    AckSession_Poll(&s,999999);CHECK(s.state==ACK_ERROR && s.attempts==3);
    AckSession_Begin(&s,&p,10);AckSession_Poll(&s,1009);CHECK(s.state==ACK_TX);
    AckSession_Poll(&s,1010);CHECK(s.state==ACK_RETRY);
    CHECK(!AckSession_Receive(&s,f,16)); /* Prior sample ACK ignored during retry. */
    puts("protocol/session tests passed");printf("%u checks\n",checks);return 0;
}
