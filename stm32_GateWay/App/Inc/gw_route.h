#ifndef GW_ROUTE_H
#define GW_ROUTE_H
#include "flash_ring.h"
#define GW_ROUTE_CACHE 128U /* 离线RAM环形队列容量，满时拒绝新增并计数。 */
#define GW_ROUTE_LIVE 16U /* 在线实时队列容量，与Flash写盘批次无关。 */
enum { GW_SOURCE_LIVE, GW_SOURCE_RAM, GW_SOURCE_FLASH };
typedef struct {
    GwSample sample;
    uint32_t block, token; /* block为持久块号；token匹配本次启动的在途确认。 */
    uint16_t index; /* Flash块内记录索引；RAM来源默认使用0。 */
    uint8_t source, success; /* source区分实时/RAM/Flash；success由ESP返回。 */
} CloudRecord;
typedef struct {
    GwSample live[GW_ROUTE_LIVE], cache[GW_ROUTE_CACHE];
    uint16_t live_head, live_count, cache_head, cache_count; /* 队首及已用数量；尾位置由两者计算。 */
    uint32_t dropped, serial;
    uint8_t active, burst; /* active保证单条在途；burst限制连续实时发送次数。 */
    CloudRecord current;
} GwRoute;
void Route_Init(GwRoute *r);
int Route_Offer(GwRoute *r, const GwSample *s, int online);
int Route_Next(GwRoute *r, FlashRing *f, int ready, CloudRecord *out);
int Route_Complete(GwRoute *r, FlashRing *f, const CloudRecord *ack, int success);
int Route_Flush(GwRoute *r, FlashRing *f);
#endif
