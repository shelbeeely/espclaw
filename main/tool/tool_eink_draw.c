/*
 * ESPClaw - tool/tool_eink_draw.c
 * E-ink screen composition tools (Xteink X4 only). Included directly by
 * tool_registry.c (not a standalone TU), AFTER tool_sd.c — reuses that
 * file's static sd_tool_resolve_path() helper for eink_show_image's path
 * argument (same textual-inclusion-into-one-TU trick tool_registry.c
 * already relies on for every tool_*.c file).
 *
 * eink_draw_screen's `elements` field is a small newline-delimited mini-DSL
 * (one drawing command per line), not JSON: main/util/json_util.c has no
 * array-of-objects parser (json_get_str/json_get_int only ever find the
 * FIRST occurrence of a key anywhere in the string, with no per-element
 * scoping), and main/agent/agent_loop.c allows at most MAX_TOOL_ROUNDS (5
 * on this board) tool calls per turn — a tool-per-drawing-primitive design
 * would leave no room to actually compose a screen. One call to
 * eink_draw_screen describes the whole thing.
 *
 *   TEXT x,y,w,h,bold,text   (text is everything after the 5th comma, may
 *                              itself contain commas)
 *   RECT x,y,w,h,filled
 *   LINE x0,y0,x1,y1
 *   IMAGE x,y,path            (path is everything after the 2nd comma)
 *   ICON x,y,size,name        (built-in icon, no SD file needed; size is
 *                              16 or 24, name is one of EINK_ICON_NAMES)
 *
 * Coordinates are in the panel's native landscape 800x480 logical frame
 * (see eink_bridge.cpp's ORIENTATION doc comment). Unrecognized lines and
 * elements hal_screen_add_*() rejects (out of bounds, table full) are
 * skipped and counted, not fatal — eink_draw_screen still commits whatever
 * did parse/fit and reports the skip count so the agent can adjust.
 */
#include "hal_screen.h"
#include "util/json_util.h"
#include "config.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static bool tool_eink_draw_screen(const char *input_json, char *result_buf, size_t result_sz)
__attribute__((unused));
static bool tool_eink_show_image(const char *input_json, char *result_buf, size_t result_sz)
__attribute__((unused));

#define EINK_TOOL_ELEMENTS_MAX_LEN 2048

static void eink_draw_apply_line(char *line, int *ok_count, int *skip_count)
{
    int x, y, w, h, flag;
    int consumed;

    if (strncmp(line, "TEXT ", 5) == 0) {
        if (sscanf(line + 5, "%d,%d,%d,%d,%d,%n", &x, &y, &w, &h, &flag, &consumed) == 5) {
            const char *text = line + 5 + consumed;
            if (hal_screen_add_text((int16_t)x, (int16_t)y, (int16_t)w, (int16_t)h, flag != 0, text)) {
                (*ok_count)++;
                return;
            }
        }
    } else if (strncmp(line, "RECT ", 5) == 0) {
        if (sscanf(line + 5, "%d,%d,%d,%d,%d", &x, &y, &w, &h, &flag) == 5) {
            if (hal_screen_add_rect((int16_t)x, (int16_t)y, (int16_t)w, (int16_t)h, flag != 0)) {
                (*ok_count)++;
                return;
            }
        }
    } else if (strncmp(line, "LINE ", 5) == 0) {
        int x1, y1;
        if (sscanf(line + 5, "%d,%d,%d,%d", &x, &y, &x1, &y1) == 4) {
            if (hal_screen_add_line((int16_t)x, (int16_t)y, (int16_t)x1, (int16_t)y1)) {
                (*ok_count)++;
                return;
            }
        }
    } else if (strncmp(line, "IMAGE ", 6) == 0) {
        if (sscanf(line + 6, "%d,%d,%n", &x, &y, &consumed) == 2) {
            const char *path = line + 6 + consumed;
            if (hal_screen_add_image((int16_t)x, (int16_t)y, path)) {
                (*ok_count)++;
                return;
            }
        }
    } else if (strncmp(line, "ICON ", 5) == 0) {
        int size;
        if (sscanf(line + 5, "%d,%d,%d,%n", &x, &y, &size, &consumed) == 3) {
            const char *name = line + 5 + consumed;
            if (hal_screen_add_icon((int16_t)x, (int16_t)y, (uint8_t)size, name)) {
                (*ok_count)++;
                return;
            }
        }
    }
    (*skip_count)++;
}

