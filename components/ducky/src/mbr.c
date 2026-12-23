#include "mbr.h"
#include <string.h>

bool mbr_parse(const uint8_t s[512], mbr_part_t out[MBR_PARTS])
{
    memset(out, 0, sizeof(mbr_part_t) * MBR_PARTS);
    if (s[510] != 0x55 || s[511] != 0xAA) return false;   /* no partition table */
    for (int i = 0; i < MBR_PARTS; i++) {
        const uint8_t *e = &s[0x1BE + i * 16];             /* 4 x 16-byte entries */
        out[i].type  = e[4];
        out[i].start = (uint32_t)e[8]  | ((uint32_t)e[9]  << 8) |
                       ((uint32_t)e[10] << 16) | ((uint32_t)e[11] << 24);
        out[i].count = (uint32_t)e[12] | ((uint32_t)e[13] << 8) |
                       ((uint32_t)e[14] << 16) | ((uint32_t)e[15] << 24);
    }
    return true;
}

bool mbr_part_usable(const mbr_part_t p[MBR_PARTS], int idx, uint64_t card_sectors)
{
    if (idx < 0 || idx >= MBR_PARTS) return false;
    if (p[idx].type == 0 || p[idx].count == 0) return false;
    /* A table can lie; a window past the end of the card would let the host
     * address sectors that are not there, so refuse it rather than clamp. */
    if (card_sectors && (uint64_t)p[idx].start + p[idx].count > card_sectors) return false;
    return true;
}

uint8_t mbr_usable_mask(const mbr_part_t p[MBR_PARTS], uint64_t card_sectors)
{
    uint8_t m = 0;
    for (int i = 0; i < MBR_PARTS; i++)
        if (mbr_part_usable(p, i, card_sectors)) m |= (uint8_t)(1u << i);
    return m;
}

int mbr_next_usable(const mbr_part_t p[MBR_PARTS], uint64_t card_sectors, int from)
{
    /* Walk the four slots starting just after `from`, wrapping once. With from
     * = -1 the scan starts at slot 0, so it also serves as "find the first". */
    for (int step = 1; step <= MBR_PARTS; step++) {
        int i = ((from < 0 ? -1 : from) + step) % MBR_PARTS;
        if (i < 0) i += MBR_PARTS;
        if (mbr_part_usable(p, i, card_sectors)) return i;
    }
    return -1;
}
