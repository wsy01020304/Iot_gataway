#include "gw_core.h"
#include <string.h>
#include <math.h>
static uint16_t le16(const uint8_t *p)
{
    return (uint16_t)(p[0] | ((uint16_t)p[1] << 8));
}
int Gw_DedupCheck(const GwRecent *recent, const uint8_t frame[16], uint32_t now)
{
    unsigned i;
    for (i = 0; i < GW_NODES; ++i)
        if (recent->seen[i] && now - recent->ticks[i] < 5000 &&
            memcmp(frame, recent->frames[i], 16) == 0)
            return 1;
    return 0;
}
void Gw_DedupRemember(GwRecent *recent, const uint8_t frame[16], uint32_t now)
{
    unsigned i, slot = 0;
    /* 先找真实节点ID，不能按ID取模，否则节点1与17会互相覆盖。 */
    for (i = 0; i < GW_NODES; ++i)
        if (recent->seen[i] && le16(recent->frames[i] + 4) == le16(frame + 4))
        {
            slot = i;
            break;
        }
    if (i == GW_NODES)
        for (i = 0; i < GW_NODES; ++i)
        {
            if (!recent->seen[i] || now - recent->ticks[i] >= 5000)
            {
                slot = i;
                break;
            }
            if (now - recent->ticks[i] > now - recent->ticks[slot])
                slot = i;
        }
    /* 当前支持16个活跃节点；超出容量时替换最老项，内存使用保持有界。 */
    recent->seen[slot] = 1;
    recent->ticks[slot] = now;
    memcpy(recent->frames[slot], frame, 16);
}
uint16_t Gw_Crc16(const uint8_t *p, size_t n)
{
    uint16_t c = 0xffff;
    size_t i;
    unsigned b;
    for (i = 0; i < n; i++)
    {
        c ^= (uint16_t)p[i] << 8;
        for (b = 0; b < 8; b++)
            c = (c & 0x8000) ? (uint16_t)((c << 1) ^ 0x1021) : (uint16_t)(c << 1);
    }
    return c;
}
uint16_t Mb_Crc16(const uint8_t *p, size_t n)
{
    uint16_t c = 0xffff;
    size_t i;
    unsigned b;
    for (i = 0; i < n; i++)
    {
        c ^= p[i];
        for (b = 0; b < 8; b++)
            c = (c & 1) ? (uint16_t)((c >> 1) ^ 0xa001) : (uint16_t)(c >> 1);
    }
    return c;
}
uint32_t Gw_Crc32(const uint8_t *p, size_t n)
{
    uint32_t c = 0xffffffffUL;
    size_t i;
    unsigned b;
    for (i = 0; i < n; i++)
    {
        c ^= p[i];
        for (b = 0; b < 8; b++)
            c = (c & 1) ? (c >> 1) ^ 0xedb88320UL : c >> 1;
    }
    return c ^ 0xffffffffUL;
}
int Gw_Valid(const GwSample *s)
{
    /* 同时拒绝越界、NaN和无穷；否则浮点异常值可能绕过后续比较。 */
    return s && s->node != 0 && isfinite(s->temperature) && isfinite(s->humidity) &&
           s->temperature >= -40 && s->temperature <= 80 && s->humidity >= 0 && s->humidity <= 100;
}
int Gw_Decode(const uint8_t f[16], GwSample *s)
{
    uint16_t t;
    if (!f || !s || f[0] != 0x54 || f[1] != 0x48 || f[2] != 1 || f[3] != 1 ||
        le16(f + 14) != Gw_Crc16(f, 14))
        return 0;
    memset(s, 0, sizeof *s);
    s->node = le16(f + 4);
    s->sequence =
        (uint32_t)f[6] | ((uint32_t)f[7] << 8) | ((uint32_t)f[8] << 16) | ((uint32_t)f[9] << 24);
    t = le16(f + 10);
    s->temperature = (float)((t & 0x8000) ? (int32_t)t - 65536 : (int32_t)t) / 10.0f;
    s->humidity = (float)le16(f + 12) / 10.0f;
    /* 无线协议为小端整数十分位，转成浮点用于业务处理和显示。 */
    return 1;
}
void Gw_Ack(uint8_t f[16])
{
    uint16_t c;
    f[3] = 2;
    c = Gw_Crc16(f, 14);
    f[14] = (uint8_t)c;
    f[15] = (uint8_t)(c >> 8);
}
static EdgeNode *node(EdgeCore *e, uint16_t id, int allocate)
{
    unsigned i;
    EdgeNode *empty = 0;
    for (i = 0; i < GW_NODES; i++)
    {
        if (e->nodes[i].node == id)
            return &e->nodes[i];
        if (!e->nodes[i].node && !empty)
            empty = &e->nodes[i];
    }
    if (allocate && empty)
    {
        empty->node = id;
        return empty;
    }
    return 0;
}
/* Input comes from the v1 wire protocol (integer tenths); recover that exact
 * resolution before subtraction, so 0.4 -> 0.9 and -32.1 -> -31.6 trigger. */
