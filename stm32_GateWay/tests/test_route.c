#include "gw_route.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static uint8_t flash[4 * FR_SECTOR_SIZE];
static unsigned erases;
static int fail_next_header;
static int rd(void *c, uint32_t a, uint8_t *p, size_t n)
{ (void)c; if(fail_next_header && a==4096 && n==32){fail_next_header=0; return 0;} assert(a+n<=sizeof flash); memcpy(p,flash+a,n); return 1; }
static int wr(void *c, uint32_t a, const uint8_t *p, size_t n)
{ size_t i; (void)c; assert(a+n<=sizeof flash); for(i=0;i<n;i++) flash[a+i]&=p[i]; return 1; }
static int er(void *c, uint32_t a)
{ (void)c; assert(a%4096==0); memset(flash+a,255,4096); erases++; return 1; }
static FlashRing ring;
static GwRoute route;
static GwSample sample(unsigned seq)
{ GwSample s={1,seq,25,60,seq*2000}; return s; }
static void init(void)
{
    FlashIo io={0,rd,wr,er}; memset(flash,255,sizeof flash); erases=0;
    assert(Fr_Init(&ring,io,0,4)); Route_Init(&route);
}
int main(void)
{
    CloudRecord record, wrong;
    GwSample s; unsigned i;
    init(); s=sample(1); assert(Route_Offer(&route,&s,1));
    assert(Route_Next(&route,&ring,1,&record)==1 && record.source==GW_SOURCE_LIVE);
    wrong=record; wrong.token++; assert(Route_Complete(&route,&ring,&wrong,1)==0);
    assert(Route_Complete(&route,&ring,&record,1)==1 && route.live_count==0 && erases==0);
    init(); for(i=1;i<=126;i++){s=sample(i);assert(Route_Offer(&route,&s,0));}
    assert(Route_Flush(&route,&ring)==0 && ring.unread_blocks==0);
    assert(Route_Next(&route,&ring,1,&record)==1 && record.sample.sequence==1);
    assert(Route_Complete(&route,&ring,&record,0)==1 && route.cache_count==126);
    assert(Route_Next(&route,&ring,1,&record)==1 && record.sample.sequence==1);
    assert(Route_Complete(&route,&ring,&record,1)==1 && route.cache_count==125);
    init(); for(i=1;i<=127;i++){s=sample(i); assert(Route_Offer(&route,&s,0));}
    assert(Route_Flush(&route,&ring)==1 && ring.unread_blocks==1 && route.cache_count==0);
    for(i=0;i<4;i++){s=sample(500+i); assert(Route_Offer(&route,&s,1));}
    for(i=0;i<3;i++){
        assert(Route_Next(&route,&ring,1,&record)==1 && record.source==GW_SOURCE_LIVE);
        assert(Route_Complete(&route,&ring,&record,1)==1);
    }
    assert(Route_Next(&route,&ring,1,&record)==1 && record.source==GW_SOURCE_FLASH);
    assert(Route_Complete(&route,&ring,&record,0)==1 && ring.read_record==0);
    assert(Route_Next(&route,&ring,1,&record)==1 && record.source==GW_SOURCE_LIVE);
    assert(Route_Complete(&route,&ring,&record,0)==1 && route.cache_count==1);
    /* Flash扫描/故障时不妨碍实时发送。 */
    s=sample(999); assert(Route_Offer(&route,&s,1));
    assert(Route_Next(&route,&ring,0,&record)==1 && record.sample.sequence==999);
    assert(Route_Complete(&route,&ring,&record,1)==1);
    init(); for(i=0;i<GW_ROUTE_CACHE;i++){s=sample(i);assert(Route_Offer(&route,&s,0));}
    s=sample(999); assert(!Route_Offer(&route,&s,0));
    assert(route.cache[route.cache_head].sequence==0 && route.dropped==1);
    /* 多次写满/确认/回绕，持久环正常轮转，在线成功不产生擦除。 */
    init(); for(i=0;i<10;i++){
        unsigned j;
        for(j=0;j<127;j++){s=sample(i*127+j);assert(Route_Offer(&route,&s,0));}
        assert(Route_Flush(&route,&ring)==1);
        for(j=0;j<127;j++){
            assert(Route_Next(&route,&ring,1,&record)==1 && record.source==GW_SOURCE_FLASH);
            assert(record.sample.sequence==i*127+j);
            assert(Route_Complete(&route,&ring,&record,1)==1);
        }
    }
    assert(erases==6 && ring.write_sector==2);
    init();
    for(i=0;i<254;i++){s=sample(i);assert(Fr_Append(&ring,&s)==1);if(ring.staged==127)assert(Fr_Commit(&ring)==1);}
    for(i=0;i<126;i++)assert(Fr_Ack(&ring)==1);
    fail_next_header=1;
    assert(Fr_Ack(&ring)==-1);
    assert(ring.unread_blocks==2 && ring.read_record==126 && ring.read_sector==0);
    assert(Fr_Ack(&ring)==1 && ring.unread_blocks==1 && ring.read_sector==1 && ring.read_record==0);
    puts("Realtime routing: immediate, partial replay, fairness, failure, overflow, flash wrap passed");
    return 0;
}
