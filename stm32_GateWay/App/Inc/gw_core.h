#ifndef GW_CORE_H
#define GW_CORE_H
#include <stdint.h>
#include <stddef.h>
#define GW_NODES 16U
typedef struct
{
    uint8_t frames[GW_NODES][16], seen[GW_NODES];
    uint32_t ticks[GW_NODES];
} GwRecent;
/* 仅对校验通过的DATA帧使用；入队成功后才Remember，入队失败不能记为已收。 */
int Gw_DedupCheck(const GwRecent *recent, const uint8_t frame[16], uint32_t now);
void Gw_DedupRemember(GwRecent *recent, const uint8_t frame[16], uint32_t now);
typedef struct
{
    uint16_t node;
    uint32_t sequence;
    float temperature, humidity;
    uint32_t tick;
} GwSample;
typedef struct
{
    uint16_t node;
    uint8_t valid;
    GwSample last;
} EdgeNode;
typedef struct
{
    EdgeNode nodes[GW_NODES];
    uint32_t invalid, suppressed, capacity_errors;
} EdgeCore;
uint16_t Gw_Crc16(const uint8_t *p, size_t n);
uint16_t Mb_Crc16(const uint8_t *p, size_t n);
uint32_t Gw_Crc32(const uint8_t *p, size_t n);
int Gw_Decode(const uint8_t frame[16], GwSample *s);
void Gw_Ack(uint8_t frame[16]);
int Gw_Valid(const GwSample *s);
int Edge_ShouldReport(EdgeCore *e, const GwSample *s);
void Edge_Reported(EdgeCore *e, const GwSample *s);
size_t Mb_Reply(const uint8_t *req, size_t n, uint8_t addr, const uint16_t *regs, size_t count,
                uint8_t *out, size_t cap);
size_t Mqtt_Connect(uint8_t *out, size_t cap, const char *id);
size_t Mqtt_Subscribe(uint8_t *out, size_t cap, const char *topic, uint16_t id);
size_t Mqtt_Publish(uint8_t *out, size_t cap, const char *topic, const char *payload,
                    uint16_t packet_id);
typedef struct
{
    uint8_t bytes[512];
    size_t used;
} MqttParser;
/* Returns one complete packet (including fixed header), zero incomplete, -1 malformed. */
int Mqtt_Feed(MqttParser *p, uint8_t byte, uint8_t *out, size_t cap);
#endif