static int tenths(float x)
{
    return (int)(x * 10.0f + (x < 0 ? -0.5f : 0.5f));
}
int Edge_ShouldReport(EdgeCore *e, const GwSample *s)
{
    EdgeNode *n;
    int dt, dh;
    if (!Gw_Valid(s))
    {
        e->invalid++;
        return 0;
    }
    n = node(e, s->node, 1);
    if (!n)
    {
        e->capacity_errors++;
        return 0;
    }
    if (!n->valid)
        return 1;
    dt = tenths(s->temperature) - tenths(n->last.temperature);
    dh = tenths(s->humidity) - tenths(n->last.humidity);
    /* 按0.1单位比较，避免浮点误差把恰好0.5℃判成小于阈值。 */
    if (dt > -5 && dt < 5 && dh > -10 && dh < 10)
    {
        e->suppressed++;
        return 0;
    }
    return 1;
}
void Edge_Reported(EdgeCore *e, const GwSample *s)
{
    EdgeNode *n = node(e, s->node, 1);
    if (n)
    {
        n->last = *s;
        n->valid = 1;
        /* 仅云端PUBACK后更新基线；LoRa接收成功和入库不等于上报成功。 */
    }
}
size_t Mb_Reply(const uint8_t *r, size_t n, uint8_t a, const uint16_t *g, size_t count, uint8_t *o,
                size_t cap)
{
    uint16_t crc, start = 0, qty = 0;
    size_t i, len;
    uint8_t ex = 0;
    if (!r || !o || !g || n < 4 || r[0] != a || a == 0 || le16(r + n - 2) != Mb_Crc16(r, n - 2))
        return 0;
    if (r[1] != 3 && r[1] != 4)
        ex = 1;
    else if (n != 8)
        ex = 3;
    if (ex == 0)
    {
        start = (uint16_t)((r[2] << 8) | r[3]);
        qty = (uint16_t)((r[4] << 8) | r[5]);
        if (qty == 0 || qty > 125)
            ex = 3;
        else if (start >= count || qty > count - start)
            ex = 2;
    }
    if (ex)
    {
        if (cap < 5)
            return 0;
        o[0] = a;
        o[1] = (uint8_t)(r[1] | 0x80);
        o[2] = ex;
        len = 3;
    }
    else
    {
        len = 3 + 2 * qty;
        if (cap < len + 2)
            return 0;
        o[0] = a;
        o[1] = r[1];
        o[2] = (uint8_t)(qty * 2);
        for (i = 0; i < qty; i++)
        {
            o[3 + i * 2] = (uint8_t)(g[start + i] >> 8);
            o[4 + i * 2] = (uint8_t)g[start + i];
        }
    }
    crc = Mb_Crc16(o, len);
    /* 寄存器高字节先发，Modbus CRC低字节先发，两者顺序不同。 */
    o[len++] = (uint8_t)crc;
    o[len++] = (uint8_t)(crc >> 8);
    return len;
}
static size_t remaining(uint8_t *o, size_t n)
{
    size_t i = 0;
    do
    {
        uint8_t b = (uint8_t)(n % 128);
        n /= 128;
        if (n)
            b |= 0x80;
        o[i++] = b;
    } while (n && i < 4);
    return i;
}
size_t Mqtt_Connect(uint8_t *o, size_t cap, const char *id)
{
    size_t n = strlen(id), h, body = 12 + n;
    if (n > 200 || cap < body + 5)
        return 0;
    o[0] = 0x10;
    h = 1 + remaining(o + 1, body);
    o[h] = 0;
    o[h + 1] = 4;
    memcpy(o + h + 2, "MQTT", 4);
    o[h + 6] = 4;
    o[h + 7] = 2;
    o[h + 8] = 0;
    o[h + 9] = 60;
    o[h + 10] = (uint8_t)(n >> 8);
    o[h + 11] = (uint8_t)n;
    memcpy(o + h + 12, id, n);
    return h + body;
}
size_t Mqtt_Subscribe(uint8_t *o, size_t cap, const char *topic, uint16_t id)
{
    size_t t = strlen(topic), h, body = 5 + t;
    if (!id || !t || t > 200 || cap < body + 5)
        return 0;
    o[0] = 0x82;
    h = 1 + remaining(o + 1, body);
    o[h] = (uint8_t)(id >> 8);
    o[h + 1] = (uint8_t)id;
    o[h + 2] = (uint8_t)(t >> 8);
    o[h + 3] = (uint8_t)t;
    memcpy(o + h + 4, topic, t);
    o[h + 4 + t] = 0; /* 请求QoS0订阅；兼容云端仍按QoS1回传。 */
    return h + body;
}
size_t Mqtt_Publish(uint8_t *o, size_t cap, const char *topic, const char *payload, uint16_t id)
{
    size_t t = strlen(topic), n = strlen(payload), h, body = 4 + t + n;
    if (!id || !t || t > 200 || n > 250 || cap < body + 5)
        return 0;
    o[0] = 0x32;
    /* MQTT QoS1发布携带非零报文ID，后续等待匹配的PUBACK。 */
    h = 1 + remaining(o + 1, body);
    o[h] = (uint8_t)(t >> 8);
    o[h + 1] = (uint8_t)t;
    memcpy(o + h + 2, topic, t);
    o[h + 2 + t] = (uint8_t)(id >> 8);
    o[h + 3 + t] = (uint8_t)id;
    memcpy(o + h + 4 + t, payload, n);
    return h + body;
}
int Mqtt_Feed(MqttParser *p, uint8_t byte, uint8_t *out, size_t cap)
{
    size_t n = 0, mul = 1, i;
    uint8_t b;
    if (p->used >= sizeof p->bytes)
    {
        p->used = 0;
        return -1;
    }
    p->bytes[p->used++] = byte;
    if (p->used < 2)
        return 0;
    for (i = 1; i <= 4; i++)
    {
        if (i >= p->used)
            return 0;
        b = p->bytes[i];
        n += (b & 127) * mul;
        if (!(b & 128))
            break;
        mul *= 128;
    }
    if (i > 4 || n > sizeof p->bytes - i - 1)
    {
        p->used = 0;
        return -1;
    }
    n += i + 1;
    if (p->used < n)
        return 0;
    if (n > cap)
    {
        p->used = 0;
        return -1;
    }
    memcpy(out, p->bytes, n);
    p->used = 0;
    return (int)n;
}
