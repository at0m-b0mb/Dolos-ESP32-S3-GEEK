#include "payload_crypt.h"
#include "plfmt.h"
#include <string.h>
#include "esp_log.h"
#include "esp_random.h"
#include "nvs_flash.h"
#include "nvs.h"
#include "mbedtls/gcm.h"

static const char *TAG = "pcrypt";

#define KEY_LEN  32   /* AES-256 */
static uint8_t s_key[KEY_LEN];
static bool    s_ready;

/* NVS coordinates - same namespace as the TLS cert */
#define NVS_NS  "dolos"
#define NVS_KEY "enc_key"

bool payload_crypt_init(void)
{
    nvs_handle_t h;
    if (nvs_open(NVS_NS, NVS_READWRITE, &h) != ESP_OK) {
        ESP_LOGE(TAG, "nvs_open failed");
        return false;
    }
    size_t len = KEY_LEN;
    esp_err_t e = nvs_get_blob(h, NVS_KEY, s_key, &len);
    if (e == ESP_OK && len == KEY_LEN) {
        ESP_LOGI(TAG, "encryption key loaded from NVS");
    } else {
        /* First run, or corrupted: generate a fresh key */
        esp_fill_random(s_key, KEY_LEN);
        e = nvs_set_blob(h, NVS_KEY, s_key, KEY_LEN);
        if (e != ESP_OK) { nvs_close(h); ESP_LOGE(TAG, "key write failed"); return false; }
        nvs_commit(h);
        ESP_LOGW(TAG, "new encryption key generated and stored");
    }
    nvs_close(h);
    s_ready = true;
    return true;
}

bool payload_crypt_ready(void) { return s_ready; }

bool payload_decrypt(const uint8_t *blob, size_t blob_len,
                     uint8_t *out, size_t *out_len)
{
    if (!s_ready || !out || !out_len) return false;
    *out_len = 0;

    size_t ct_len;
    if (!plfmt_payload_len(blob, blob_len, &ct_len)) return false;

    const uint8_t *nonce = blob + plfmt_nonce_off();
    const uint8_t *ct    = blob + plfmt_ct_off();
    const uint8_t *tag   = blob + plfmt_tag_off(ct_len);

    mbedtls_gcm_context gcm;
    mbedtls_gcm_init(&gcm);
    int ret = mbedtls_gcm_setkey(&gcm, MBEDTLS_CIPHER_ID_AES, s_key, KEY_LEN * 8);
    if (ret != 0) { mbedtls_gcm_free(&gcm); return false; }

    /* The magic bytes are the additional authenticated data - an envelope with a
     * wrong magic would not have reached here, but AAD ties the format to the
     * authentication anyway. */
    ret = mbedtls_gcm_auth_decrypt(&gcm, ct_len,
                                   nonce, PLFMT_NONCE_LEN,
                                   (const unsigned char *)PLFMT_MAGIC, PLFMT_MAGIC_LEN,
                                   tag, PLFMT_TAG_LEN,
                                   ct, out);
    mbedtls_gcm_free(&gcm);
    if (ret != 0) {
        ESP_LOGE(TAG, "decrypt: tag mismatch (tampered or wrong key)");
        memset(out, 0, ct_len);
        return false;
    }
    *out_len = ct_len;
    return true;
}

bool payload_encrypt(const uint8_t *pt, size_t pt_len,
                     uint8_t *out, size_t *out_len)
{
    if (!s_ready || !out || !out_len) return false;
    *out_len = 0;

    /* Write the magic */
    memcpy(out, PLFMT_MAGIC, PLFMT_MAGIC_LEN);

    /* Generate a random nonce */
    uint8_t *nonce = out + plfmt_nonce_off();
    esp_fill_random(nonce, PLFMT_NONCE_LEN);

    uint8_t *ct  = out + plfmt_ct_off();
    uint8_t *tag = out + plfmt_tag_off(pt_len);

    mbedtls_gcm_context gcm;
    mbedtls_gcm_init(&gcm);
    int ret = mbedtls_gcm_setkey(&gcm, MBEDTLS_CIPHER_ID_AES, s_key, KEY_LEN * 8);
    if (ret != 0) { mbedtls_gcm_free(&gcm); return false; }

    ret = mbedtls_gcm_crypt_and_tag(&gcm, MBEDTLS_GCM_ENCRYPT, pt_len,
                                    nonce, PLFMT_NONCE_LEN,
                                    (const unsigned char *)PLFMT_MAGIC, PLFMT_MAGIC_LEN,
                                    pt, ct, PLFMT_TAG_LEN, tag);
    mbedtls_gcm_free(&gcm);
    if (ret != 0) { ESP_LOGE(TAG, "encrypt failed: %d", ret); return false; }

    *out_len = pt_len + PLFMT_OVERHEAD;
    return true;
}

bool payload_crypt_wipe_key(void)
{
    nvs_handle_t h;
    if (nvs_open(NVS_NS, NVS_READWRITE, &h) != ESP_OK) return false;
    esp_err_t e = nvs_erase_key(h, NVS_KEY);
    nvs_commit(h);
    nvs_close(h);
    memset(s_key, 0, KEY_LEN);
    s_ready = false;
    if (e == ESP_OK) ESP_LOGW(TAG, "encryption key WIPED - encrypted payloads are now unrecoverable");
    return e == ESP_OK;
}
