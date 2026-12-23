/*
 * console_tls.h - self-signed TLS material for the wireless console.
 *
 * The console runs on the device's own WPA2 SoftAP, but anyone else who holds
 * the AP key could otherwise read the session token off the wire. A self-signed
 * certificate, generated once on the device and kept in NVS, closes that gap.
 *
 * Self-signed means a browser warning on first connect - expected on a private
 * appliance with no CA, and preferable to a certificate whose private key was
 * baked into every unit at build time.
 */
#ifndef DOLOS_CONSOLE_TLS_H
#define DOLOS_CONSOLE_TLS_H

#include <stddef.h>
#include <stdbool.h>

/* Return PEM certificate and private key for the HTTPS server. Loads the pair
 * from NVS, or generates a fresh EC P-256 self-signed cert on first call and
 * stores it. The returned buffers are heap-allocated, NUL-terminated, and their
 * lengths INCLUDE the terminating NUL (as esp_https_server expects for PEM).
 *
 * The caller keeps them for the lifetime of the server and does not free them -
 * the TLS stack references the bytes while it runs, and the server runs until
 * the device reboots. Returns false if generation failed (caller should then
 * fall back to plain HTTP so the console stays reachable).
 */
bool console_tls_ensure(char **crt_pem, size_t *crt_len,
                        char **key_pem, size_t *key_len);

#endif /* DOLOS_CONSOLE_TLS_H */
