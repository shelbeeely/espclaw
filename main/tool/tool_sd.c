/*
 * ESPClaw - tool/tool_sd.c
 * Generic SD-card file tools (Xteink X4 only). Included directly by
 * tool_registry.c (not a standalone TU), guarded by
 * CONFIG_ESPCLAW_CHANNEL_EINK the same way it's included there.
 *
 * All paths are confined to SD_TOOL_ROOT ("/data"), kept deliberately
 * separate from the memory store's /espclaw/mem and the session log's
 * /espclaw/session.jsonl (mem/kv_store_sd.c, agent/session_store_sd.c) —
 * these agent-facing tools can never touch either. Path validation mirrors
 * hal_gpio_is_allowed()'s "explicit reject, no silent clamping" idiom.
 */
#include "hal_sd.h"
#include "util/json_util.h"
#include "config.h"
#include <stdio.h>
#include <string.h>

static bool tool_sd_write_file(const char *input_json, char *result_buf, size_t result_sz)
__attribute__((unused));
static bool tool_sd_read_file(const char *input_json, char *result_buf, size_t result_sz)
__attribute__((unused));
static bool tool_sd_list_files(const char *input_json, char *result_buf, size_t result_sz)
__attribute__((unused));
static bool tool_sd_delete_file(const char *input_json, char *result_buf, size_t result_sz)
__attribute__((unused));

/* Resolves a user-supplied path (always treated as relative to
 * SD_TOOL_ROOT — the agent never sees or supplies an absolute SD path) into
 * `out`. Rejects empty paths, "..", backslashes, and anything too long —
 * outright, never silently rewritten. */
static bool sd_tool_resolve_path(const char *user_path, char *out, size_t out_sz)
{
    if (!user_path || user_path[0] == '\0') return false;
    if (strstr(user_path, "..") != NULL) return false;
    if (strchr(user_path, '\\') != NULL) return false;
    if (strlen(user_path) >= SD_TOOL_MAX_PATH_LEN) return false;

    const char *rel = (user_path[0] == '/') ? user_path + 1 : user_path;
    int n = snprintf(out, out_sz, "%s/%s", SD_TOOL_ROOT, rel);
    return n > 0 && (size_t)n < out_sz;
}

static bool tool_sd_write_file(const char *input_json, char *result_buf, size_t result_sz)
{
    static char user_path[SD_TOOL_MAX_PATH_LEN];
    static char content[SD_TOOL_MAX_FILE_SIZE + 1];
    char path[SD_TOOL_MAX_PATH_LEN + 16];

    if (!json_get_str(input_json, "path", user_path, sizeof(user_path)) || user_path[0] == '\0' ||
        !json_get_str(input_json, "content", content, sizeof(content))) {
        snprintf(result_buf, result_sz, "Error: missing path or content");
        return false;
    }
    if (!sd_tool_resolve_path(user_path, path, sizeof(path))) {
        snprintf(result_buf, result_sz, "Error: invalid path");
        return false;
    }
    if (!hal_sd_write_file(path, content, strlen(content))) {
        snprintf(result_buf, result_sz, "Error: write failed (SD card not ready?)");
        return false;
    }
    snprintf(result_buf, result_sz, "Wrote %s (%d bytes)", path, (int)strlen(content));
    return true;
}

static bool tool_sd_read_file(const char *input_json, char *result_buf, size_t result_sz)
{
    static char user_path[SD_TOOL_MAX_PATH_LEN];
    static char content[SD_TOOL_MAX_FILE_SIZE + 1];
    char path[SD_TOOL_MAX_PATH_LEN + 16];

    if (!json_get_str(input_json, "path", user_path, sizeof(user_path)) || user_path[0] == '\0') {
        snprintf(result_buf, result_sz, "Error: missing path");
        return false;
    }
    if (!sd_tool_resolve_path(user_path, path, sizeof(path))) {
        snprintf(result_buf, result_sz, "Error: invalid path");
        return false;
    }
    int n = hal_sd_read_file(path, content, sizeof(content));
    if (n < 0) {
        snprintf(result_buf, result_sz, "Not found: %s", path);
        return false;
    }
    snprintf(result_buf, result_sz, "%s", content);
    return true;
}

static bool tool_sd_list_files(const char *input_json, char *result_buf, size_t result_sz)
{
    static char user_path[SD_TOOL_MAX_PATH_LEN];
    static char names[32][HAL_SD_MAX_NAME_LEN];
    char path[SD_TOOL_MAX_PATH_LEN + 16];

    if (!json_get_str(input_json, "path", user_path, sizeof(user_path)) || user_path[0] == '\0') {
        /* No path: list the sandbox root itself */
        strncpy(path, SD_TOOL_ROOT, sizeof(path) - 1);
        path[sizeof(path) - 1] = '\0';
    } else if (!sd_tool_resolve_path(user_path, path, sizeof(path))) {
        snprintf(result_buf, result_sz, "Error: invalid path");
        return false;
    }

    int n = hal_sd_list_dir(path, NULL, names, 32);
    if (n < 0) {
        snprintf(result_buf, result_sz, "Error: listing failed (SD card not ready, or not a directory)");
        return false;
    }

    size_t pos = (size_t)snprintf(result_buf, result_sz, "%s: ", path);
    if (n == 0) {
        snprintf(result_buf, result_sz, "%s: (empty)", path);
        return true;
    }
    for (int i = 0; i < n && pos < result_sz; i++) {
        int w = snprintf(result_buf + pos, result_sz - pos, "%s%s", i > 0 ? ", " : "", names[i]);
        if (w <= 0 || (size_t)w >= result_sz - pos) break;
        pos += (size_t)w;
    }
    return true;
}

static bool tool_sd_delete_file(const char *input_json, char *result_buf, size_t result_sz)
{
    static char user_path[SD_TOOL_MAX_PATH_LEN];
    char path[SD_TOOL_MAX_PATH_LEN + 16];

    if (!json_get_str(input_json, "path", user_path, sizeof(user_path)) || user_path[0] == '\0') {
        snprintf(result_buf, result_sz, "Error: missing path");
        return false;
    }
    if (!sd_tool_resolve_path(user_path, path, sizeof(path))) {
        snprintf(result_buf, result_sz, "Error: invalid path");
        return false;
    }
    if (!hal_sd_remove_file(path)) {
        snprintf(result_buf, result_sz, "Error: delete failed (not found, or SD card not ready)");
        return false;
    }
    snprintf(result_buf, result_sz, "Deleted: %s", path);
    return true;
}
