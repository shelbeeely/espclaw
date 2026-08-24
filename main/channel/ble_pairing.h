/*
 * ESPClaw - channel/ble_pairing.h
 * Xteink X4 only. A device-local (no agent tool, no LLM round-trip) UI
 * flow for pairing an external BLE keyboard (components/xteink_x4/include/
 * hal_ble_keyboard.h) — entered by a physical button gesture, shown
 * through the same hal_screen_display()/hal_screen_update() JSON-screen
 * machinery the agent's display_screen tool uses. See ble_pairing.c's
 * top-of-file comment for the full state machine.
 */
#ifndef ESPCLAW_BLE_PAIRING_H
#define ESPCLAW_BLE_PAIRING_H

#include <stdbool.h>

/* Enter the pairing flow: starts a BLE scan and shows a status screen.
 * No-op if pairing is already in progress. */
void ble_pairing_start(void);

/* True while the pairing screen is on-screen (any state other than idle) —
 * eink_bridge.cpp's hal_screen_tick() calls this each render tick. */
bool ble_pairing_active(void);

/* Advance the pairing state machine. Call every ~50ms, alongside
 * hal_screen_tick() — see channel_eink.c's eink_render_task. No-op when
 * not active. */
void ble_pairing_tick(void);

/* Reset pairing state back to idle without changing what's on screen —
 * call this whenever something ELSE (BACK, hal_eink_show()) takes the
 * screen away from the pairing flow, so the state machine doesn't keep
 * running against a screen it no longer owns. Safe to call when already
 * idle. */
void ble_pairing_cancel(void);

/*
 * Intercepts a fired display_screen action before channel_eink.c forwards
 * it to the agent as a chat message. Returns true if this was a pairing
 * action (list selection or the footer's Cancel button) — the caller
 * should NOT also forward it to the agent. Returns false for any other
 * screen_id/action_name, meaning "not mine, forward normally."
 */
bool ble_pairing_handle_action(const char *screen_id, const char *action_name, int value);

#endif /* ESPCLAW_BLE_PAIRING_H */
