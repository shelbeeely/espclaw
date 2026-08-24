/*
 * ESPClaw - channel/ble_pairing.c
 * Xteink X4 only — see ble_pairing.h.
 *
 * State machine:
 *   IDLE -> SCANNING (ble_pairing_start(): hal_ble_keyboard_scan_start(),
 *     shows a "Scanning..." popup screen)
 *   SCANNING -> SHOWING_RESULTS once hal_ble_keyboard_scanning() goes
 *     false: builds a `list` screen from every HID-advertising discovered
 *     device (hal_screen_update(), same screen id, no navigation) — or, if
 *     none were found, a "No keyboards found" message and straight to
 *     MESSAGE (see below).
 *   SHOWING_RESULTS -> CONNECTING when ble_pairing_handle_action() sees a
 *     list selection (the agent-tool path is not involved — see
 *     channel_eink.c's eink_on_screen_action(), which calls
 *     ble_pairing_handle_action() BEFORE deciding whether to forward
 *     anything to the agent): calls hal_ble_keyboard_connect() and shows a
 *     "Connecting..." message.
 *   CONNECTING -> MESSAGE once hal_ble_keyboard_connected() (success) or
 *     hal_ble_keyboard_connecting() goes false without connecting
 *     (failure) — shows the final "Paired with <name>" / "Connection
 *     failed" text.
 *   MESSAGE -> IDLE after a few seconds (hal_screen_close()).
 * BACK at any point (routed by eink_bridge.cpp's hal_screen_tick(), same
 * as any other JSON-composed screen) closes the screen; hal_screen_close()
 * calls ble_pairing_cancel() to reset this state machine to IDLE so it
 * doesn't keep ticking against a screen it no longer owns.
 */
#include "ble_pairing.h"
#include "hal_screen.h"
#include "hal_ble_keyboard.h"
#include "esp_timer.h"
#include <stdio.h>
#include <string.h>

#define BLE_PAIR_SCREEN_ID "ble_pair"
#define BLE_PAIR_SCAN_MS 5000
#define BLE_PAIR_MESSAGE_HOLD_US (3 * 1000000LL)
#define BLE_PAIR_MAX_DEVICES 8 /* screen_json.cpp's kMaxListItems */

typedef enum {
    BLE_PAIR_IDLE = 0,
    BLE_PAIR_SCANNING,
    BLE_PAIR_SHOWING_RESULTS,
    BLE_PAIR_CONNECTING,
    BLE_PAIR_MESSAGE,
} ble_pair_state_t;

static ble_pair_state_t s_state = BLE_PAIR_IDLE;
static int64_t s_message_until_us = 0;
/* Index into the discovered-device list at the moment the user selected
 * it, so CONNECTING can re-derive the address without re-scanning. */
static char s_connecting_addr[18];

/* Escapes '"'/'\\' and drops control bytes so an untrusted BLE-advertised
 * device name can't break the hand-built JSON below. */
static void json_escape_into(const char *src, char *out, size_t out_sz)
{
    size_t o = 0;
    for (const char *p = src; *p && o + 2 < out_sz; p++) {
        unsigned char c = (unsigned char)*p;
        if (c == '"' || c == '\\') {
            out[o++] = '\\';
            out[o++] = (char)c;
        } else if (c >= 0x20 && c < 0x7f) {
            out[o++] = (char)c;
        }
        /* else: drop the byte */
    }
    out[o] = '\0';
}

static void show_message(const char *title, const char *message, bool full_refresh)
{
    static char children[512];
    char safe_msg[220];
    json_escape_into(message, safe_msg, sizeof(safe_msg));
    snprintf(children, sizeof(children),
             "[{\"type\":\"header\",\"title\":\"%s\"},{\"type\":\"popup\",\"message\":\"%s\"}]", title, safe_msg);
    if (s_state == BLE_PAIR_IDLE) {
        hal_screen_display(BLE_PAIR_SCREEN_ID, children, full_refresh);
    } else {
        hal_screen_update(children, full_refresh);
    }
}

void ble_pairing_start(void)
{
    if (s_state != BLE_PAIR_IDLE) return;
    hal_ble_keyboard_scan_start(BLE_PAIR_SCAN_MS);
    s_state = BLE_PAIR_SCANNING;
    show_message("Pair BLE Keyboard", "Scanning for BLE keyboards...", true);
}

bool ble_pairing_active(void)
{
    return s_state != BLE_PAIR_IDLE;
}

void ble_pairing_cancel(void)
{
    if (s_state == BLE_PAIR_SCANNING) hal_ble_keyboard_scan_stop();
    if (s_state == BLE_PAIR_CONNECTING) hal_ble_keyboard_disconnect();
    s_state = BLE_PAIR_IDLE;
}

