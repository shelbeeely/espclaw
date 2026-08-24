/*
 * ESPClaw - components/xteink_x4/src/screen_json.h
 *
 * The runtime interpreter for FreeInk's "Generated Screens" JSON schema
 * (freeink-sdk/libs/ui/FreeInkUI/tools/gen_screen.py — read that script in
 * full before touching screen_json.cpp; it's the authoritative spec this
 * file's parsing has to agree with). gen_screen.py compiles the schema into
 * fixed C++ OFFLINE; this interpreter instead parses it at RUNTIME and
 * drives the same freeink::ui::Screen<N> builder calls directly, so the
 * agent can compose a new screen every turn instead of picking among
 * screens someone pre-compiled.
 *
 * v1 supports a deliberate SUBSET of gen_screen.py's ~19 component `type`s
 * — see screen_json.cpp's dispatch for the exact list — plus two ESPClaw-
 * specific extensions gen_screen.py's schema doesn't have: a "type":"image"
 * component (shows an SD-card BW1 image, since the schema has no generic
 * standalone image child), and an optional "icon" string field on list
 * items (resolved through the existing icons_gen.h/kIconTable lookup;
 * gen_screen.py always leaves ListItem::icon empty).
 *
 * Storage: parses into one of two static ScreenState instances (staging /
 * active), the same double-buffering discipline eink_bridge.cpp's old
 * screen_spec_t used — a parse only ever touches staging, and is copied
 * into active in one shot on success, so the render tick (screen_json_render,
 * called every ~50ms from a different task) never sees a half-parsed
 * screen. A failed parse leaves the active screen exactly as it was.
 */
#pragma once

#include "eink_app_types.h"
#include <stdbool.h>

namespace espclaw {

/*
 * Parse `children_json` (the schema's top-level `children` array, as a
 * JSON array string) into the staging state and, only if the WHOLE parse
 * succeeds (no bad JSON, no component/list-item/footer-button/action table
 * overflow, no unsupported `type`), commit it as the active screen.
 * `screen_id` (may be NULL/"") is stored for screen_json_id() only.
 *
 * is_update=true additionally requires a screen to already be active
 * (fails otherwise) and keeps the existing screen_id rather than replacing
 * it with `screen_id`.
 *
 * Returns false, with the active screen left untouched, on any failure.
 */
bool screen_json_apply(const char *screen_id, const char *children_json, bool is_update);

/* True while a JSON-composed screen (as opposed to the plain agent-reply
 * message view) is the active screen. */
bool screen_json_active();

/* The active screen's screen_id (from the last successful non-update
 * screen_json_apply()), or "" if none is active. */
const char *screen_json_id();

/* Clears the active screen state. Caller (hal_screen_close()) still owns
 * switching FreeInkApp back to the message ScreenFn. */
void screen_json_clear();

/* The ScreenFn registered with FreeInkApp for the JSON-composed view; walks
 * the active ScreenState and issues the matching Screen<N> builder calls
 * every render tick. `user` is unused (the state is file-static). */
void screen_json_render(ScreenT &screen, void *user);

/*
 * Resolves a fired ActionEvent's action id back to the JSON's action NAME
 * string (e.g. "select_network") against the CURRENTLY ACTIVE screen's
 * action table. Returns NULL if `id` is NO_ACTION or doesn't match any
 * action the active screen currently defines (a stale event from a screen
 * that's since changed/closed).
 */
const char *screen_json_action_name(freeink::ui::ActionId id);

} // namespace espclaw
