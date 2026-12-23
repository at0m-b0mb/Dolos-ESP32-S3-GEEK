#include "plfmt.h"
#include <string.h>

static const uint8_t MAGIC[PLFMT_MAGIC_LEN] = { 'D','L','O','S','E','N','C','1' };

bool plfmt_is_encrypted(const uint8_t *buf, size_t len)
{
    if (!buf || len < PLFMT_MAGIC_LEN) return false;
    return memcmp(buf, MAGIC, PLFMT_MAGIC_LEN) == 0;
}

bool plfmt_payload_len(const uint8_t *buf, size_t blob_len, size_t *ct_len)
{
    if (!ct_len) return false;
    *ct_len = 0;
    if (!plfmt_is_encrypted(buf, blob_len)) return false;
    if (blob_len < PLFMT_OVERHEAD) return false;       /* must hold at least the envelope */
    *ct_len = blob_len - PLFMT_OVERHEAD;
    return true;
}
