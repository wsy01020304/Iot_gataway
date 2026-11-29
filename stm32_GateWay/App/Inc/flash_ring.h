#ifndef FLASH_RING_H
#define FLASH_RING_H
#include "gw_core.h"
#define FR_SECTOR_SIZE 4096U
#define FR_RECORD_SIZE 32U
#define FR_RECORDS 127U
#define FR_MAX_WRITE_FAILURES 3U /* 连续破坏性写入失败上限；到达后禁止继续提交新块。 */
#define FR_WRITE_INHIBITED (-2)
typedef struct
{
    void *ctx;
    int (*read)(void *, uint32_t, uint8_t *, size_t);
    int (*program)(void *, uint32_t, const uint8_t *, size_t);
    int (*erase)(void *, uint32_t);
} FlashIo;
typedef struct
{
    FlashIo io;
    uint32_t base, sectors, write_sector, read_sector, next_sequence, unread_blocks;
    /* write_sector指向下次分配；read_sector/read_record指向下条待云端确认记录。 */
    uint16_t staged, read_record;
    /* staged为RAM中已攒条数，127条连同32字节块头正好组成4KB。 */
    uint32_t overflow, corrupt;
    uint32_t erase_commands, blank_skips, write_failures;
    /* 以上为本次启动统计，不能代表芯片出厂以来的实际磨损次数。 */
    uint8_t consecutive_failures, write_inhibited;
    uint8_t block[FR_SECTOR_SIZE];
} FlashRing;
/* Single owner task. Callbacks must return only after hardware completion/timeout. */
int Fr_Init(FlashRing *r, FlashIo io, uint32_t base, uint32_t sectors);
int Fr_Recover(
    FlashRing *r); /* Runtime rescan preserves staging and reconciles ambiguous commit. */
int Fr_Append(FlashRing *r, const GwSample *s); /* 1 accepted, 0 full, -1 IO */
int Fr_Commit(FlashRing *r);                    /* commits only a FULL 4KB block */
int Fr_Peek(FlashRing *r, GwSample *s, uint32_t *block_seq, uint16_t *index);
int Fr_Ack(FlashRing *r); /* PUBACK confirmed; durable consumed marker per block */
#endif
