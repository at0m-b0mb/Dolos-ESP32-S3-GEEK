/*
 * mbr.h - a pure MBR partition-table reader, split out so the mass-storage
 * image-swap logic (which partition the host is shown) can be exercised by the
 * host test suite without a card. usb_msc.c does the sector I/O; this only
 * interprets the 512-byte sector 0.
 */
#ifndef DOLOS_MBR_H
#define DOLOS_MBR_H

#include <stdbool.h>
#include <stdint.h>

#define MBR_PARTS 4

typedef struct {
    uint32_t start;   /* first LBA of the partition (0 = absent)        */
    uint32_t count;   /* length in sectors (0 = absent)                 */
    uint8_t  type;    /* MBR type byte (0x00 = unused)                  */
} mbr_part_t;

/* Parse sector 0 into out[0..3]. Returns false (and zeroes out) when the boot
 * signature 0x55AA is missing - a card that is one big volume has no table. */
bool mbr_parse(const uint8_t sector0[512], mbr_part_t out[MBR_PARTS]);

/* Is partition `idx` (0-based) one the device can hand to the host: present
 * (type and count non-zero) and wholly inside a card of `card_sectors`? A zero
 * card_sectors skips the bounds check (size unknown). */
bool mbr_part_usable(const mbr_part_t parts[MBR_PARTS], int idx, uint64_t card_sectors);

/* Bitmask (bit i = partition i, 0-based) of the partitions that are usable,
 * for the UI to know what there is to swap between. */
uint8_t mbr_usable_mask(const mbr_part_t parts[MBR_PARTS], uint64_t card_sectors);

/* The next usable partition after `from` (0-based), wrapping, so the operator
 * can cycle. Returns `from` when it is the only usable one, or -1 when none is.
 * `from` may be -1 to mean "find the first usable". */
int mbr_next_usable(const mbr_part_t parts[MBR_PARTS], uint64_t card_sectors, int from);

#endif /* DOLOS_MBR_H */
