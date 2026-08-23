/*
 * ESPClaw - mem/kv_store_nvs.c
 * NVS-backed kv_store implementation (every board except xteink_x4).
 * Extracted verbatim from tool_memory.c's previous direct-NVS calls —
 * behavior is unchanged from before the kv_store seam existed.
 */
#include "mem/kv_store.h"
#include "mem/nvs_manager.h"
#include "config.h"
#include "nvs_flash.h"
#include "nvs.h"
#include <string.h>
#include <stdio.h>

bool kv_store_get(const char *key, char *value, size_t max_len)
{
    return nvs_mgr_get_str(key, value, max_len);
}

esp_err_t kv_store_set(const char *key, const char *value)
{
    return nvs_mgr_set_str(key, value);
}

esp_err_t kv_store_delete(const char *key)
{
    /* nvs_mgr_set_str with an empty string signals deletion — NVS never
     * actually erases the entry. Pre-existing behavior, kept as-is. */
    return nvs_mgr_set_str(key, "");
}

int kv_store_list(const char *prefix, char *out, size_t out_sz)
{
    if (out_sz > 0) out[0] = '\0';
    if (out_sz == 0) return -1;

    nvs_handle_t handle;
    esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READONLY, &handle);
    if (err != ESP_OK) return -1;

    size_t pos = 0;
    size_t prefix_len = strlen(prefix);
    int count = 0;

    nvs_iterator_t it = NULL;
    err = nvs_entry_find(NVS_DEFAULT_PART_NAME, NVS_NAMESPACE, NVS_TYPE_STR, &it);
    while (err == ESP_OK && it != NULL) {
        nvs_entry_info_t info;
        nvs_entry_info(it, &info);
        if (strncmp(info.key, prefix, prefix_len) == 0) {
            if (count > 0 && pos < out_sz - 2) {
                out[pos++] = ',';
                out[pos++] = ' ';
            }
            if (pos < out_sz - NVS_MAX_KEY_LEN - 1) {
                pos += snprintf(out + pos, out_sz - pos, "%s", info.key);
            }
            count++;
        }
        err = nvs_entry_next(&it);
    }
    nvs_release_iterator(it);
    nvs_close(handle);

    out[pos] = '\0';
    return count;
}
