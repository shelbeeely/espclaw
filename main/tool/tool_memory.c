/*
 * ESPClaw - tool/tool_memory.c
 * Persistent memory tool handlers. Included by tool_registry.c.
 * Backed by mem/kv_store.h — NVS on every board, SD card on xteink_x4
 * (see mem/kv_store_nvs.c / mem/kv_store_sd.c).
 */
#include "mem/kv_store.h"
#include "util/json_util.h"
#include "config.h"
#include <stdio.h>
#include <string.h>

static bool tool_memory_set(const char *input_json, char *result_buf, size_t result_sz)
__attribute__((unused));
static bool tool_memory_get(const char *input_json, char *result_buf, size_t result_sz)
__attribute__((unused));
static bool tool_memory_delete(const char *input_json, char *result_buf, size_t result_sz)
__attribute__((unused));
static bool tool_memory_list(const char *input_json, char *result_buf, size_t result_sz)
__attribute__((unused));

/* Value ceiling is board-dependent: NVS caps at NVS_MAX_VALUE_LEN (512),
 * the SD backend can hold much more (SD_KV_MAX_VALUE_LEN, config.h). The
 * enlarged X4 buffers are `static` (BSS), not stack-local — X4 is an
 * ESP32-C3 with an 8KB agent-task stack, and this project already hit and
 * fixed exactly this class of bug once (Telegram's static-buffer fix,
 * PLAN.md Step 8.3). Safe here for the same reason: one agent task
 * processes one message at a time. */
#ifdef CONFIG_ESPCLAW_CHANNEL_EINK
  #define MEM_KEY_BUF_LEN   (SD_KV_MAX_KEY_LEN + 1)
  #define MEM_VALUE_BUF_LEN (SD_KV_MAX_VALUE_LEN + 1)
#else
  #define MEM_KEY_BUF_LEN   (NVS_MAX_KEY_LEN + 1)
  #define MEM_VALUE_BUF_LEN (NVS_MAX_VALUE_LEN + 1)
#endif

static bool tool_memory_set(const char *input_json, char *result_buf, size_t result_sz)
{
#ifdef CONFIG_ESPCLAW_CHANNEL_EINK
    static char key[MEM_KEY_BUF_LEN];
    static char value[MEM_VALUE_BUF_LEN];
#else
    char key[MEM_KEY_BUF_LEN] = {0};
    char value[MEM_VALUE_BUF_LEN] = {0};
#endif

    if (!json_get_str(input_json, "key",   key,   sizeof(key))   || key[0] == '\0' ||
        !json_get_str(input_json, "value", value, sizeof(value))) {
        snprintf(result_buf, result_sz, "Error: missing key or value");
        return false;
    }
    if (strncmp(key, "u_", 2) != 0) {
        snprintf(result_buf, result_sz, "Error: key must start with u_");
        return false;
    }
    esp_err_t err = kv_store_set(key, value);
    if (err != ESP_OK) {
        snprintf(result_buf, result_sz, "Error: storage write failed (%s)", esp_err_to_name(err));
        return false;
    }
    snprintf(result_buf, result_sz, "Stored: %s = %s", key, value);
    return true;
}

static bool tool_memory_get(const char *input_json, char *result_buf, size_t result_sz)
{
#ifdef CONFIG_ESPCLAW_CHANNEL_EINK
    static char key[MEM_KEY_BUF_LEN];
    static char value[MEM_VALUE_BUF_LEN];
#else
    char key[MEM_KEY_BUF_LEN] = {0};
    char value[MEM_VALUE_BUF_LEN] = {0};
#endif

    if (!json_get_str(input_json, "key", key, sizeof(key)) || key[0] == '\0') {
        snprintf(result_buf, result_sz, "Error: missing key");
        return false;
    }
    if (strncmp(key, "u_", 2) != 0) {
        snprintf(result_buf, result_sz, "Error: key must start with u_");
        return false;
    }
    bool found = kv_store_get(key, value, sizeof(value));
    if (!found) {
        snprintf(result_buf, result_sz, "Not found: %s", key);
        return false;
    }
    snprintf(result_buf, result_sz, "%s = %s", key, value);
    return true;
}

static bool tool_memory_delete(const char *input_json, char *result_buf, size_t result_sz)
{
#ifdef CONFIG_ESPCLAW_CHANNEL_EINK
    static char key[MEM_KEY_BUF_LEN];
#else
    char key[MEM_KEY_BUF_LEN] = {0};
#endif

    if (!json_get_str(input_json, "key", key, sizeof(key)) || key[0] == '\0') {
        snprintf(result_buf, result_sz, "Error: missing key");
        return false;
    }
    if (strncmp(key, "u_", 2) != 0) {
        snprintf(result_buf, result_sz, "Error: key must start with u_");
        return false;
    }
    esp_err_t err = kv_store_delete(key);
    if (err != ESP_OK) {
        snprintf(result_buf, result_sz, "Error: storage delete failed (%s)", esp_err_to_name(err));
        return false;
    }
    snprintf(result_buf, result_sz, "Deleted: %s", key);
    return true;
}

static bool tool_memory_list(const char *input_json, char *result_buf, size_t result_sz)
{
    (void)input_json;
    int prefix_len = snprintf(result_buf, result_sz, "User keys: ");
    if (prefix_len < 0 || (size_t)prefix_len >= result_sz) {
        return true; /* pathological tiny result_sz; nothing more to do */
    }

    int count = kv_store_list("u_", result_buf + prefix_len, result_sz - (size_t)prefix_len);
    if (count < 0) {
        snprintf(result_buf, result_sz, "Error: listing keys failed");
        return false;
    }
    if (count == 0) {
        snprintf(result_buf, result_sz, "No user keys stored (keys must start with u_)");
    }
    return true;
}
