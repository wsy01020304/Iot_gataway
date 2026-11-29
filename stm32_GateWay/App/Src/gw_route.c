#include "gw_route.h"
#include <string.h>
void Route_Init(GwRoute *r) { memset(r,0,sizeof *r); } /* 仅清空RAM路由，不擦除Flash。 */
static void pop_live(GwRoute *r) {
    r->live_head=(uint16_t)((r->live_head+1)%GW_ROUTE_LIVE); r->live_count--; /* 队首按容量回绕，释放一条。 */
}
static void pop_cache(GwRoute *r) {
    r->cache_head=(uint16_t)((r->cache_head+1)%GW_ROUTE_CACHE); r->cache_count--; /* 只移动读位置，不覆盖其余缓存。 */
}
int Route_Offer(GwRoute *r,const GwSample *s,int online) {
    if (!Gw_Valid(s)) return 0;
    if(online && r->live_count<GW_ROUTE_LIVE) { /* 在线优先进入实时队列，不等127条。 */
        r->live[(r->live_head+r->live_count)%GW_ROUTE_LIVE]=*s; r->live_count++; return 1;
    }
    if(r->cache_count<GW_ROUTE_CACHE) { /* 离线或实时队列满时转入有限缓存。 */
        r->cache[(r->cache_head+r->cache_count)%GW_ROUTE_CACHE]=*s; r->cache_count++; return 1;
    }
    r->dropped++; return 0; /* 两个入口均无空间，显式计数，不覆盖旧数据。 */
}
int Route_Next(GwRoute *r,FlashRing *f,int ready,CloudRecord *out) {
    int result=0;
    if(r->active) return 0; /* 上一条尚未确认，不能换掉其来源和确认令牌。 */
    memset(&r->current,0,sizeof r->current);
    if(r->live_count && (r->burst<3 || (!r->cache_count && !(ready && f->unread_blocks)))) {
        r->current.sample=r->live[r->live_head]; r->current.source=GW_SOURCE_LIVE;
        if(r->burst<3) r->burst++;
    } else {
        /* 历史Flash先于较新的RAM缓存；实时流最多连续占用三个发送时隙。 */
        if(ready) result=Fr_Peek(f,&r->current.sample,&r->current.block,&r->current.index);
        if(result==1) r->current.source=GW_SOURCE_FLASH;
        else if(r->cache_count) {
            r->current.sample=r->cache[r->cache_head]; r->current.source=GW_SOURCE_RAM;
        } else if(r->live_count) {
            r->current.sample=r->live[r->live_head]; r->current.source=GW_SOURCE_LIVE;
        } else return result;
        r->burst=0;
    }
    if(++r->serial==0) ++r->serial; /* 零令牌保留不用，32位回绕后跳过零。 */
    r->current.token=r->serial; r->active=1; *out=r->current; return 1;
}
int Route_Complete(GwRoute *r,FlashRing *f,const CloudRecord *ack,int success) {
    if(!r->active || ack->token!=r->current.token || ack->source!=r->current.source) return 0; /* 过期确认不得推进队首。 */
    if(r->current.source==GW_SOURCE_FLASH && success && Fr_Ack(f)!=1) return -1;
    if(r->current.source==GW_SOURCE_RAM && success) pop_cache(r); /* 发送失败时原RAM记录保留，重连后再发。 */
    if(r->current.source==GW_SOURCE_LIVE) {
        if(success) pop_live(r);
        else if(r->cache_count<GW_ROUTE_CACHE) { /* 离线或实时队列满时转入有限缓存。 */
            r->cache[(r->cache_head+r->cache_count)%GW_ROUTE_CACHE]=r->current.sample;
            r->cache_count++; pop_live(r);
        } /* 缓存满则保留实时队首，不能覆盖或丢掉在途失败数据。 */
    }
    r->active=0; return 1;
}
int Route_Flush(GwRoute *r,FlashRing *f) {
    unsigned i;
    if(r->active && r->current.source==GW_SOURCE_RAM) return 0; /* RAM队首正在发送，暂不将其搬到Flash改变来源。 */
    if(f->staged==FR_RECORDS) return Fr_Commit(f); /* 优先处理上次仍保留的完整写盘批次。 */
    if(r->cache_count<FR_RECORDS || f->unread_blocks>=f->sectors || f->write_inhibited) return 0;
    /* 整批才搬入Flash暂存；头尾按容量取模，严禁覆盖未消费记录。 */
    for(i=0;i<FR_RECORDS;i++) {
        if(Fr_Append(f,&r->cache[r->cache_head])!=1) return -1;
        pop_cache(r);
    }
    return Fr_Commit(f);
}
