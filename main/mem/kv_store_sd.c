/*
 * ESPClaw - mem/kv_store_sd.c
 * SD-card-backed kv_store implementation (xteink_x4 only).
 * One file per key under /espclaw/mem/<key>.kv on the SD card (see
 * board_components/xteink_x4/include/hal_sd.h). Real deletion and a much higher
 * value ceiling than NVS's 512-byte cap (see SD_KV_MAX_VALUE_LEN,
 * config.h) — the actual point of moving memory storage here.
 */
#include "mem/kv_store.h"
#include "hal_sd.h"
#include "util/text_buffer.h"
#include <string.h>
#include <stdio.h>

#define KV_SD_DIR "/espclaw/mem"

static void kv_path(const char *key, char *out, size_t out_sz)
{
    snprintf(out, out_sz, "%s/%s.kv", KV_SD_DIR, key);
}

bool kv_store_get(const char *key, char *value, size_t max_len)
{
    char path[80];
    kv_path(key, path, sizeof(path));
    int n = hal_sd_read_file(path, value, max_len);
    return n >= 0;
}

esp_err_t kv_store_set(const char *key, const char *value)
{
    char path[80];
    kv_path(key, path, sizeof(path));
    return hal_sd_write_file(path, value, strlen(value)) ? ESP_OK : ESP_FAIL;
}

esp_err_t kv_store_delete(const char *key)
{
    char path[80];
    kv_path(key, path, sizeof(path));
    if (!hal_sd_exists(path)) return ESP_OK; /* already gone */
    return hal_sd_remove_file(path) ? ESP_OK : ESP_FAIL;
}

int kv_store_list(const char *prefix, char *out, size_t out_sz)
{
    if (out_sz > 0) out[0] = '\0';
    if (out_sz == 0) return -1;

    static char names[32][HAL_SD_MAX_NAME_LEN];
    int n = hal_sd_list_dir(KV_SD_DIR, ".kv", names, 32);
    if (n < 0) return -1;

    text_buffer_t tb;
    text_buffer_init(&tb, out, out_sz);
    size_t prefix_len = strlen(prefix);
    int count = 0;

    for (int i = 0; i < n; i++) {
        char key[HAL_SD_MAX_NAME_LEN];
        strncpy(key, names[i], sizeof(key) - 1);
        key[sizeof(key) - 1] = '\0';

        size_t len = strlen(key);
        if (len > 3 && strcmp(key + len - 3, ".kv") == 0) key[len - 3] = '\0';

        if (strncmp(key, prefix, prefix_len) != 0) continue;
        if (count > 0) text_buffer_append(&tb, ", ");
        text_buffer_append(&tb, key);
        count++;
    }
    return count;
}
