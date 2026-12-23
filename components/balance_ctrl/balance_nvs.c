#include "balance_nvs.h"

#include <string.h>

#include "esp_log.h"
#include "nvs.h"
#include "nvs_flash.h"

static const char *TAG = "BAL_NVS";

#define BAL_NVS_NAMESPACE   "bal_cfg"
#define BAL_NVS_KEY_PARAMS  "params"
#define BAL_NVS_MAGIC       0x42414C31U /* "BAL1" */
#define BAL_NVS_VERSION     1U

typedef struct {
    uint32_t magic;
    uint32_t version;
    balance_params_t params;
} bal_nvs_blob_t;

esp_err_t BalanceNvs_LoadParams(balance_params_t *out)
{
    if (out == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    nvs_handle_t handle;
    esp_err_t err = nvs_open(BAL_NVS_NAMESPACE, NVS_READONLY, &handle);
    if (err != ESP_OK) {
        return err;
    }

    bal_nvs_blob_t blob;
    size_t len = sizeof(blob);
    err = nvs_get_blob(handle, BAL_NVS_KEY_PARAMS, &blob, &len);
    nvs_close(handle);

    if (err != ESP_OK) {
        return err;
    }
    if (len != sizeof(blob) || blob.magic != BAL_NVS_MAGIC || blob.version != BAL_NVS_VERSION) {
        ESP_LOGW(TAG, "NVS blob mismatch (len=%u magic=0x%08lX ver=%lu)",
                 (unsigned)len, (unsigned long)blob.magic, (unsigned long)blob.version);
        return ESP_ERR_INVALID_VERSION;
    }

    *out = blob.params;
    ESP_LOGI(TAG, "Loaded balance params from NVS");
    return ESP_OK;
}

esp_err_t BalanceNvs_SaveParams(const balance_params_t *in)
{
    if (in == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    bal_nvs_blob_t blob;
    memset(&blob, 0, sizeof(blob));
    blob.magic   = BAL_NVS_MAGIC;
    blob.version = BAL_NVS_VERSION;
    blob.params  = *in;

    nvs_handle_t handle;
    esp_err_t err = nvs_open(BAL_NVS_NAMESPACE, NVS_READWRITE, &handle);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "nvs_open failed: %s", esp_err_to_name(err));
        return err;
    }

    err = nvs_set_blob(handle, BAL_NVS_KEY_PARAMS, &blob, sizeof(blob));
    if (err == ESP_OK) {
        err = nvs_commit(handle);
    }
    nvs_close(handle);

    if (err == ESP_OK) {
        ESP_LOGI(TAG, "Saved balance params to NVS");
    } else {
        ESP_LOGE(TAG, "Failed to save balance params: %s", esp_err_to_name(err));
    }
    return err;
}

esp_err_t BalanceNvs_EraseParams(void)
{
    nvs_handle_t handle;
    esp_err_t err = nvs_open(BAL_NVS_NAMESPACE, NVS_READWRITE, &handle);
    if (err != ESP_OK) {
        return err;
    }
    err = nvs_erase_key(handle, BAL_NVS_KEY_PARAMS);
    if (err == ESP_OK) {
        err = nvs_commit(handle);
    }
    nvs_close(handle);
    ESP_LOGI(TAG, "Erased balance params from NVS (err=%s)", esp_err_to_name(err));
    return err;
}
