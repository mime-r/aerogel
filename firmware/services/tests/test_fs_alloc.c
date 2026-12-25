/*
 * test_fs_alloc.c — cluster allocation on a volume as the AP30's factory
 * format leaves it (fs_target.c, alloc_clus()).
 *
 * The volume is built in memory, so no mkfs.fat is needed: FAT32, 512-byte
 * clusters, the first 60,000 clusters in use (music) and FSInfo's next-free
 * hint at 2. A new file must not search the FAT from the start for each of
 * its clusters: creating one made every later cluster cost 469 FAT sectors.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "fs.h"
#include "fs_target.h"

#define RSVD     32u
#define NCLUS    70000u
#define FATSZ    ((NCLUS + 2u) * 4u / 512u + 1u)
#define DATA     (RSVD + 2u * FATSZ)
#define TOTAL    (DATA + NCLUS)
#define USED     60000u                /* clusters 3 .. USED + 2 hold "music" */
#define FIRST    (USED + 3u)           /* the first free cluster */
#define EOC      0x0FFFFFFFu

static uint8_t *s_img;
static unsigned long s_reads;
static int s_failures;

#define CHECK(c, m) do { if (c) printf("  PASS: %s\n", m); \
    else { printf("  FAIL: %s (line %d)\n", m, __LINE__); s_failures++; } } while (0)

static int img_read(uint32_t lba, uint32_t count, void *buf)
{
    if (lba + count > TOTAL)
        return -5;
    s_reads += count;
    memcpy(buf, s_img + (size_t)lba * 512u, (size_t)count * 512u);
    return 0;
}

static int img_write(uint32_t lba, uint32_t count, const void *buf)
{
    if (lba + count > TOTAL)
        return -5;
    memcpy(s_img + (size_t)lba * 512u, buf, (size_t)count * 512u);
    return 0;
}

static void put16(uint32_t off, uint32_t v) { s_img[off] = (uint8_t)v; s_img[off + 1] = (uint8_t)(v >> 8); }
static void put32(uint32_t off, uint32_t v) { put16(off, v & 0xFFFFu); put16(off + 2, v >> 16); }
static uint32_t get32(uint32_t off)
{
    return (uint32_t)s_img[off] | (uint32_t)s_img[off + 1] << 8 |
           (uint32_t)s_img[off + 2] << 16 | (uint32_t)s_img[off + 3] << 24;
}

/* FAT entry `c`, in both copies on a write. */
static uint32_t fat_get(uint32_t c) { return get32(RSVD * 512u + c * 4u) & EOC; }
static void fat_put(uint32_t c, uint32_t v)
{
    put32(RSVD * 512u + c * 4u, v);
    put32((RSVD + FATSZ) * 512u + c * 4u, v);
}

static uint32_t fsi_next(void) { return get32(512u + 0x1EC); }

static void format(void)
{
    uint32_t c;

    memset(s_img, 0, (size_t)TOTAL * 512u);
    s_img[0] = 0xEB; s_img[1] = 0x58; s_img[2] = 0x90;
    memcpy(s_img + 3, "MSDOS5.0", 8);
    put16(0x0B, 512u);
    s_img[0x0D] = 1u;                  /* sectors per cluster */
    put16(0x0E, RSVD);
    s_img[0x10] = 2u;                  /* FAT copies */
    put32(0x20, TOTAL);
    put32(0x24, FATSZ);
    put32(0x2C, 2u);                   /* root cluster */
    put16(0x30, 1u);                   /* FSInfo sector */
    memcpy(s_img + 0x52, "FAT32   ", 8);
    put16(0x1FE, 0xAA55u);
    put32(512u, 0x41615252u);          /* FSInfo: free unknown, next-free 2 */
    put32(512u + 0x1E4, 0x61417272u);
    put32(512u + 0x1E8, 0xFFFFFFFFu);
    put32(512u + 0x1EC, 2u);
    put32(512u + 0x1FC, 0xAA550000u);
    fat_put(0, 0x0FFFFFF8u);
    fat_put(1, EOC);
    fat_put(2, EOC);                   /* root directory, empty */
    for (c = 3u; c < FIRST; c++)
        fat_put(c, EOC);
}

/* 1 = the chain from `first` is `n` clusters long and contiguous. */
static int chain_is(uint32_t first, uint32_t n)
{
    uint32_t i;

    for (i = 0; i + 1u < n; i++)
        if (fat_get(first + i) != first + i + 1u)
            return 0;
    return fat_get(first + n - 1u) >= 0x0FFFFFF8u;
}

int main(void)
{
    uint32_t c;

    s_img = malloc((size_t)TOTAL * 512u);
    if (s_img == 0)
        return 2;
    printf("=== fs_target cluster allocation (factory-format FSInfo) ===\n");

    format();
    CHECK(fs_target_mount(1, "SD", img_read, 0) == 0, "mount");
    CHECK(fs_target_set_writer(1, img_write) == 0, "writer");

    /* A 2,000-cluster file. Restarting at the hint for every cluster reads
     * 2,000 x 469 FAT sectors; going on from the last one reads each once. */
    s_reads = 0;
    CHECK(fs_target_file_create("/SD/big.bin", 2000u * 512u) == 0, "create a 2,000-cluster file");
    printf("  sector reads: %lu\n", s_reads);
    CHECK(s_reads < 40000ul, "the FAT is not searched from the start for every cluster");
    CHECK(chain_is(FIRST, 2000u), "the file takes the first free clusters, in order");
    CHECK(fsi_next() == FIRST + 2000u, "FSInfo's next-free is moved past the file");

    /* The next file goes on after it, and a remount starts from FSInfo. */
    CHECK(fs_target_file_create("/SD/two.bin", 3u * 512u) == 0, "create a second file");
    CHECK(chain_is(FIRST + 2000u, 3u), "it follows the first one");
    fs_target_unmount(1);
    CHECK(fs_target_mount(1, "SD", img_read, 0) == 0 &&
          fs_target_set_writer(1, img_write) == 0, "remount");
    CHECK(fs_target_file_create("/SD/three.bin", 512u) == 0 &&
          chain_is(FIRST + 2003u, 1u), "after a remount the search starts at FSInfo's hint");

    /* Only one free cluster, below the hint: the search wraps to find it,
     * and a full volume is reported, not looped on. The FAT is edited behind
     * the driver's back, so mount again to drop its cached sector. */
    fs_target_unmount(1);
    for (c = 2u; c < NCLUS + 2u; c++)
        if (fat_get(c) == 0u)
            fat_put(c, EOC);
    fat_put(10u, 0u);
    CHECK(fs_target_mount(1, "SD", img_read, 0) == 0 &&
          fs_target_set_writer(1, img_write) == 0, "remount on a nearly full volume");
    CHECK(fs_target_file_create("/SD/last.bin", 512u) == 0 && chain_is(10u, 1u),
          "a free cluster below the hint is found");
    CHECK(fs_target_file_create("/SD/none.bin", 512u) != 0, "a full volume is refused");

    printf("%s (%d failure%s)\n", s_failures ? "FAILURES" : "ALL FS ALLOC TESTS PASSED",
           s_failures, s_failures == 1 ? "" : "s");
    free(s_img);
    return s_failures != 0;
}
