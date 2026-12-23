/*
 * plfmt.h - the on-card format of an encrypted payload, split out as pure logic
 * so the framing (magic, lengths, bounds) can be host-tested without a crypto
 * library. payload_crypt.c does the actual AES-256-GCM using the device key in
 * NVS; this only describes and validates the envelope.
 *
 * Layout of an encrypted payload file:
 *
 *   offset 0    magic  "DLOSENC1"     (8 bytes, also the GCM additional data)
 *   offset 8    nonce                 (12 bytes, random per file)
 *   offset 20   ciphertext            (plaintext length N)
 *   offset 20+N tag                   (16 bytes, GCM authentication tag)
 *
 * A plaintext DuckyScript file has none of this and is run as-is, so the device
 * reads both kinds transparently and only the stored form differs.
 */
#ifndef DOLOS_PLFMT_H
#define DOLOS_PLFMT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define PLFMT_MAGIC      "DLOSENC1"
#define PLFMT_MAGIC_LEN  8
#define PLFMT_NONCE_LEN  12
#define PLFMT_TAG_LEN    16
#define PLFMT_OVERHEAD   (PLFMT_MAGIC_LEN + PLFMT_NONCE_LEN + PLFMT_TAG_LEN)  /* 36 */

/* Does this buffer begin with the encrypted-payload magic? A buffer shorter
 * than the magic is, by definition, not one. */
bool plfmt_is_encrypted(const uint8_t *buf, size_t len);

/* For a blob of `blob_len` bytes: is it a structurally valid envelope (carries
 * the magic and is at least large enough for an empty payload), and if so what
 * is the ciphertext/plaintext length? Writes *ct_len and returns true, or
 * returns false for anything too short to be real. */
bool plfmt_payload_len(const uint8_t *buf, size_t blob_len, size_t *ct_len);

/* The byte offsets of the parts, for the crypto code to point mbedTLS at. */
static inline size_t plfmt_nonce_off(void) { return PLFMT_MAGIC_LEN; }
static inline size_t plfmt_ct_off(void)    { return PLFMT_MAGIC_LEN + PLFMT_NONCE_LEN; }
static inline size_t plfmt_tag_off(size_t ct_len) { return plfmt_ct_off() + ct_len; }

#endif /* DOLOS_PLFMT_H */
