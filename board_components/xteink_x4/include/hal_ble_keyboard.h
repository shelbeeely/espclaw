/*
 * ESPClaw - components/xteink_x4/include/hal_ble_keyboard.h
 *
 * Pure-C API over FreeInk's BleKeyboardHost (libs/network/BleKeyboardHost)
 * — a NimBLE central that pairs with an external BLE HID keyboard. This is
 * the first free-text INPUT path the eink channel has ever had: on its
 * own, the channel can only display replies and read the fixed 6-button
 * ladder (CONFIRM/BACK as global hotkeys, or navigating an agent-composed
 * display_screen list — see hal_screen.h). A paired keyboard lets a user
 * type an actual chat message from the device itself.
 *
 * BLE-only (the X4's ESP32-C3 has no Bluetooth Classic radio) and
 * opt-in-but-compiled-in (FREEINK_CAP_BLE_HID_HOST=1, set unconditionally
 * for this component in CMakeLists.txt — BoardConfig.h defaults it to 0,
 * off, on every OTHER FreeInk board/build that doesn't set it). When off,
 * BleKeyboardHost links no-op stub bodies and pulls in no BLE code at all;
 * ESPClaw always wants it on for the X4, so there is no separate "is this
 * compiled in" check here — hal_ble_keyboard_init() simply returns false
 * if BLE bring-up itself fails (radio busy, alloc failure), same as any
 * other init function in this component.
 *
 * Bond persistence (which keyboards are trusted) is BleKeyboardHost's own
 * job via Arduino `Preferences` (NVS) — nothing here duplicates that.
 *
 * Pairing is device-local, not an agent tool: see
 * src/ble_pairing.cpp, entered by holding BACK+CONFIRM together (checked
 * in hal_screen_tick(), eink_bridge.cpp) and shown through the same
 * hal_screen_display()/hal_screen_update() JSON-screen machinery
 * display_screen uses — this file only exposes the underlying BLE
 * primitives ble_pairing.cpp drives.
 *
 * Real BLE keyboard behavior (pairing UX, key-repeat feel, BLE-scan impact
 * on concurrent WiFi — the two share the C3's one 2.4GHz radio via
 * coexistence time-slicing) is NOT verifiable here — same "not yet
 * flash-tested" caveat as the rest of this port.
 */
#ifndef ESPCLAW_HAL_BLE_KEYBOARD_H
#define ESPCLAW_HAL_BLE_KEYBOARD_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Bring up the NimBLE central + load saved pairings. Safe to call once;
 * returns false if BLE bring-up failed. */
bool hal_ble_keyboard_init(void);

/* Scan for nearby BLE peripherals for `ms` milliseconds (BleKeyboardHost
 * default is 5000). Non-blocking — check hal_ble_keyboard_scanning(). */
void hal_ble_keyboard_scan_start(uint32_t ms);
void hal_ble_keyboard_scan_stop(void);
bool hal_ble_keyboard_scanning(void);

/* Devices seen during the last/current scan. Only entries with
 * `is_hid=true` (advertises the HID service) are worth offering to pair
 * with. Returns false for an out-of-range index. */
int hal_ble_keyboard_device_count(void);
bool hal_ble_keyboard_device_at(int index, char *addr_out, size_t addr_sz, char *name_out, size_t name_sz,
                                 int *rssi_out, bool *is_hid_out);

/* Begin an async connect to a scanned or previously-paired address.
 * hal_ble_keyboard_connected() flips true once the link is encrypted and
 * the HID report is subscribed. */
bool hal_ble_keyboard_connect(const char *addr);
void hal_ble_keyboard_disconnect(void);
bool hal_ble_keyboard_connected(void);
bool hal_ble_keyboard_connecting(void);
/* Name of the currently connected device, or "" if none. Points at static
 * storage owned by the underlying BleKeyboardHost singleton — valid until
 * the next disconnect. */
const char *hal_ble_keyboard_connected_name(void);

/*
 * Drive one poll cycle (auto-reconnect + key auto-repeat) and drain
 * translated key events into a line buffer. Call every ~50ms, alongside
 * hal_screen_tick() — see channel_eink.c's eink_render_task.
 *
 * Returns true (and fills `line_out`, NUL-terminated) exactly on the tick
 * where Enter completes a line; false every other tick (line_out
 * untouched). Backspace edits the buffer directly; a line longer than
 * `line_sz - 1` characters silently stops accepting further characters
 * until Enter or Backspace (never overflows, never resets — matches the
 * project's usual "reject outright, don't silently corrupt" bounds
 * discipline, applied here to what's effectively user-typed input instead
 * of a tool argument).
 */
bool hal_ble_keyboard_poll(char *line_out, size_t line_sz);

#ifdef __cplusplus
}
#endif

#endif /* ESPCLAW_HAL_BLE_KEYBOARD_H */
