#include "gw_core.h"
#include "flash_ring.h"
#include "esp_rx.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
static uint8_t nor[4 * 4096];
static unsigned erases[4];
static int budget = -1;
static int lose_commit;
static int fail_commit_read;
static int read_budget = -1;
static int rd(void *c, uint32_t a, uint8_t *p, size_t n)
{
    (void)c;
    if (fail_commit_read && a % 4096 == 24 && n == 4)
    {
        fail_commit_read = 0;
        return 0;
    }
    if (read_budget == 0)
        return 0;
    if (read_budget > 0)
        --read_budget;
    if (a + n > sizeof nor)
        return 0;
    memcpy(p, nor + a, n);
    return 1;
}
static int wr(void *c, uint32_t a, const uint8_t *p, size_t n)
{
    size_t i;
    (void)c;
    assert(n <= 256);
    assert(a / 256 == (a + n - 1) / 256);
    if (budget == 0)
        return 0;
    if (budget > 0)
        --budget;
    /* Real NOR status exposes WIP/WEL, not a guarantee every bit programmed. */
    if (lose_commit && a % 4096 == 24 && n == 4)
        return 1;
    for (i = 0; i < n; i++)
    {
        assert((nor[a + i] & p[i]) == p[i]);
        nor[a + i] &= p[i];
    }
    return 1;
}
static int er(void *c, uint32_t a)
{
    (void)c;
    if (budget == 0)
        return 0;
    if (budget > 0)
        --budget;
    assert(a % 4096 == 0);
    ++erases[a / 4096];
    memset(nor + a, 255, 4096);
    return 1;
}
static FlashIo io = {0, rd, wr, er};
static FlashRing r, reboot;
static GwSample sample = {1, 1, 25, 60, 100};
static void test_protocol(void)
{
    uint8_t f[16] = {0x54, 0x48, 1, 1, 1, 0, 1, 0, 0, 0, 0xfa, 0, 0x58, 2, 0x15, 0x4b};
    GwSample s;
    assert(Gw_Crc16((const uint8_t *)"123456789", 9) == 0x29b1);
    assert(Mb_Crc16((const uint8_t *)"123456789", 9) == 0x4b37);
    assert(Gw_Decode(f, &s) && s.temperature == 25 && s.humidity == 60 && s.node == 1 &&
           s.sequence == 1);
    Gw_Ack(f);
    assert(f[3] == 2 && f[14] == 0xef && f[15] == 0x33);
    f[3] = 1;
    assert(!Gw_Decode(f, &s));
}
static void test_lora_dedup(void)
{
    GwRecent recent = {0};
    uint8_t a[16] = {0x54, 0x48, 1, 1, 1}, b[16] = {0x54, 0x48, 1, 1, 17};
    unsigned i;
    /* 节点1和17必须有独立历史，不能因取模相同而重复接纳重试。 */
    assert(!Gw_DedupCheck(&recent, a, 100));
    Gw_DedupRemember(&recent, a, 100);
    assert(!Gw_DedupCheck(&recent, b, 101));
    Gw_DedupRemember(&recent, b, 101);
    assert(Gw_DedupCheck(&recent, a, 102));
    assert(Gw_DedupCheck(&recent, b, 102));
    assert(!Gw_DedupCheck(&recent, a, 5100));
    /* 只检查但未成功入队时，不得写入去重历史。 */
    a[6] = 2;
    assert(!Gw_DedupCheck(&recent, a, 103));
    assert(!Gw_DedupCheck(&recent, a, 104));
    memset(&recent, 0, sizeof recent);
    Gw_DedupRemember(&recent, a, 0xfffffff0UL);
    assert(Gw_DedupCheck(&recent, a, 10));
    assert(!Gw_DedupCheck(&recent, a, 6000));
    memset(&recent, 0, sizeof recent);
    for (i = 0; i < GW_NODES; ++i)
    {
        a[4] = (uint8_t)(1 + 16 * i);
        Gw_DedupRemember(&recent, a, 100 + i);
    }
    for (i = 0; i < GW_NODES; ++i)
    {
        a[4] = (uint8_t)(1 + 16 * i);
        assert(Gw_DedupCheck(&recent, a, 200));
    }
}
static void test_edge(void)
{
    EdgeCore e = {0};
    GwSample s = sample;
    assert(Edge_ShouldReport(&e, &s));
    Edge_Reported(&e, &s);
    s.temperature = 25.4f;
    s.humidity = 60.9f;
    assert(!Edge_ShouldReport(&e, &s));
    s.temperature = 25.5f;
    assert(Edge_ShouldReport(&e, &s));
    s.temperature = 25;
    s.humidity = 61;
    assert(Edge_ShouldReport(&e, &s));
    s.node = 2;
    assert(Edge_ShouldReport(&e, &s));
    s.temperature = NAN;
    assert(!Edge_ShouldReport(&e, &s));
    s.temperature = INFINITY;
    assert(!Gw_Valid(&s));
    s.temperature = -40;
    s.humidity = 0;
    assert(Gw_Valid(&s));
    s.temperature = 80;
    s.humidity = 100;
    assert(Gw_Valid(&s));
    s.humidity = 100.1f;
    assert(!Gw_Valid(&s));
    memset(&e, 0, sizeof e);
    s = sample;
    s.temperature = -32.1f;
    Edge_Reported(&e, &s);
    s.temperature = -31.6f;
    assert(Edge_ShouldReport(&e, &s));
    s.temperature = 0.4f;
    Edge_Reported(&e, &s);
    s.temperature = 0.9f;
    assert(Edge_ShouldReport(&e, &s));
}
static void fill(unsigned start)
{
    unsigned i;
    for (i = 0; i < 127; i++)
    {
        GwSample s = sample;
        s.sequence = start + i;
        assert(Fr_Append(&r, &s) == 1);
    }
    assert(Fr_Commit(&r) == 1);
}
static void drain(unsigned start)
{
    unsigned i;
    GwSample s;
    uint32_t seq;
    uint16_t index;
    for (i = 0; i < 127; i++)
    {
        assert(Fr_Peek(&r, &s, &seq, &index) == 1);
        assert(s.sequence == start + i);
        assert(Fr_Ack(&r) == 1);
    }
}
static void test_ring(void)
{
    GwSample s;
    uint32_t seq;
    uint16_t index;
    unsigned i;
    memset(nor, 255, sizeof nor);
    assert(Fr_Init(&r, io, 0, 4));
    assert(Fr_Append(&r, &sample) == 1);
    assert(Fr_Commit(&r) == 0);
    assert(Fr_Init(&r, io, 0, 4));
    assert(!Fr_Peek(&r, &s, &seq, &index));
    fill(1);
    fill(128);
    assert(Fr_Init(&r, io, 0, 4));
    drain(1);
    drain(128);
    for (i = 0; i < 12; i++)
    {
        fill(1000 + i * 127);
        drain(1000 + i * 127);
    }
    for (i = 0; i < 4; i++)
        assert(erases[i] >= 2); /* Virgin sectors do not need the first erase. */
    fill(1);
    fill(128);
    fill(255);
    fill(382);
    assert(Fr_Append(&r, &sample) == 0);
    assert(Fr_Init(&r, io, 0, 4));
    drain(1);
    drain(128);
    drain(255);
    drain(382);
    /* Every interruption boundary during block writing: only complete records survive. */
    for (i = 0; i < 20; i++)
    {
        memset(nor, 255, sizeof nor);
        budget = -1;
        assert(Fr_Init(&r, io, 0, 4));
        fill(1);
        {
            unsigned j;
            for (j = 0; j < 127; j++)
                assert(Fr_Append(&r, &sample) == 1);
        }
        budget = (int)i;
        (void)Fr_Commit(&r);
        budget = -1;
        assert(Fr_Init(&reboot, io, 0, 4));
        assert(Fr_Peek(&reboot, &s, &seq, &index) == 1 && s.sequence == 1);
    }
    /* Reboot before last block ACK may replay, never skip remaining records. */
    memset(nor, 255, sizeof nor);
    assert(Fr_Init(&r, io, 0, 4));
    fill(1);
    assert(Fr_Ack(&r) == 1);
    assert(Fr_Init(&r, io, 0, 4));
    assert(Fr_Peek(&r, &s, &seq, &index) && s.sequence == 1);
    nor[100] ^= 1;
    assert(Fr_Init(&r, io, 0, 4));
    assert(!Fr_Peek(&r, &s, &seq, &index));
    /* A corrupt committed block is quarantined so later writes can rotate past it. */
    fill(500);
    drain(500);
    fill(700);
    drain(700);
    fill(900);
    drain(900);
    fill(1100);
    drain(1100);
    /* A torn consumed marker must replay the block, not erase unread records. */
    memset(nor, 255, sizeof nor);
    assert(Fr_Init(&r, io, 0, 4));
    fill(1);
    nor[20] = 0;
    assert(Fr_Init(&r, io, 0, 4));
    assert(Fr_Peek(&r, &s, &seq, &index) == 1 && s.sequence == 1);
    /* A partial commit marker is never exposed. */
    nor[24] = 0;
    assert(Fr_Init(&r, io, 0, 4));
    assert(!Fr_Peek(&r, &s, &seq, &index));
}
static void test_commit_must_be_verified(void)
{
    unsigned i;
    uint32_t before;
    GwSample s;
    uint32_t sequence;
    uint16_t index;
    memset(nor, 255, sizeof nor);
    assert(Fr_Init(&r, io, 0, 4));
    fill(1);
    before = r.write_sector;
    for (i = 0; i < FR_RECORDS; i++)
        assert(Fr_Append(&r, &sample) == 1);
    lose_commit = 1;
    assert(Fr_Commit(&r) == -1);
    lose_commit = 0;
    assert(r.write_sector == before && r.unread_blocks == 1 && r.staged == FR_RECORDS);
    assert(Fr_Init(&reboot, io, 0, 4));
    assert(reboot.unread_blocks == 1);
    assert(Fr_Peek(&reboot, &s, &sequence, &index) == 1 && s.sequence == 1);
}
static void test_runtime_recovery_preserves_staging(void)
{
    unsigned i;
    GwSample s = sample;
    memset(nor, 255, sizeof nor);
    assert(Fr_Init(&r, io, 0, 4));
    fill(1);
    s.sequence = 500;
    assert(Fr_Append(&r, &s) == 1);
    s.sequence = 501;
    assert(Fr_Append(&r, &s) == 1);
    /* A failed scan must not publish a half-recovered pointer set. */
    read_budget = 1;
    assert(!Fr_Recover(&r));
    read_budget = -1;
    assert(r.write_sector == 1 && r.next_sequence == 2 && r.unread_blocks == 1 && r.staged == 2);
    assert(Fr_Recover(&r));
    assert(r.staged == 2 && r.unread_blocks == 1);
    drain(1);
    for (i = 2; i < FR_RECORDS; i++)
    {
        s.sequence = 500 + i;
        assert(Fr_Append(&r, &s) == 1);
    }
    assert(Fr_Commit(&r) == 1);
    drain(500);

    /* Incomplete page programming must retain the full RAM batch for retry. */
    memset(nor, 255, sizeof nor);
    assert(Fr_Init(&r, io, 0, 4));
    for (i = 0; i < FR_RECORDS; i++)
    {
        s.sequence = i + 1;
        assert(Fr_Append(&r, &s) == 1);
    }
    budget = 4;
    assert(Fr_Commit(&r) == -1);
    budget = -1;
    assert(Fr_Recover(&r) && r.staged == FR_RECORDS);
    assert(Fr_Commit(&r) == 1);
    drain(1);

    /* Commit reached NOR, but its verification read failed: do not duplicate it. */
    memset(nor, 255, sizeof nor);
    assert(Fr_Init(&r, io, 0, 4));
    for (i = 0; i < FR_RECORDS; i++)
    {
        s.sequence = i + 1;
        assert(Fr_Append(&r, &s) == 1);
    }
    fail_commit_read = 1;
    assert(Fr_Commit(&r) == -1 && r.staged == FR_RECORDS);
    assert(Fr_Recover(&r) && r.staged == 0 && r.unread_blocks == 1);
    assert(r.next_sequence == 2);
    fill(128);
    drain(1);
    drain(128);
}
static void test_modbus(void)
{
    uint8_t req[] = {1, 3, 0, 0, 0, 2, 0xc4, 0x0b}, out[32];
    uint16_t regs[] = {0x1234, 0xabcd};
    size_t n = Mb_Reply(req, 8, 1, regs, 2, out, sizeof out);
    assert(n == 9);
    assert(out[0] == 1 && out[1] == 3 && out[2] == 4 && out[3] == 0x12 && out[6] == 0xcd);
    req[7] ^= 1;
    assert(!Mb_Reply(req, 8, 1, regs, 2, out, sizeof out));
}
static void test_modbus_diagnostic_frame(void)
{
    uint16_t regs[64];
    uint8_t req[8] = {1, 3, 0, 0, 0, 64, 0, 0}, out[136];
    uint16_t crc;
    size_t n, i;
    for (i = 0; i < 64; ++i)
        regs[i] = (uint16_t)(0x1000 + i);
    crc = Mb_Crc16(req, 6);
    req[6] = (uint8_t)crc;
    req[7] = (uint8_t)(crc >> 8);
    n = Mb_Reply(req, sizeof req, 1, regs, 64, out, sizeof out);
    assert(n == 133 && out[2] == 128);
    assert(out[3] == 0x10 && out[4] == 0 && out[129] == 0x10 && out[130] == 63);
    assert(Mb_Reply(req, sizeof req, 1, regs, 64, out, 132) == 0);
}
static void test_mqtt(void)
{
    uint8_t out[256], frame[] = {0x40, 2, 0x12, 0x34};
    MqttParser p = {0};
    size_t i, n;
    n = Mqtt_Connect(out, sizeof out, "abc");
    assert(n == 17 && out[0] == 0x10 && out[1] == 15 && out[9] == 2);
    n = Mqtt_Publish(out, sizeof out, "t", "v", 0x1234);
    assert(n == 8 && out[0] == 0x32 && out[1] == 6 && out[5] == 0x12 && out[6] == 0x34);
    for (i = 0; i < 3; i++)
        assert(Mqtt_Feed(&p, frame[i], out, sizeof out) == 0);
    assert(Mqtt_Feed(&p, frame[3], out, sizeof out) == 4 && out[3] == 0x34);
}
static void test_at_binary(void)
{
    EspRx r = {0};
    const uint8_t response[] = {13,   10, '+', 'I', 'P', 'D', ',', '4', ':', 0x40, 2,  0x12,
                                0x34, 13, 10,  'S', 'E', 'N', 'D', ' ', 'O', 'K',  13, 10};
    size_t i;
    for (i = 0; i < sizeof response; i++)
        EspRx_Feed(&r, response[i]);
    assert(r.puback == 0x1234 && r.send_ok && !r.error);
    memset(&r, 0, sizeof r);
    {
        const char *s = "\r\nOK\r\n>";
        for (i = 0; s[i]; i++)
            EspRx_Feed(&r, (uint8_t)s[i]);
    }
    assert(r.ok && r.prompt && !r.error);
    memset(&r, 0, sizeof r);
    {
        const char *s = "+IPD,4:";
        for (i = 0; s[i]; i++)
            EspRx_Feed(&r, (uint8_t)s[i]);
    }
    EspRx_Feed(&r, 0x20);
    EspRx_Feed(&r, 2);
    EspRx_Feed(&r, 0);
    EspRx_Feed(&r, 0);
    assert(r.connack);
    memset(&r, 0, sizeof r);
    {
        const char *s = "+IPD,999999:";
        for (i = 0; s[i]; i++)
            EspRx_Feed(&r, (uint8_t)s[i]);
    }
    assert(r.error);
}
static void test_connack_session_flag(void)
{
    unsigned flags, code;
    size_t i;
    for (flags = 0; flags < 4; ++flags)
        for (code = 0; code <= 5; ++code)
        {
            EspRx r = {0};
            uint8_t frame[] = {'+', 'I', 'P', 'D', ',', '4', ':', 0x20, 2, 0, 0};
            frame[9] = (uint8_t)flags;
            frame[10] = (uint8_t)code;
            for (i = 0; i < sizeof frame; ++i)
                EspRx_Feed(&r, frame[i]);
            assert(r.connack == (flags <= 1 && code == 0));
            assert(r.error == !(flags <= 1 && code == 0));
        }
}
static void feed_ipd(EspRx *r, const uint8_t *p, size_t n)
{
    char header[32];
    size_t i;
    snprintf(header, sizeof header, "+IPD,%u:", (unsigned)n);
    for (i = 0; header[i]; ++i)
        EspRx_Feed(r, (uint8_t)header[i]);
    for (i = 0; i < n; ++i)
        EspRx_Feed(r, p[i]);
}
static void test_cloud_echo_confirmation(void)
{
    uint8_t packet[128];
    size_t n;
    EspRx r = {0};
    const uint8_t sub_ok[] = {0x90, 3, 0x12, 0x34, 0};
    const uint8_t sub_fail[] = {0x90, 3, 0x12, 0x34, 0x80};
    n = Mqtt_Subscribe(packet, sizeof packet, "t", 0x1234);
    assert(n == 8 && packet[0] == 0x82 && packet[1] == 6 && packet[2] == 0x12 &&
           packet[3] == 0x34 && packet[6] == 't' && packet[7] == 0);
    assert(!Mqtt_Subscribe(packet, sizeof packet, "t", 0));
    assert(!Mqtt_Subscribe(packet, 7, "t", 1));
    feed_ipd(&r, sub_ok, sizeof sub_ok);
    assert(r.suback == 0x1234 && !r.error);
    memset(&r, 0, sizeof r);
    feed_ipd(&r, sub_fail, sizeof sub_fail);
    assert(r.error && !r.suback);
    memset(&r, 0, sizeof r);
    r.expected_topic = "t";
    r.expected_payload = "value";
    n = Mqtt_Publish(packet, sizeof packet, "t", "value", 0x1234);
    feed_ipd(&r, packet, n);
    assert(r.echo_matched && r.echo_packet_id == 0x1234 && !r.error);
    memset(&r, 0, sizeof r);
    r.expected_topic = "wrong";
    r.expected_payload = "value";
    feed_ipd(&r, packet, n);
    assert(!r.echo_matched && !r.error);
    r.expected_topic = "t";
    r.expected_payload = "other";
    feed_ipd(&r, packet, n);
    assert(!r.echo_matched && !r.error);
    r.expected_payload = "value";
    packet[0] |= 1; /* retained旧消息不能确认一次新的发布。 */
    feed_ipd(&r, packet, n);
    assert(!r.echo_matched && !r.error);
    packet[0] = 0x30;
    packet[1] -= 2;
    memmove(packet + 5, packet + 7, n - 7);
    n -= 2;
    feed_ipd(&r, packet, n);
    assert(r.echo_matched && r.echo_packet_id == 0 && !r.error);
    memset(&r, 0, sizeof r);
    packet[3] = 100; /* 畸形主题长度。 */
    feed_ipd(&r, packet, n);
    assert(r.error && !r.echo_matched);
}
int main(void)
{
    test_protocol();
    test_lora_dedup();
    test_edge();
    test_ring();
    test_commit_must_be_verified();
    test_runtime_recovery_preserves_staging();
    test_modbus();
    test_modbus_diagnostic_frame();
    test_mqtt();
    test_at_binary();
    test_connack_session_flag();
    test_cloud_echo_confirmation();
    puts("All gateway core tests passed");
    return 0;
}
