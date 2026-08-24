/*
 * ESPClaw - tool/tool_eink_draw.c
 * E-ink screen composition tools (Xteink X4 only). Included directly by
 * tool_registry.c (not a standalone TU).
 *
 * Three tools, not one per screen component: `display_screen`,
 * `update_screen`, `close_screen`. `display_screen`'s `children` argument
 * is the SAME JSON schema FreeInk's own offline "Generated Screens" tool
 * compiles (freeink-sdk/libs/ui/FreeInkUI/tools/gen_screen.py,
 * docs/freeink-ui.md#generated-screens) — this board interprets it at
 * runtime instead (board_components/xteink_x4/src/screen_json.cpp is the
 * interpreter; read that file for exactly which component `type`s v1
 * supports and its two ESPClaw-specific schema extensions). This file's
 * only job is pulling the `children` array out of the tool call's JSON as
 * one opaque string and handing it to hal_screen_display()/
 * hal_screen_update() — it does not itself understand the schema.
 *
 * Coordinates (the "image" extension's x/y/w/h) are in the panel's native
 * landscape 800x480 logical frame (see eink_bridge.cpp's ORIENTATION doc
 * comment).
 */
#include "hal_screen.h"
#include "util/json_util.h"
#include "config.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static bool tool_eink_display_screen(const char *input_json, char *result_buf, size_t result_sz)
__attribute__((unused));
static bool tool_eink_update_screen(const char *input_json, char *result_buf, size_t result_sz)
__attribute__((unused));
static bool tool_eink_close_screen(const char *input_json, char *result_buf, size_t result_sz)
__attribute__((unused));

/* `children` can never be larger than the whole tool call's input JSON
 * (MAX_MESSAGE_LEN, config.h — the ceiling agent_loop.c's tool_input
 * buffer enforces on every tool call), so that's this buffer's natural
 * size too. */
#define EINK_TOOL_CHILDREN_MAX_LEN MAX_MESSAGE_LEN
#define EINK_TOOL_SCREEN_ID_MAX_LEN 40

static bool eink_extract_children(const char *input_json, char *out, size_t out_sz, char *result_buf,
                                   size_t result_sz)
{
    const char *arr = json_get_object(input_json, "children");
    if (!arr) {
        snprintf(result_buf, result_sz, "Error: missing children array");
        return false;
    }
    if (json_copy_object(arr, out, out_sz) < 0) {
        snprintf(result_buf, result_sz, "Error: children too large (payload must fit the tool call's %d-byte limit)",
                 (int)MAX_MESSAGE_LEN);
        return false;
    }
    return true;
}

static bool tool_eink_display_screen(const char *input_json, char *result_buf, size_t result_sz)
{
    static char screen_id[EINK_TOOL_SCREEN_ID_MAX_LEN];
    static char children[EINK_TOOL_CHILDREN_MAX_LEN];

    screen_id[0] = '\0';
    json_get_str(input_json, "screen", screen_id, sizeof(screen_id)); /* optional */

    if (!eink_extract_children(input_json, children, sizeof(children), result_buf, result_sz)) return false;

    /* full_refresh: an integer (0/1), not a JSON boolean — json_get_int()
     * uses strtol() and can't match a literal true/false token, matching
     * gpio_write's existing "0=LOW,1=HIGH" convention. Default true:
     * display_screen is a navigation (a new screen), which reads better
     * with a clean full refresh than fast/ghosted. */
    int full_refresh_i = 1;
    json_get_int(input_json, "full_refresh", &full_refresh_i);

    if (!hal_screen_display(screen_id[0] ? screen_id : NULL, children, full_refresh_i != 0)) {
        snprintf(result_buf, result_sz,
                 "Error: could not display screen (bad JSON, an unsupported component type, or too many "
                 "components/list items/footer buttons/actions for one screen)");
        return false;
    }
    snprintf(result_buf, result_sz, "Screen '%s' displayed", screen_id[0] ? screen_id : "(unnamed)");
    return true;
}

static bool tool_eink_update_screen(const char *input_json, char *result_buf, size_t result_sz)
{
    static char children[EINK_TOOL_CHILDREN_MAX_LEN];

    if (!eink_extract_children(input_json, children, sizeof(children), result_buf, result_sz)) return false;

    /* Default false: update_screen redraws the current screen's content in
     * place, not a navigation — fast refresh reads better here. */
    int full_refresh_i = 0;
    json_get_int(input_json, "full_refresh", &full_refresh_i);

    if (!hal_screen_update(children, full_refresh_i != 0)) {
        snprintf(result_buf, result_sz,
                 "Error: could not update screen (no screen is currently displayed — call display_screen first — "
                 "or the JSON was bad, used an unsupported component type, or overflowed a component/list-item/"
                 "footer-button/action table)");
        return false;
    }
    snprintf(result_buf, result_sz, "Screen updated");
    return true;
}

static bool tool_eink_close_screen(const char *input_json, char *result_buf, size_t result_sz)
{
    (void)input_json;
    hal_screen_close();
    snprintf(result_buf, result_sz, "Screen closed");
    return true;
}
