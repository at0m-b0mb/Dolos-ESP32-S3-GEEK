/*
 * console_tls.c - generate/cache a self-signed EC cert for the HTTPS console.
 *
 * EC P-256, not RSA: key generation on this chip is ~1 s instead of tens of
 * seconds, and the cert/key are a few hundred bytes instead of a couple of KB -
 * both matter on a device that is also bringing up Wi-Fi, USB and the SD card
 * at boot. The hardware TRNG seeds everything.
 */
#include "console_tls.h"
#include "esp_random.h"
#include "esp_log.h"
#include "nvs.h"
#include <string.h>
#include <stdlib.h>
#include "mbedtls/pk.h"
#include "mbedtls/ecp.h"
#include "mbedtls/x509_crt.h"   /* also declares the x509write_crt_* API */
#include "mbedtls/oid.h"

static const char *TAG = "dolos-tls";

#define NVS_NS  "dolos"
#define K_CRT   "tls_crt"
#define K_KEY   "tls_key"

/* The ESP32 hardware RNG as an mbedtls f_rng callback. Always available and
 * seeded from the radio; adequate for a self-signed appliance certificate. */
static int hw_rng(void *ctx, unsigned char *buf, size_t len)
{
    (void)ctx;
    esp_fill_random(buf, len);
    return 0;
}

static char *nvs_load_blob(nvs_handle_t h, const char *key, size_t *out_len)
{
    size_t len = 0;
    if (nvs_get_blob(h, key, NULL, &len) != ESP_OK || len == 0) return NULL;
    char *buf = malloc(len);
    if (!buf) return NULL;
    if (nvs_get_blob(h, key, buf, &len) != ESP_OK) { free(buf); return NULL; }
    if (out_len) *out_len = len;
    return buf;
}

static bool generate(char **crt_pem, size_t *crt_len, char **key_pem, size_t *key_len)
{
    bool ok = false;
    mbedtls_pk_context key;
    mbedtls_x509write_cert crt;
    mbedtls_pk_init(&key);
    mbedtls_x509write_crt_init(&crt);

    /* Off the heap, not the stack: ~1.5 KB each, and this runs on the console
     * bring-up task whose stack is not generous. */
    unsigned char *keybuf = malloc(1800), *crtbuf = malloc(1800);
    char *kd = NULL, *cd = NULL;
    if (!keybuf || !crtbuf) goto done;

    if (mbedtls_pk_setup(&key, mbedtls_pk_info_from_type(MBEDTLS_PK_ECKEY)) != 0) goto done;
    if (mbedtls_ecp_gen_key(MBEDTLS_ECP_DP_SECP256R1, mbedtls_pk_ec(key), hw_rng, NULL) != 0) goto done;
    if (mbedtls_pk_write_key_pem(&key, keybuf, 1800) != 0) goto done;

    mbedtls_x509write_crt_set_subject_key(&crt, &key);
    mbedtls_x509write_crt_set_issuer_key(&crt, &key);   /* self-signed: issuer == subject */
    if (mbedtls_x509write_crt_set_subject_name(&crt, "CN=Dolos,O=Dolos") != 0) goto done;
    if (mbedtls_x509write_crt_set_issuer_name(&crt, "CN=Dolos,O=Dolos") != 0) goto done;
    mbedtls_x509write_crt_set_version(&crt, MBEDTLS_X509_CRT_VERSION_3);
    mbedtls_x509write_crt_set_md_alg(&crt, MBEDTLS_MD_SHA256);

    /* A positive, random serial. Top bit cleared so the DER INTEGER is positive;
     * a zero first byte is bumped so it is never an all-zero serial. */
    unsigned char serial[16];
    esp_fill_random(serial, sizeof(serial));
    serial[0] &= 0x7F;
    if (serial[0] == 0) serial[0] = 1;
    if (mbedtls_x509write_crt_set_serial_raw(&crt, serial, sizeof(serial)) != 0) goto done;
    if (mbedtls_x509write_crt_set_validity(&crt, "20240101000000", "20440101000000") != 0) goto done;

    if (mbedtls_x509write_crt_pem(&crt, crtbuf, 1800, hw_rng, NULL) != 0) goto done;

    {
        size_t kl = strlen((char *)keybuf) + 1;   /* include the NUL for PEM */
        size_t cl = strlen((char *)crtbuf) + 1;
        kd = malloc(kl); cd = malloc(cl);
        if (!kd || !cd) goto done;
        memcpy(kd, keybuf, kl);
        memcpy(cd, crtbuf, cl);
        *key_pem = kd; *key_len = kl;
        *crt_pem = cd; *crt_len = cl;
        kd = cd = NULL;                            /* ownership handed to caller */
        ok = true;
    }
done:
    free(kd); free(cd);
    free(keybuf); free(crtbuf);
    mbedtls_x509write_crt_free(&crt);
    mbedtls_pk_free(&key);
    return ok;
}

bool console_tls_ensure(char **crt_pem, size_t *crt_len,
                        char **key_pem, size_t *key_len)
{
    *crt_pem = *key_pem = NULL; *crt_len = *key_len = 0;

    nvs_handle_t h;
    if (nvs_open(NVS_NS, NVS_READONLY, &h) == ESP_OK) {
        char *c = nvs_load_blob(h, K_CRT, crt_len);
        char *k = nvs_load_blob(h, K_KEY, key_len);
        nvs_close(h);
        if (c && k) { *crt_pem = c; *key_pem = k; ESP_LOGI(TAG, "loaded TLS cert from NVS"); return true; }
        free(c); free(k);
        *crt_len = *key_len = 0;
    }

    ESP_LOGW(TAG, "generating a self-signed TLS cert (first boot, ~1s)...");
    if (!generate(crt_pem, crt_len, key_pem, key_len)) {
        ESP_LOGE(TAG, "TLS cert generation failed - console will use HTTP");
        return false;
    }
    if (nvs_open(NVS_NS, NVS_READWRITE, &h) == ESP_OK) {
        nvs_set_blob(h, K_CRT, *crt_pem, *crt_len);
        nvs_set_blob(h, K_KEY, *key_pem, *key_len);
        nvs_commit(h);
        nvs_close(h);
    }
    ESP_LOGW(TAG, "TLS cert generated (%u-byte cert) and saved to NVS", (unsigned)*crt_len);
    return true;
}
