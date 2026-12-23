/*
 * payload_crypt.h - payload encryption at rest using AES-256-GCM.
 *
 * Key lifecycle: a 256-bit key is generated once (hw_rng via esp_fill_random)
 * and stored in NVS namespace "dolos", key "enc_key". The key never leaves the
 * device: once payloads are encrypted the card is useless without this device.
 *
 * Encrypt: the caller feeds plaintext; the routine writes the DLOSENC1 envelope
 * in-place into an output buffer (magic + nonce + ciphertext + tag).
 *
 * Decrypt: the caller feeds the envelope; the routine writes plaintext into an
 * output buffer (or fails with false if the tag check fails - tampered).
 *
 * Both are streaming-safe: they process through a bounce buffer so they work
 * with PSRAM destinations the DMA path can't reach.
 */
#ifndef DOLOS_PAYLOAD_CRYPT_H
#define DOLOS_PAYLOAD_CRYPT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Ensure the NVS key exists; generate one if missing. Call once at boot. */
bool payload_crypt_init(void);

/* Has a key been provisioned? False before init, or if init failed. */
bool payload_crypt_ready(void);

/* Decrypt an encrypted payload in `blob` (DLOSENC1 envelope) of `blob_len`
 * bytes into `out` (at least `blob_len - 36` bytes). Writes plaintext length to
 * `*out_len`. Returns false on tamper (tag mismatch) or structural error. */
bool payload_decrypt(const uint8_t *blob, size_t blob_len,
                     uint8_t *out, size_t *out_len);

/* Encrypt plaintext `pt` of `pt_len` bytes into `out` (needs `pt_len + 36`
 * bytes). Writes total envelope length to `*out_len`. Returns false on error. */
bool payload_encrypt(const uint8_t *pt, size_t pt_len,
                     uint8_t *out, size_t *out_len);

/* Wipe the key from NVS. After this, encrypted payloads are unrecoverable.
 * Returns false if the erase failed. */
bool payload_crypt_wipe_key(void);

#endif