static bool tool_eink_draw_screen(const char *input_json, char *result_buf, size_t result_sz)
{
    static char header[EINK_SCREEN_HEADER_MAX_LEN];
    static char elements[EINK_TOOL_ELEMENTS_MAX_LEN];
    bool full_refresh = false;

    header[0] = '\0';
    json_get_str(input_json, "header", header, sizeof(header)); /* optional */

    if (!json_get_str(input_json, "elements", elements, sizeof(elements))) {
        elements[0] = '\0';
    }
    /* full_refresh is declared as an integer (0/1), not a JSON boolean, in
     * the tool schema: json_get_int() uses strtol() and would silently
     * never match a literal `true`/`false` token, matching gpio_write's
     * existing "0=LOW,1=HIGH" convention rather than introducing a
     * boolean-typed field this codebase's JSON parser can't read. */
    int full_refresh_i = 0;
    if (json_get_int(input_json, "full_refresh", &full_refresh_i)) full_refresh = (full_refresh_i != 0);

    hal_screen_begin(header[0] ? header : NULL);

    int ok_count = 0, skip_count = 0;
    char *saveptr = NULL;
    char *line = strtok_r(elements, "\n", &saveptr);
    while (line) {
        /* Strip a trailing \r in case the model sends CRLF. */
        size_t len = strlen(line);
        if (len > 0 && line[len - 1] == '\r') line[len - 1] = '\0';
        if (line[0] != '\0') eink_draw_apply_line(line, &ok_count, &skip_count);
        line = strtok_r(NULL, "\n", &saveptr);
    }

    hal_screen_commit(full_refresh);

    if (skip_count > 0) {
        snprintf(result_buf, result_sz, "Screen updated: %d element(s) drawn, %d skipped (bad syntax or out of bounds)",
                 ok_count, skip_count);
    } else {
        snprintf(result_buf, result_sz, "Screen updated: %d element(s) drawn", ok_count);
    }
    return true;
}

static bool tool_eink_show_image(const char *input_json, char *result_buf, size_t result_sz)
{
    static char user_path[SD_TOOL_MAX_PATH_LEN];
    char path[SD_TOOL_MAX_PATH_LEN + 16];
    int x = 0, y = 0;
    bool full_refresh = false;

    if (!json_get_str(input_json, "path", user_path, sizeof(user_path)) || user_path[0] == '\0') {
        snprintf(result_buf, result_sz, "Error: missing path");
        return false;
    }
    /* sd_tool_resolve_path() is defined (static) in tool_sd.c, included
     * into this same translation unit earlier by tool_registry.c. */
    if (!sd_tool_resolve_path(user_path, path, sizeof(path))) {
        snprintf(result_buf, result_sz, "Error: invalid path");
        return false;
    }
    (void)json_get_int(input_json, "x", &x);
    (void)json_get_int(input_json, "y", &y);
    int full_refresh_i = 0;
    if (json_get_int(input_json, "full_refresh", &full_refresh_i)) full_refresh = (full_refresh_i != 0);

    hal_screen_begin(NULL);
    if (!hal_screen_add_image((int16_t)x, (int16_t)y, path)) {
        snprintf(result_buf, result_sz,
                 "Error: could not show %s (missing, too large, wrong format, or out of bounds)", path);
        return false;
    }
    hal_screen_commit(full_refresh);

    snprintf(result_buf, result_sz, "Showing %s", path);
    return true;
}
