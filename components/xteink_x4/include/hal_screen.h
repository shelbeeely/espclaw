/*
 * ESPClaw - components/xteink_x4/include/hal_screen.h
 *
 * Pure-C API for composing e-ink screens through FreeInk's own UI stack
 * (FreeInkUI's DrawTarget primitives + FreeInkApp's screen runtime), backed
 * by the same freeink::FreeInkDisplay hal_eink.h already brings up.
 * Implemented in src/eink_bridge.cpp — see that file for the FreeInkApp/
 * DisplayTarget wiring.
 *
 * Model: the agent (via main/tool/tool_eink_draw.c) builds up a small
 * fixed-capacity "screen spec" one element at a time
 * (hal_screen_begin/add_*), then hal_screen_commit() swaps it in as what
 * the single FreeInkApp ScreenFn renders on the next tick. hal_screen_tick()
 * — called every ~50ms from channel_eink.c's render task — drives input
 * (button snapshot), FreeInkApp::render(), and present() together; it also
 * owns the two global hotkeys (CONFIRM/BACK), which bypass FreeInkApp's own
 * on()-based dispatch because a screen built from raw drawing primitives
 * registers no focusable interaction for on() to route to (see
 * eink_bridge.cpp's doc comment for the full explanation).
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

#define EINK_SCREEN_MAX_ELEMENTS 12
#define EINK_SCREEN_TEXT_MAX_LEN 96  /* per-element text, or an IMAGE element's SD path */
#define EINK_SCREEN_HEADER_MAX_LEN 48

/*
 * Start building a new screen: clears the pending spec (does not touch
 * what's currently on screen until hal_screen_commit()). Optional title
 * shown in the panel's header band; pass NULL/"" for none.
 */
void hal_screen_begin(const char *header);

/* Coordinates are in the panel's logical portrait frame
 * (freeink::FreeInkDisplay::getDisplayWidth()/Height()). Each hal_screen_add_*
 * call is rejected outright (returns false, pending spec unchanged) if the
 * element's bounds fall outside the panel or the element table is full —
 * never silently clamped or dropped-without-signal. */
bool hal_screen_add_text(int16_t x, int16_t y, int16_t w, int16_t h, bool bold, const char *text);
bool hal_screen_add_rect(int16_t x, int16_t y, int16_t w, int16_t h, bool filled);
bool hal_screen_add_line(int16_t x0, int16_t y0, int16_t x1, int16_t y1);

/*
 * Draws a raw-BW1 image already on the SD card (see hal_screen.h's format
 * doc: u16 width, u16 height (LE), then packed BW1 rows — row-major,
 * MSB-first, set bit = ink/black; NOT the same polarity as
 * FreeInkDisplay's own raw framebuffer, see eink_bridge.cpp). `path` is an
 * absolute SD path (tool_eink_draw.c resolves/sandboxes it before calling
 * this). Capped at EINK_IMAGE_MAX_BYTES (config.h); returns false if the
 * file doesn't fit, can't be read, or the element table is full.
 */
bool hal_screen_add_image(int16_t x, int16_t y, const char *path);

/*
 * Draws a built-in icon (a fixed, compiled-in set generated once offline
 * from real Lucide SVGs — see components/xteink_x4/src/icons_gen.h; there
 * is no on-device SVG rendering). `size` must be 16 or 24 (the sizes that
 * were generated); `name` is the icon's alias, not the raw Lucide name —
 * see EINK_ICON_NAMES below for the full list. Returns false for an
 * unknown name/size pair, out-of-bounds placement, or a full element
 * table.
 */
bool hal_screen_add_icon(int16_t x, int16_t y, uint8_t size, const char *name);

/* Every valid `name` for hal_screen_add_icon()/the ICON mini-DSL command,
 * space-separated, for tool schemas and error messages. Available at both
 * 16 and 24px (EINK_ICON_SIZES). Keep in sync with the manifest used to
 * generate icons_gen.h. */
#define EINK_ICON_NAMES \
    "battery battery_charging wifi wifi_off bell bell_off check close " \
    "chevron_left chevron_right chevron_up chevron_down settings book " \
    "book_open clock message mail sun moon sd image alert success " \
    "warning info thermometer signal"
#define EINK_ICON_SIZES "16 24"

/*
 * Swap the pending spec in as active and mark the display dirty.
 * full_refresh requests a slower FULL_REFRESH (clears ghosting) instead of
 * FAST_REFRESH; the actual panel push happens on the next hal_screen_tick().
 */
void hal_screen_commit(bool full_refresh);

/*
 * Drive one input+render+present cycle: updates the button state, feeds it
 * to FreeInkApp (redrawing the active spec and dispatching any interactive-
 * component actions), checks the CONFIRM/BACK global hotkeys directly, and
 * pushes to the panel (a no-op when nothing is dirty). Call every ~50ms
 * from one task — see channel_eink.c's eink_render_task.
 */
void hal_screen_tick(void);

#ifdef __cplusplus
}
#endif

#endif /* ESPCLAW_HAL_SCREEN_H */
