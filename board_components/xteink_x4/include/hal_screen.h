/*
 * ESPClaw - components/xteink_x4/include/hal_screen.h
 *
 * Pure-C API for composing e-ink screens through FreeInk's own UI stack.
 * Screens are described with the SAME JSON schema FreeInk's own offline
 * "Generated Screens" tool (freeink-sdk/libs/ui/FreeInkUI/tools/gen_screen.py,
 * see docs/freeink-ui.md#generated-screens) compiles into fixed C++ — this
 * component instead interprets that JSON at RUNTIME, so the agent composes
 * arbitrary screens on the fly instead of picking from screens someone
 * pre-compiled. The interpreter (src/screen_json.cpp) is deliberately a
 * SUBSET of gen_screen.py's ~19 component types; see that file for exactly
 * which `type`s are supported and the two ESPClaw-specific extensions
 * ("image", and an "icon" field on list items) gen_screen.py's schema
 * itself doesn't have.
 *
 * Model: three calls, matching the three agent tools 1:1
 * (main/tool/tool_eink_draw.c) — hal_screen_display() pushes a new screen,
 * hal_screen_update() redraws the currently-active one in place, and
 * hal_screen_close() returns to the plain agent-reply view. All three take
 * a `children` JSON array (the schema's top-level `children` field) and
 * parse it ONCE into a compact fixed-capacity intermediate form (not
 * re-parsed every render tick); see screen_json.cpp for that struct and its
 * ScreenFn. hal_screen_tick() — called every ~50ms from channel_eink.c's
 * render task — drives input, FreeInkApp::render(), and present() together.
 *
 * On the plain agent-reply view (no JSON-composed screen active),
 * hal_screen_tick() keeps the original CONFIRM-asks-status/BACK-sleeps
 * global hotkeys. Once a JSON-composed screen is active, button navigation
 * (UP/DOWN moving focus) is handled entirely inside FreeInkApp/FreeInkUI
 * with NO agent round-trip — only a CONFIRM/footer-button selection
 * produces an ActionEvent, which hal_screen_tick() forwards to the agent as
 * an inbound message (see eink_bridge.cpp's hal_screen_tick()). BACK on a
 * JSON-composed screen closes it, same as the agent calling
 * hal_screen_close().
 *
 * NOT YET VERIFIED ON PHYSICAL HARDWARE — same caveat as hal_eink.h/hal_sd.h.
 */
#ifndef ESPCLAW_HAL_SCREEN_H
#define ESPCLAW_HAL_SCREEN_H

#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Max length of hal_eink_show()'s (hal_eink.h) header/title text, kept
 * here rather than hal_eink.h since it's really about the shared header
 * band both the plain message view and JSON-composed screens draw
 * through. */
#define EINK_SCREEN_HEADER_MAX_LEN 48

/* Raw-BW1 image cap for the "image" component (an ESPClaw schema
 * extension — see this header's top comment): header(4) + ceil(w/8)*h
 * packed bytes. 16000 covers e.g. a full-width 800x160 strip or a 320x400
 * portrait image at 1bpp; the right ceiling needs real free-heap
 * measurement on hardware (no PSRAM on the X4) — see PLAN.md's
 * verification notes for this feature. Lives here, not main/config.h:
 * only screen_json.cpp (this component) uses it. */
#define EINK_IMAGE_MAX_BYTES 16000

/* Every built-in icon name usable in a list item's "icon" field (an
 * ESPClaw extension — see this header's top comment), space-separated, for
 * tool schemas and error messages. Available at both 16 and 24px. Keep in
 * sync with the manifest used to generate src/icons_gen.h. */
#define EINK_ICON_NAMES \
    "battery battery_charging wifi wifi_off bell bell_off check close " \
    "chevron_left chevron_right chevron_up chevron_down settings book " \
    "book_open clock message mail sun moon sd image alert success " \
    "warning info thermometer signal"

/*
 * Parse `children_json` (a JSON array string, the schema's `children`
 * field) and push it as the new active screen — replacing whatever was
 * showing (the plain agent-reply view, or a previously LLM-composed
 * screen). `screen_id` (may be NULL/"") is stored only for
 * hal_screen_update()'s active-screen check and diagnostic messages, not
 * rendered anywhere by itself. full_refresh requests a slower FULL_REFRESH
 * (clears ghosting) instead of FAST_REFRESH.
 *
 * Returns false (pending state unchanged, nothing swapped in) if the JSON
 * doesn't parse, a component/action/list-item table would overflow, or an
 * unsupported component `type` is used — never partially applies a screen.
 */
bool hal_screen_display(const char *screen_id, const char *children_json, bool full_refresh);

/*
 * Re-parse `children_json` and redraw the CURRENTLY ACTIVE JSON-composed
 * screen in place (no navigation, no screen_id change) — for refreshing
 * content like a re-scanned list. full_refresh defaults callers should
 * normally pass false (fast refresh). Returns false, with the previously
 * active screen left untouched, if no JSON-composed screen is currently
 * active, or for the same parse/overflow/unsupported-type reasons as
 * hal_screen_display().
 */
bool hal_screen_update(const char *children_json, bool full_refresh);

/* Return the display to the plain agent-reply view. No-op if a JSON-
 * composed screen isn't currently active. */
void hal_screen_close(void);

/*
 * Drive one input+render+present cycle: updates the button state, feeds it
 * to FreeInkApp (redrawing the active screen and collecting any fired
 * action), forwards a fired action to the agent as an inbound message (see
 * this header's top comment), handles the CONFIRM/BACK global hotkeys when
 * no JSON-composed screen is active, and pushes to the panel (a no-op when
 * nothing is dirty). Call every ~50ms from one task — see
 * channel_eink.c's eink_render_task.
 */
void hal_screen_tick(void);

#ifdef __cplusplus
}
#endif

#endif /* ESPCLAW_HAL_SCREEN_H */
