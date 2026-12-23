#include "dolos_test.h"
#include "plfmt.h"
#include <string.h>

/* Build a valid envelope in `out` with `pt_len` bytes of dummy ciphertext.
 * Returns total blob length. */
static size_t fake_envelope(uint8_t *out, size_t pt_len)
{
    memcpy(out, PLFMT_MAGIC, PLFMT_MAGIC_LEN);
    /* nonce: all 0x11 */
    memset(out + plfmt_nonce_off(), 0x11, PLFMT_NONCE_LEN);
    /* ciphertext: all 0xCC */
    memset(out + plfmt_ct_off(), 0xCC, pt_len);
    /* tag: all 0xAA */
    memset(out + plfmt_tag_off(pt_len), 0xAA, PLFMT_TAG_LEN);
    return pt_len + PLFMT_OVERHEAD;
}

TEST_MAIN_BEGIN

    SUITE("plfmt: plaintext is not encrypted");
    {
        const uint8_t plain[] = "REM hello\nSTRING hi\n";
        CHECK(!plfmt_is_encrypted(plain, sizeof(plain) - 1), "plain text is not encrypted");
        CHECK(!plfmt_is_encrypted(NULL, 0), "NULL is not encrypted");
        CHECK(!plfmt_is_encrypted(plain, 4), "too-short is not encrypted");
    }

    SUITE("plfmt: magic recognized at the start of a valid envelope");
    {
        uint8_t buf[256];
        size_t total = fake_envelope(buf, 100);
        CHECK(plfmt_is_encrypted(buf, total), "valid envelope detected");
        /* Wrong magic */
        buf[0] = 'X';
        CHECK(!plfmt_is_encrypted(buf, total), "wrong magic rejected");
    }

    SUITE("plfmt: payload_len extracts ciphertext length correctly");
    {
        uint8_t buf[256];
        size_t total = fake_envelope(buf, 42);
        size_t ct = 0;
        CHECK(plfmt_payload_len(buf, total, &ct), "valid envelope parsed");
        CHECK(ct == 42, "ciphertext length is 42");
    }

    SUITE("plfmt: empty payload (zero ciphertext bytes) is valid");
    {
        uint8_t buf[64];
        size_t total = fake_envelope(buf, 0);
        CHECK(total == PLFMT_OVERHEAD, "envelope is exactly overhead size");
        size_t ct = 999;
        CHECK(plfmt_payload_len(buf, total, &ct), "empty envelope accepted");
        CHECK(ct == 0, "ciphertext length is 0");
    }

    SUITE("plfmt: truncated envelope rejected");
    {
        uint8_t buf[64];
        fake_envelope(buf, 10);
        size_t ct = 999;
        /* Chop off the tag */
        CHECK(!plfmt_payload_len(buf, PLFMT_OVERHEAD - 1, &ct), "too-short rejected");
        CHECK(ct == 0, "ct_len zeroed on failure");
        /* NULL ct_len pointer */
        CHECK(!plfmt_payload_len(buf, 100, NULL), "NULL ct_len rejected");
    }

    SUITE("plfmt: offset helpers are consistent with the layout");
    {
        CHECK(plfmt_nonce_off() == PLFMT_MAGIC_LEN, "nonce follows magic");
        CHECK(plfmt_ct_off() == PLFMT_MAGIC_LEN + PLFMT_NONCE_LEN, "ct follows nonce");
        size_t ct_len = 50;
        CHECK(plfmt_tag_off(ct_len) == plfmt_ct_off() + ct_len, "tag follows ciphertext");
        CHECK(plfmt_tag_off(ct_len) + PLFMT_TAG_LEN == ct_len + PLFMT_OVERHEAD,
              "total = ct_len + overhead");
    }

TEST_MAIN_END
