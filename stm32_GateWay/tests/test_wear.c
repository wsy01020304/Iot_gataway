#include "flash_ring.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#define SECTORS 4U
#define MAX_SECTORS 2048U
static uint8_t memory[MAX_SECTORS * FR_SECTOR_SIZE];
static unsigned erases[MAX_SECTORS];
static int program_failure, erase_timeout;
static FlashRing ring;
static GwSample sample = {1, 1, 25.0f, 60.0f, 1};
static int read_nor(void *ctx, uint32_t a, uint8_t *p, size_t n)
{
    (void)ctx;
    assert(a + n <= sizeof memory);
    memcpy(p, memory + a, n);
    return 1;
}
static int program_nor(void *ctx, uint32_t a, const uint8_t *p, size_t n)
{
    size_t i;
    (void)ctx;
    assert(n && n <= 256 && a / 256 == (a + n - 1) / 256);
    /* First page (allocation header) succeeds; later data pages fail permanently. */
    if (program_failure && a % FR_SECTOR_SIZE >= 256)
        return 0;
    for (i = 0; i < n; ++i)
    {
        assert((memory[a + i] & p[i]) == p[i]);
        memory[a + i] &= p[i];
    }
    return 1;
}
static int erase_nor(void *ctx, uint32_t a)
{
    (void)ctx;
    assert(a % FR_SECTOR_SIZE == 0 && a < sizeof memory);
    ++erases[a / FR_SECTOR_SIZE];
    memset(memory + a, 255, FR_SECTOR_SIZE);
    if (erase_timeout)
    {
        erase_timeout = 0;
        return 0; /* Physically erased; completion response was lost. */
    }
    return 1;
}
static FlashIo io = {0, read_nor, program_nor, erase_nor};
static unsigned total_erases(void)
{
    unsigned i, sum = 0;
    for (i = 0; i < SECTORS; ++i)
        sum += erases[i];
    return sum;
}
static void reset(int value)
{
    memset(memory, value, sizeof memory);
    memset(erases, 0, sizeof erases);
    program_failure = erase_timeout = 0;
    assert(Fr_Init(&ring, io, 0, SECTORS));
}
static void stage(unsigned sequence)
{
    unsigned i;
    for (i = 0; i < FR_RECORDS; ++i)
    {
        sample.sequence = sequence + i;
        assert(Fr_Append(&ring, &sample) == 1);
    }
}
static void drain(unsigned sequence)
{
    unsigned i;
    GwSample s;
    uint32_t block;
    uint16_t index;
    for (i = 0; i < FR_RECORDS; ++i)
    {
        assert(Fr_Peek(&ring, &s, &block, &index) == 1);
        assert(s.sequence == sequence + i && index == i);
        assert(Fr_Ack(&ring) == 1);
    }
}
static void blank_and_normal_rotation(void)
{
    unsigned b, i, before, min, max;
    reset(255);
    for (b = 0; b < 4; ++b)
    {
        stage(1 + b * FR_RECORDS);
        assert(Fr_Commit(&ring) == 1);
        drain(1 + b * FR_RECORDS);
    }
    assert(total_erases() == 0); /* Virgin sectors must never be needlessly erased. */
    for (b = 4; b < 4004; ++b)
    {
        if (b % 19 == 0)
        {
            before = total_erases();
            assert(Fr_Init(&ring, io, 0, SECTORS));
            assert(total_erases() == before); /* Boot scan never erases. */
        }
        stage(1 + b * FR_RECORDS);
        assert(Fr_Commit(&ring) == 1);
        drain(1 + b * FR_RECORDS);
    }
    min = max = erases[0];
    for (i = 1; i < SECTORS; ++i)
    {
        if (erases[i] < min)
            min = erases[i];
        if (erases[i] > max)
            max = erases[i];
    }
    assert(min == 1000 && max == 1000 && total_erases() == 4000);
    printf("Normal rotation: 4004 blocks, erases [%u,%u,%u,%u]\n", erases[0], erases[1], erases[2],
           erases[3]);
}
static void persistent_program_fault_is_bounded(void)
{
    unsigned i;
    int result;
    reset(0); /* Dirty, reusable partition forces real erases. */
    stage(1);
    program_failure = 1;
    for (i = 0; i < 1000; ++i)
    {
        result = Fr_Commit(&ring);
        assert(result < 0);
        assert(Fr_Recover(&ring));
    }
    assert(ring.staged == FR_RECORDS && ring.write_inhibited);
    assert(total_erases() <= FR_MAX_WRITE_FAILURES);
    printf("Persistent program fault: 1000 retries, %u erase commands, write inhibited\n",
           total_erases());
}
static void ambiguous_erase_is_not_repeated(void)
{
    reset(0);
    stage(1);
    erase_timeout = 1;
    assert(Fr_Commit(&ring) < 0);
    assert(total_erases() == 1);
    assert(Fr_Recover(&ring));
    assert(Fr_Commit(&ring) == 1);
    assert(total_erases() == 1);
    drain(1);
}
static void failed_allocations_rotate_across_reboots(void)
{
    unsigned i, min, max;
    reset(255);
    program_failure = 1;
    for (i = 0; i < 40; ++i)
    {
        stage(1);
        assert(Fr_Commit(&ring) < 0);
        assert(
            Fr_Init(&ring, io, 0, SECTORS)); /* Actual reboot loses RAM, not allocation history. */
    }
    min = max = erases[0];
    for (i = 1; i < SECTORS; ++i)
    {
        if (erases[i] < min)
            min = erases[i];
        if (erases[i] > max)
            max = erases[i];
    }
    assert(min == 9 && max == 9);
    printf("Interrupted allocations: 40 boots, erases [%u,%u,%u,%u]\n", erases[0], erases[1],
           erases[2], erases[3]);
}
static void configured_partition_rotation(void)
{
    unsigned b, i, min, max, sum = 0;
    reset(255);
    assert(Fr_Init(&ring, io, 0, MAX_SECTORS));
    for (b = 0; b < MAX_SECTORS * 2; ++b)
    {
        stage(1 + b * FR_RECORDS);
        assert(Fr_Commit(&ring) == 1);
        drain(1 + b * FR_RECORDS);
        if (b % 257 == 0)
            assert(Fr_Init(&ring, io, 0, MAX_SECTORS));
    }
    min = max = erases[0];
    for (i = 0; i < MAX_SECTORS; ++i)
    {
        sum += erases[i];
        if (erases[i] < min)
            min = erases[i];
        if (erases[i] > max)
            max = erases[i];
    }
    assert(min == 1 && max == 1 && sum == MAX_SECTORS);
    printf("2048-sector partition: 4096 blocks, erase min=%u max=%u total=%u\n", min, max, sum);
}
static void full_ring_does_not_erase(void)
{
    unsigned b, i, before;
    reset(255);
    for (b = 0; b < SECTORS; ++b)
    {
        stage(1 + b * FR_RECORDS);
        assert(Fr_Commit(&ring) == 1);
    }
    before = total_erases();
    for (i = 0; i < 20; ++i)
    {
        assert(Fr_Append(&ring, &sample) == 0);
        assert(Fr_Commit(&ring) == 0);
        assert(Fr_Recover(&ring));
    }
    assert(total_erases() == before && ring.unread_blocks == SECTORS);
    for (b = 0; b < SECTORS; ++b)
        drain(1 + b * FR_RECORDS);
}
static void sequence_rollover(void)
{
    unsigned b;
    reset(255);
    ring.next_sequence = UINT32_MAX - 1;
    for (b = 0; b < 3; ++b)
    {
        stage(1 + b * FR_RECORDS);
        assert(Fr_Commit(&ring) == 1);
    }
    assert(Fr_Init(&ring, io, 0, SECTORS));
    assert(ring.next_sequence == 1 && ring.write_sector == 3 && ring.unread_blocks == 3);
    for (b = 0; b < 3; ++b)
        drain(1 + b * FR_RECORDS);
}
int main(int argc, char **argv)
{
    const char *which = argc > 1 ? argv[1] : "all";
    if (!strcmp(which, "all") || !strcmp(which, "normal"))
        blank_and_normal_rotation();
    if (!strcmp(which, "all") || !strcmp(which, "fault"))
        persistent_program_fault_is_bounded();
    if (!strcmp(which, "all") || !strcmp(which, "erase"))
        ambiguous_erase_is_not_repeated();
    if (!strcmp(which, "all") || !strcmp(which, "reboot"))
        failed_allocations_rotate_across_reboots();
    if (!strcmp(which, "all") || !strcmp(which, "partition"))
        configured_partition_rotation();
    if (!strcmp(which, "all") || !strcmp(which, "full"))
        full_ring_does_not_erase();
    if (!strcmp(which, "all") || !strcmp(which, "rollover"))
        sequence_rollover();
    puts("All flash wear tests passed");
    return 0;
}