static void show_results(void)
{
    static char children[1024];
    static char item[160];
    static char items_buf[700];

    int count = hal_ble_keyboard_device_count();
    items_buf[0] = '\0';
    size_t items_len = 0;
    int shown = 0;

    for (int i = 0; i < count && shown < BLE_PAIR_MAX_DEVICES; i++) {
        char addr[18], name[32], safe_name[64];
        int rssi = 0;
        bool is_hid = false;
        if (!hal_ble_keyboard_device_at(i, addr, sizeof(addr), name, sizeof(name), &rssi, &is_hid)) continue;
        if (!is_hid) continue; /* only offer devices that advertise the HID service */
        json_escape_into(name, safe_name, sizeof(safe_name));
        int n = snprintf(item, sizeof(item), "%s{\"label\":\"%s\",\"value\":\"%d dBm\",\"actionValue\":%d}",
                          shown > 0 ? "," : "", safe_name, rssi, i);
        if (n < 0 || items_len + (size_t)n >= sizeof(items_buf)) break;
        memcpy(items_buf + items_len, item, (size_t)n);
        items_len += (size_t)n;
        items_buf[items_len] = '\0';
        shown++;
    }

    if (shown == 0) {
        s_message_until_us = esp_timer_get_time() + BLE_PAIR_MESSAGE_HOLD_US;
        s_state = BLE_PAIR_MESSAGE;
        show_message("Pair BLE Keyboard", "No BLE keyboards found nearby.", false);
        return;
    }

    snprintf(children, sizeof(children),
             "[{\"type\":\"header\",\"title\":\"Pair BLE Keyboard\"},"
             "{\"type\":\"list\",\"action\":\"ble_select\",\"items\":[%s]},"
             "{\"type\":\"footer\",\"buttons\":[{\"label\":\"Cancel\",\"action\":\"ble_cancel\"}]}]",
             items_buf);
    hal_screen_update(children, false);
    s_state = BLE_PAIR_SHOWING_RESULTS;
}

void ble_pairing_tick(void)
{
    switch (s_state) {
    case BLE_PAIR_IDLE:
        return;

    case BLE_PAIR_SCANNING:
        if (!hal_ble_keyboard_scanning()) show_results();
        return;

    case BLE_PAIR_SHOWING_RESULTS:
        return; /* waiting on ble_pairing_handle_action() */

    case BLE_PAIR_CONNECTING:
        if (hal_ble_keyboard_connected()) {
            char msg[64];
            snprintf(msg, sizeof(msg), "Paired with %s", hal_ble_keyboard_connected_name());
            s_message_until_us = esp_timer_get_time() + BLE_PAIR_MESSAGE_HOLD_US;
            s_state = BLE_PAIR_MESSAGE;
            show_message("Pair BLE Keyboard", msg, false);
        } else if (!hal_ble_keyboard_connecting()) {
            s_message_until_us = esp_timer_get_time() + BLE_PAIR_MESSAGE_HOLD_US;
            s_state = BLE_PAIR_MESSAGE;
            show_message("Pair BLE Keyboard", "Connection failed.", false);
        }
        return;

    case BLE_PAIR_MESSAGE:
        if (esp_timer_get_time() >= s_message_until_us) {
            s_state = BLE_PAIR_IDLE;
            hal_screen_close();
        }
        return;
    }
}

bool ble_pairing_handle_action(const char *screen_id, const char *action_name, int value)
{
    if (s_state != BLE_PAIR_SHOWING_RESULTS) return false;
    if (!screen_id || strcmp(screen_id, BLE_PAIR_SCREEN_ID) != 0) return false;

    if (strcmp(action_name, "ble_cancel") == 0) {
        s_state = BLE_PAIR_IDLE;
        hal_screen_close();
        return true;
    }
    if (strcmp(action_name, "ble_select") == 0) {
        char addr[18], name[32];
        int rssi = 0;
        bool is_hid = false;
        if (!hal_ble_keyboard_device_at(value, addr, sizeof(addr), name, sizeof(name), &rssi, &is_hid)) {
            return true; /* stale selection (device list changed) — swallow it */
        }
        strncpy(s_connecting_addr, addr, sizeof(s_connecting_addr) - 1);
        s_connecting_addr[sizeof(s_connecting_addr) - 1] = '\0';
        hal_ble_keyboard_connect(s_connecting_addr);
        s_state = BLE_PAIR_CONNECTING;
        show_message("Pair BLE Keyboard", "Connecting...", false);
        return true;
    }
    return false;
}
