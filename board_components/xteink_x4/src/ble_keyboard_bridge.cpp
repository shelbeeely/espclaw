/*
 * ESPClaw - components/xteink_x4/src/ble_keyboard_bridge.cpp
 * Thin C wrapper over FreeInk's BleKeyboardHost — see include/hal_ble_keyboard.h.
 */
#include "hal_ble_keyboard.h"
#include <BleKeyboardHost.h>
#include <cstring>

namespace {

/* Line accumulation — BleKeyboardHost delivers one KeyEvent per keystroke;
 * this is the only piece ESPClaw owns on top of the library. Static
 * storage, not per-call-stack: same discipline as the rest of this port. */
constexpr size_t kLineBufLen = 256;
char s_lineBuf[kLineBufLen];
size_t s_lineLen = 0;

} // namespace

extern "C" bool hal_ble_keyboard_init(void)
{
    return freeink::BleKeyboardHost::getInstance().begin("ESPClaw");
}

extern "C" void hal_ble_keyboard_scan_start(uint32_t ms)
{
    freeink::BleKeyboardHost::getInstance().startScan(ms);
}

extern "C" void hal_ble_keyboard_scan_stop(void)
{
    freeink::BleKeyboardHost::getInstance().stopScan();
}

extern "C" bool hal_ble_keyboard_scanning(void)
{
    return freeink::BleKeyboardHost::getInstance().isScanning();
}

extern "C" int hal_ble_keyboard_device_count(void)
{
    return freeink::BleKeyboardHost::getInstance().deviceCount();
}

extern "C" bool hal_ble_keyboard_device_at(int index, char *addr_out, size_t addr_sz, char *name_out, size_t name_sz,
                                            int *rssi_out, bool *is_hid_out)
{
    auto &host = freeink::BleKeyboardHost::getInstance();
    if (index < 0 || index >= host.deviceCount()) return false;
    const freeink::DiscoveredDevice &d = host.device(static_cast<uint8_t>(index));
    if (addr_out) {
        strncpy(addr_out, d.addr, addr_sz - 1);
        addr_out[addr_sz - 1] = '\0';
    }
    if (name_out) {
        strncpy(name_out, d.hasName ? d.name : d.addr, name_sz - 1);
        name_out[name_sz - 1] = '\0';
    }
    if (rssi_out) *rssi_out = d.rssi;
    if (is_hid_out) *is_hid_out = d.hid;
    return true;
}

extern "C" bool hal_ble_keyboard_connect(const char *addr)
{
    return freeink::BleKeyboardHost::getInstance().connect(addr);
}

extern "C" void hal_ble_keyboard_disconnect(void)
{
    freeink::BleKeyboardHost::getInstance().disconnect();
}

extern "C" bool hal_ble_keyboard_connected(void)
{
    return freeink::BleKeyboardHost::getInstance().isConnected();
}

extern "C" bool hal_ble_keyboard_connecting(void)
{
    return freeink::BleKeyboardHost::getInstance().isConnecting();
}

extern "C" const char *hal_ble_keyboard_connected_name(void)
{
    return freeink::BleKeyboardHost::getInstance().connectedName();
}

extern "C" bool hal_ble_keyboard_poll(char *line_out, size_t line_sz)
{
    auto &host = freeink::BleKeyboardHost::getInstance();
    host.poll();

    freeink::KeyEvent ev;
    while (host.popKey(ev)) {
        if (ev.special == freeink::SpecialKey::Enter) {
            if (s_lineLen == 0) continue; /* ignore a bare Enter on an empty line */
            s_lineBuf[s_lineLen] = '\0';
            if (line_out && line_sz > 0) {
                strncpy(line_out, s_lineBuf, line_sz - 1);
                line_out[line_sz - 1] = '\0';
            }
            s_lineLen = 0;
            return true;
        }
        if (ev.special == freeink::SpecialKey::Backspace) {
            if (s_lineLen > 0) s_lineLen--;
            continue;
        }
        /* Other specials (Tab/Escape/Delete/arrows/Home/End/PageUp/PageDown)
         * don't map onto a single-line chat composer — ignored, matching
         * how a plain text input field on any chat client would treat
         * them. */
        if (ev.ch != 0 && s_lineLen < kLineBufLen - 1) {
            s_lineBuf[s_lineLen++] = ev.ch;
        }
    }
    return false;
}
