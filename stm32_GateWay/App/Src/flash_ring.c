#include "flash_ring.h"
#include <string.h>
#define MAGIC 0x47575231UL
#define COMMIT 0x434d4954UL
static void put(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}
static uint32_t get(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static int newer(uint32_t a, uint32_t b)
{
    /* 有效环内序号跨度远小于2^31，用差值比较可跨越32位序号回绕。 */
    return (int32_t)(a - b) > 0;
}
static uint32_t address(FlashRing *r, uint32_t s)
{
    return r->base + s * 4096;
}
static int allocation_header(FlashRing *r, uint32_t s, uint8_t h[32])
{
    if (!r->io.read(r->io.ctx, address(r, s), h, 32))
        return -1;
    return get(h) == MAGIC && get(h + 8) == FR_RECORDS && get(h + 16) == Gw_Crc32(h, 16);
}
static int header(FlashRing *r, uint32_t s, uint8_t h[32])
{
    int valid = allocation_header(r, s, h);
    return valid > 0 ? get(h + 24) == COMMIT : valid;
}
/* A full-sector check avoids erasing virgin/previously-erased sectors. */
static int is_blank(FlashRing *r, uint32_t a)
{
    uint8_t bytes[256];
    uint32_t offset;
    size_t i;
    for (offset = 0; offset < FR_SECTOR_SIZE; offset += sizeof bytes)
    {
        if (!r->io.read(r->io.ctx, a + offset, bytes, sizeof bytes))
            return -1;
        for (i = 0; i < sizeof bytes; ++i)
            if (bytes[i] != 0xff)
                return 0;
    }
    return 1;
}
static int write_failed(FlashRing *r)
{
    ++r->write_failures;
    if (r->consecutive_failures < FR_MAX_WRITE_FAILURES)
        ++r->consecutive_failures;
    if (r->consecutive_failures >= FR_MAX_WRITE_FAILURES)
        r->write_inhibited = 1;
    /* 锁定状态由运行时恢复保留，不能每2秒恢复一次就继续消耗擦写寿命。 */
    return r->write_inhibited ? FR_WRITE_INHIBITED : -1;
}
static int payload_ok(FlashRing *r, uint32_t s, const uint8_t *h)
{
    uint8_t buf[256];
    uint32_t crc = 0xffffffffUL, offset;
    size_t i, n;
    unsigned b;
    for (offset = 32; offset < 4096; offset += (uint32_t)n)
    {
        n = 4096 - offset;
        if (n > sizeof buf)
            n = sizeof buf;
        if (!r->io.read(r->io.ctx, address(r, s) + offset, buf, n))
            return -1;
        for (i = 0; i < n; i++)
        {
            crc ^= buf[i];
            for (b = 0; b < 8; b++)
                crc = (crc & 1) ? (crc >> 1) ^ 0xedb88320UL : crc >> 1;
        }
    }
    return (crc ^ 0xffffffffUL) == get(h + 12);
}
/* Publish recovered pointer metadata only after a complete successful scan. */
static int scan(FlashRing *r)
{
    uint32_t i, min = 0, max = 0, max_sector = 0, read_sector = 0, unread_blocks = 0;
    uint8_t h[32];
    int found = 0, any = 0, v;
    for (i = 0; i < r->sectors; i++)
    {
        v = allocation_header(r, i, h);
        if (v < 0)
            return 0;
        if (!v)
            continue;
        if (!any || newer(get(h + 4), max))
        {
            max = get(h + 4);
            max_sector = i;
            any = 1;
        }
        /* 未提交但头CRC有效的块也占用分配位置，避免失败后总重试同一扇区。 */
        /* A torn data write is still an allocated sector. Retaining this
         * CRC-protected sequence distributes retries/reboots around the ring. */
        if (get(h + 24) != COMMIT)
            continue;
        if (get(h + 20) == 0)
            continue;
        v = payload_ok(r, i, h);
        if (v < 0)
            return 0;
        if (!v)
        {
            uint8_t zero[4] = {0}, check[4];
            r->corrupt++;
            /* Quarantine a CRC-damaged sector; otherwise it permanently blocks rotation. */
            if (!r->io.program(r->io.ctx, address(r, i) + 20, zero, 4) ||
                !r->io.read(r->io.ctx, address(r, i) + 20, check, 4) || get(check) != 0)
                return 0;
            continue;
        }
        unread_blocks++;
        if (!found || newer(min, get(h + 4)))
        {
            min = get(h + 4);
            read_sector = i;
            found = 1;
        }
    }
    r->next_sequence = any ? max + 1 : 1;
    /* 全部扫描成功后才发布读写指针，扫描途中I/O错误不会留下半更新状态。 */
    r->write_sector = any ? (max_sector + 1) % r->sectors : 0;
    r->read_sector = read_sector;
    r->read_record = 0;
    r->unread_blocks = unread_blocks;
    return 1;
}
int Fr_Init(FlashRing *r, FlashIo io, uint32_t base, uint32_t sectors)
{
    if (!r || !io.read || !io.program || !io.erase || sectors < 2 || sectors > 4096 ||
        base % 4096 || base > 0x1000000UL - sectors * 4096)
        return 0;
    memset(r, 0, sizeof *r);
    r->io = io;
    r->base = base;
    r->sectors = sectors;
    memset(r->block, 255, sizeof r->block);
    return scan(r);
}
int Fr_Recover(FlashRing *r)
{
    uint8_t h[32];
    int v, committed = 0;
    if (r->staged == FR_RECORDS)
    {
        /* 先用原写位置、序号和载荷校验协调“实际提交成功、应答丢失”的情况。 */
        /* Program may have completed before an I/O timeout. Reconcile the
         * original target and sequence before the scan changes the pointers. */
        v = header(r, r->write_sector, h);
        if (v < 0)
            return 0;
        if (v && get(h + 4) == r->next_sequence && get(h + 12) == Gw_Crc32(r->block + 32, 4064))
        {
            v = payload_ok(r, r->write_sector, h);
            if (v < 0)
                return 0;
            committed = v;
        }
    }
    if (!scan(r))
        return 0;
    if (committed)
    {
        r->staged = 0;
        memset(r->block, 255, sizeof r->block);
        r->consecutive_failures = 0;
    }
    return 1;
}
static void encode(uint8_t *p, const GwSample *s)
{
    uint32_t f;
    memset(p, 0, 32);
    put(p, s->node);
    put(p + 4, s->sequence);
    memcpy(&f, &s->temperature, 4);
    put(p + 8, f);
    memcpy(&f, &s->humidity, 4);
    put(p + 12, f);
    put(p + 16, s->tick);
    put(p + 28, Gw_Crc32(p, 28));
}
static int decode(const uint8_t *p, GwSample *s)
{
    uint32_t f;
    if (get(p + 28) != Gw_Crc32(p, 28))
        return 0;
    s->node = (uint16_t)get(p);
    s->sequence = get(p + 4);
    f = get(p + 8);
    memcpy(&s->temperature, &f, 4);
    f = get(p + 12);
    memcpy(&s->humidity, &f, 4);
    s->tick = get(p + 16);
    return Gw_Valid(s);
}
int Fr_Append(FlashRing *r, const GwSample *s)
{
    if (r->staged >= FR_RECORDS || r->unread_blocks >= r->sectors)
    {
        r->overflow++;
        return 0;
    }
    if (!Gw_Valid(s))
        return -1;
    encode(r->block + 32 + 32 * r->staged, s);
    r->staged++;
    return 1;
}
int Fr_Commit(FlashRing *r)
{
    uint32_t offset, a;
    uint8_t h[32], marker[4];
    int v;
    if (r->staged != FR_RECORDS)
        return 0;
    if (r->write_inhibited)
        return FR_WRITE_INHIBITED;
    v = header(r, r->write_sector, h);
    if (v < 0)
        return -1;
    if (v && get(h + 20) != 0)
    {
        /* 未消费的已提交扇区不可擦除；宁可拒绝新数据，也不覆盖待补发数据。 */
        r->overflow++;
        return 0;
    }
    a = address(r, r->write_sector);
    memset(r->block, 255, 32);
    put(r->block, MAGIC);
    put(r->block + 4, r->next_sequence);
    put(r->block + 8, FR_RECORDS);
    put(r->block + 12, Gw_Crc32(r->block + 32, 4064));
    put(r->block + 16, Gw_Crc32(r->block, 16));
    v = is_blank(r, a);
    /* 检查整扇区而非只看块头；空扇区直接编程，减少无用擦除。 */
    if (v < 0)
        return -1; /* Read-only failure: no destructive attempt has occurred. */
    if (v)
        ++r->blank_skips;
    else
    {
        ++r->erase_commands; /* Commands issued, including uncertain completions. */
        if (!r->io.erase(r->io.ctx, a))
            return write_failed(r);
        /* Do not program over a partially erased sector. A subsequent retry
         * blank-checks again if erase completed but its response was lost. */
        if (is_blank(r, a) != 1)
            return write_failed(r);
    }
    for (offset = 0; offset < 4096; offset += 256)
        if (!r->io.program(r->io.ctx, a + offset, r->block + offset, 256))
            return write_failed(r);
    /* 页编程后确认块头和全部载荷，再单独写提交标记，撕裂块不会对外可见。 */
    if (!r->io.read(r->io.ctx, a, h, 32) || memcmp(h, r->block, 32) != 0 ||
        payload_ok(r, r->write_sector, h) != 1)
        return write_failed(r);
    put(marker, COMMIT);
    if (!r->io.program(r->io.ctx, a + 24, marker, 4))
        return write_failed(r);
    /* WIP clearing alone does not prove the commit bits reached the NOR array.
     * Never publish a block or discard staging until the marker reads back. */
    if (!r->io.read(r->io.ctx, a + 24, h, 4) || get(h) != COMMIT)
        return write_failed(r);
    /* 提交标记必须回读匹配，之后才能推进指针并清空RAM批次。 */
    if (!r->unread_blocks)
    {
        r->read_sector = r->write_sector;
        r->read_record = 0;
    }
    r->unread_blocks++;
    r->next_sequence++;
    r->write_sector = (r->write_sector + 1) % r->sectors; /* 顺序轮转全部缓存扇区，分散擦除磨损。 */
    r->staged = 0;
    r->consecutive_failures = 0;
    memset(r->block, 255, 4096);
    return 1;
}
int Fr_Peek(FlashRing *r, GwSample *s, uint32_t *seq, uint16_t *index)
{
    uint8_t h[32], record[32];
    if (!r->unread_blocks)
        return 0;
    if (header(r, r->read_sector, h) != 1)
        return -1;
    if (!r->io.read(r->io.ctx, address(r, r->read_sector) + 32 + 32 * r->read_record, record, 32) ||
        !decode(record, s))
        return -1;
    *seq = get(h + 4);
    *index = r->read_record;
    return 1;
}
int Fr_Ack(FlashRing *r)
{
    uint8_t zero[4] = {0}, h[32];
    uint32_t i, s;
    int v;
    if (!r->unread_blocks)
        return 0;
    if ((uint32_t)r->read_record + 1U < FR_RECORDS)
    {
        /* 块内进度仅在RAM保存；重启允许重发，避免每条确认都额外写元数据。 */
        r->read_record++;
        return 1;
    }
    if (!r->io.program(r->io.ctx, address(r, r->read_sector) + 20, zero, 4))
        return -1;
    if (!r->io.read(r->io.ctx, address(r, r->read_sector) + 20, h, 4) || get(h) != 0)
        return -1;
    /* 全部I/O成功后一次发布RAM指针；中途失败仍可安全重试当前确认。 */
    if (r->unread_blocks == 1) /* 最后一个块消费后保留物理内容，下次复用时才擦除。 */
    {
        r->unread_blocks = 0;
        r->read_record = 0;
        return 1;
    }
    for (i = 1; i <= r->sectors; i++)
    {
        s = (r->read_sector + i) % r->sectors;
        v = header(r, s, h);
        if (v < 0) return -1;
        if (v && get(h + 20) != 0)
        {
            v = payload_ok(r, s, h);
            if (v < 0) return -1;
            if (v)
            {
                r->unread_blocks--;
                r->read_record = 0;
                r->read_sector = s;
                return 1;
            }
        }
    }
    return -1;
}
