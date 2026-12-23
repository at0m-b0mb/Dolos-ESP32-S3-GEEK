#include "dolos_test.h"
#include "mbr.h"
#include <string.h>

/* Write one 16-byte MBR entry at slot `i` (0-based). */
static void put(uint8_t s[512], int i, uint8_t type, uint32_t start, uint32_t count)
{
    uint8_t *e = &s[0x1BE + i * 16];
    e[4] = type;
    e[8]  = start & 0xFF; e[9]  = (start >> 8) & 0xFF; e[10] = (start >> 16) & 0xFF; e[11] = (start >> 24) & 0xFF;
    e[12] = count & 0xFF; e[13] = (count >> 8) & 0xFF; e[14] = (count >> 16) & 0xFF; e[15] = (count >> 24) & 0xFF;
}

static void sig(uint8_t s[512]) { s[510] = 0x55; s[511] = 0xAA; }

TEST_MAIN_BEGIN

SUITE("mbr: a sector with no 0x55AA signature is not a partition table");
{
    uint8_t s[512]; memset(s, 0, sizeof s);
    put(s, 0, 0x0C, 2048, 1000);          /* an entry, but no signature */
    mbr_part_t p[4];
    CHECK(!mbr_parse(s, p), "no signature rejected");
    CHECK(p[0].count == 0, "out zeroed on failure");
}

SUITE("mbr: entries parse as little-endian start/count/type");
{
    uint8_t s[512]; memset(s, 0, sizeof s); sig(s);
    put(s, 0, 0x0C, 2048, 65536);
    put(s, 1, 0x83, 67584, 131072);
    mbr_part_t p[4];
    CHECK(mbr_parse(s, p), "valid table parses");
    CHECK(p[0].type == 0x0C && p[0].start == 2048 && p[0].count == 65536, "entry 0");
    CHECK(p[1].type == 0x83 && p[1].start == 67584 && p[1].count == 131072, "entry 1");
    CHECK(p[2].type == 0 && p[3].type == 0, "empty slots stay zero");
}

SUITE("mbr: usable means present and inside the card");
{
    uint8_t s[512]; memset(s, 0, sizeof s); sig(s);
    put(s, 0, 0x0C, 2048, 1000);          /* fine */
    put(s, 1, 0x00, 4096, 1000);          /* type 0 = unused */
    put(s, 2, 0x0C, 8192, 0);             /* zero length */
    put(s, 3, 0x0C, 1000000, 500000);     /* runs past a 1,048,576-sector card */
    mbr_part_t p[4];
    mbr_parse(s, p);
    uint64_t card = 1048576;
    CHECK(mbr_part_usable(p, 0, card), "normal partition usable");
    CHECK(!mbr_part_usable(p, 1, card), "type 0 not usable");
    CHECK(!mbr_part_usable(p, 2, card), "zero length not usable");
    CHECK(!mbr_part_usable(p, 3, card), "past end refused, not clamped");
    CHECK(!mbr_part_usable(p, 4, card), "out-of-range index rejected");
    CHECK(mbr_part_usable(p, 3, 0), "unknown card size skips bounds check");
}

SUITE("mbr: the usable mask reports exactly the shareable slots");
{
    uint8_t s[512]; memset(s, 0, sizeof s); sig(s);
    put(s, 0, 0x0C, 2048, 1000);
    put(s, 2, 0x0C, 8192, 1000);
    mbr_part_t p[4];
    mbr_parse(s, p);
    CHECK(mbr_usable_mask(p, 0) == 0x05, "bits 0 and 2 set");
}

SUITE("mbr: next_usable cycles, wraps, and finds the first from -1");
{
    uint8_t s[512]; memset(s, 0, sizeof s); sig(s);
    put(s, 1, 0x0C, 2048, 1000);
    put(s, 3, 0x0C, 8192, 1000);
    mbr_part_t p[4];
    mbr_parse(s, p);
    CHECK(mbr_next_usable(p, 0, -1) == 1, "first usable is slot 1");
    CHECK(mbr_next_usable(p, 0, 1)  == 3, "1 -> 3");
    CHECK(mbr_next_usable(p, 0, 3)  == 1, "3 wraps back to 1");
}

SUITE("mbr: a single usable partition cycles to itself; none gives -1");
{
    uint8_t s[512]; memset(s, 0, sizeof s); sig(s);
    put(s, 1, 0x0C, 2048, 1000);
    mbr_part_t p[4];
    mbr_parse(s, p);
    CHECK(mbr_next_usable(p, 0, 1) == 1, "only one: stays put");

    uint8_t empty[512]; memset(empty, 0, sizeof empty); sig(empty);
    mbr_part_t q[4];
    mbr_parse(empty, q);
    CHECK(mbr_next_usable(q, 0, -1) == -1, "nothing to share");
    CHECK(mbr_usable_mask(q, 0) == 0, "empty mask");
}

TEST_MAIN_END
