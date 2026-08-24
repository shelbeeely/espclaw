/*
 * ESPClaw - components/xteink_x4/src/eink_bridge.cpp
 *
 * C++ bridge between ESPClaw's plain-C main component and the FreeInk SDK
 * (github.com/Free-Ink/freeink-sdk, vendored as a git submodule under
 * third_party/freeink-sdk). Implements the C APIs declared in
 * include/hal_eink.h (display/battery bring-up, the header+body convenience
 * path) and include/hal_screen.h (FreeInkUI/FreeInkApp-driven screen
 * composition — the actual JSON-schema interpretation lives in
 * screen_json.cpp; this file just owns the FreeInkApp/DisplayTarget
 * instance and wires its screens/input/present together). See those
 * headers for the calling contract.
 *
 * Pin assignments come from FreeInk's own BoardConfig::ACTIVE (the XTEINK_X4
 * profile, selected at compile time via -DFREEINK_DEVICE_X4=1): SSD1677
 * display on SCLK8/MOSI10/CS21/DC4/RST5/BUSY6, ADC resistor-ladder buttons
 * on ADC pins 1/2, battery ADC on pin 0. This file never hardcodes a pin
 * number itself.
 *
 * IMPORTANT: this file must never call Serial.begin() or otherwise touch
 * the USB-Serial-JTAG peripheral — ESPClaw's own serial channel
 * (channel_serial.c) owns that peripheral via usb_serial_jtag_driver_install().
 * initArduino() itself does not touch it (that only happens in Arduino's own
 * app_main(), which this project disables via CONFIG_AUTOSTART_ARDUINO=n).
 *
 * ORIENTATION: the X4's SSD1677 panel is native 800x480 landscape.
 * FreeInkUI's DisplayTarget auto-picks Orientation::Portrait whenever
 * panelWidth > panelHeight (see FreeInkUIDisplayTarget.h's 4-arg
 * constructor) — that would silently rotate every logical coordinate 90°
 * before it reaches physical pixels. This bridge always uses the 5-arg
 * constructor with Orientation::LandscapeCounterClockwise explicitly, which
 * DisplayTarget::plot() documents as the identity mapping (px=x, py=y) —
 * logical (x,y) in hal_screen.h's API is physical (x,y) on the panel, full
 * stop. Get this wrong and everything drawn appears rotated on real
 * hardware; it's the one orientation value that keeps it un-rotated.
 *
 * FreeInkApp::on() ACTION DISPATCH: not used at all. FreeInkApp::render()
 * returns the fired ActionEvent directly (FreeInkApp.h), which is simpler
 * for screen_json.cpp's purposes than registering a handler per action —
 * hal_screen_tick() below just inspects render()'s return value each tick.
 * UP/DOWN (focus movement) never produces an ActionEvent at all —
 * InteractionBuffer::routeAgainst() (FreeInkUICore.h) calls moveFocus()
 * silently and falls through — so list/menu navigation costs nothing over
 * the wire; only a CONFIRM/footer-button selection reaches this file's
 * ActionEvent check. No v1 component (see screen_json.cpp) registers
 * InputBack, so BACK on a JSON-composed screen is checked directly against
 * the InputSnapshot here too, same as the CONFIRM/BACK global hotkeys on
 * the plain message view.
 */
#include "hal_eink.h"
#include "hal_screen.h"

#include <Arduino.h>
#include <BoardConfig.h>
#include <FreeInkDisplay.h>
#include <EInkDisplay.h> /* pulls in freeink::ui::present()/presentAsync() */
#include <InputManager.h>
#include <BatteryMonitor.h>
#include <XteinkDetect.h>

#include <FreeInkUI.h>
#include <FreeInkApp.h>
#include <FreeInkUIDisplayTarget.h>
#include <FreeInkUIInputManager.h>

#include "eink_app_types.h"
#include "screen_json.h"

#include <cstring>
#include <cstdint>

namespace {

using freeink::ui::Orientation;
using freeink::ui::RefreshHint;
using espclaw::App;
using espclaw::ScreenT;

freeink::FreeInkDisplay *s_display = nullptr;
InputManager *s_input = nullptr;
BatteryMonitor *s_battery = nullptr;
bool s_ready = false;

freeink::ui::DisplayTarget *s_draw = nullptr;
App *s_app = nullptr;

/* The plain agent-reply view (hal_eink_show()'s header+body convenience
 * path, used by channel_eink.c's eink_post()) — a separate, simpler
 * ScreenFn from the JSON-composed one in screen_json.cpp, since a chat
 * reply needs much more text headroom than any one screen component. */
constexpr size_t kMessageBodyMaxLen = 1024;
char s_message_header[EINK_SCREEN_HEADER_MAX_LEN] = {0};
char s_message_body[kMessageBodyMaxLen] = {0};
bool s_message_has_header = false;
bool s_message_has_body = false;

void message_screen_fn(ScreenT &screen, void *user)
{
    (void)user;
    if (s_message_has_header) screen.header(s_message_header);
    if (s_message_has_body) {
        freeink::ui::TextAreaProps props{};
        props.text = s_message_body;
        props.showCaret = false;
        screen.textArea(props);
    }
}

} /* namespace */

/* Implemented in main/channel/channel_eink.c (plain C) — both post inbound
 * messages via message_bus_post_inbound()/s_bus, both C-only concepts, so
 * kept out of this C++ TU. eink_on_screen_action() carries a fired
 * display_screen/update_screen action back to the agent as a chat message
 * (screen_json.h's action-name resolution is what makes `action_name`
 * meaningful rather than just a numeric id). */
extern "C" void eink_on_confirm(void);
extern "C" void eink_on_screen_action(const char *screen_id, const char *action_name, int value);

/* Implemented in main/channel/ble_pairing.c (plain C) — a device-local
 * (no agent tool) BLE-keyboard pairing UI shown through the same
 * hal_screen_display()/update() machinery display_screen uses. Kept out
 * of this C++ TU for the same reason as the two functions above: it's
 * orchestration, not FreeInkApp/DisplayTarget plumbing. */
extern "C" void ble_pairing_start(void);
extern "C" bool ble_pairing_active(void);
extern "C" void ble_pairing_cancel(void);

extern "C" void espclaw_arduino_bootstrap(void)
{
    initArduino();
}

extern "C" bool hal_eink_init(void)
{
    if (s_ready) return true;

    /* Newer X4 production batches ship a UC8179 controller instead of the
     * original SSD1677; probe and promote BoardConfig::ACTIVE before
     * FreeInkDisplay::begin() picks a driver (see XteinkDetect.h). */
    freeink::applyXteinkDisplayController();

    const auto &pins = BoardConfig::ACTIVE.display;
    s_display = new freeink::FreeInkDisplay(pins.sclk, pins.mosi, pins.cs, pins.dc, pins.rst, pins.busy);
    s_display->begin();
    if (!s_display->framebufferReady()) {
        return false;
    }

    s_input = new InputManager();
    s_input->begin();

    s_battery = new BatteryMonitor();

    /* LandscapeCounterClockwise = identity mapping on this native-landscape
     * panel — see this file's top-of-file doc comment. */
    s_draw = new freeink::ui::DisplayTarget(s_display->getFrameBuffer(), s_display->getDisplayWidth(),
                                             s_display->getDisplayHeight(), s_display->getDisplayWidthBytes(),
                                             Orientation::LandscapeCounterClockwise);
    s_app = new App(*s_draw, s_draw->deviceContext(), /*assets=*/nullptr);
    s_app->setScreen(message_screen_fn, nullptr, RefreshHint::Full);

    s_ready = true;
    return true;
}

extern "C" void hal_eink_show(const char *header, const char *body, bool full_refresh)
{
    if (!s_ready || !s_app) return;

    s_message_has_header = header && header[0];
    if (s_message_has_header) {
        strncpy(s_message_header, header, sizeof(s_message_header) - 1);
        s_message_header[sizeof(s_message_header) - 1] = '\0';
    }
    s_message_has_body = body && body[0];
    if (s_message_has_body) {
        strncpy(s_message_body, body, sizeof(s_message_body) - 1);
        s_message_body[sizeof(s_message_body) - 1] = '\0';
    }

    espclaw::screen_json_clear();
    s_app->setScreen(message_screen_fn, nullptr, full_refresh ? RefreshHint::Full : RefreshHint::Fast);
}

extern "C" void hal_eink_sleep(void)
{
    if (!s_ready || !s_display) return;
    s_display->deepSleep();
}

extern "C" int hal_eink_battery_percent(void)
{
    if (!s_ready || !s_battery) return -1;
    return (int)s_battery->readPercentage();
}

extern "C" bool hal_eink_is_charging(void)
{
    if (!s_ready || !s_battery) return false;
    return s_battery->isCharging();
}

/* =========================================================================
 * hal_screen.h
 * ========================================================================= */

extern "C" bool hal_screen_display(const char *screen_id, const char *children_json, bool full_refresh)
{
    if (!s_ready || !s_app) return false;
    if (!espclaw::screen_json_apply(screen_id, children_json, /*is_update=*/false)) return false;
    /* setScreen(), not invalidate(): this is a navigation (may be coming
     * from the plain message view, or from a different JSON screen), and
     * should reset focus like any fresh screen — see FreeInkApp::setScreen()
     * (FreeInkApp.h). */
    s_app->setScreen(espclaw::screen_json_render, nullptr, full_refresh ? RefreshHint::Full : RefreshHint::Fast);
    return true;
}

extern "C" bool hal_screen_update(const char *children_json, bool full_refresh)
{
    if (!s_ready || !s_app) return false;
    if (!espclaw::screen_json_apply(nullptr, children_json, /*is_update=*/true)) return false;
    /* The same ScreenFn is already active (screen_json_apply() requires a
     * JSON screen to already be active for is_update=true) — invalidate(),
     * not setScreen(), so an in-place content refresh doesn't reset
     * whatever the user currently has focused. */
    s_app->invalidate(full_refresh ? RefreshHint::Full : RefreshHint::Fast);
    return true;
}

extern "C" void hal_screen_close(void)
{
    if (!s_ready || !s_app) return;
    ble_pairing_cancel();
    espclaw::screen_json_clear();
    s_app->setScreen(message_screen_fn, nullptr, RefreshHint::Fast);
}

extern "C" void hal_screen_tick(void)
{
    if (!s_ready || !s_app || !s_input || !s_display) return;

    s_input->update();
    freeink::ui::InputSnapshot input = freeink::ui::snapshotFrom(*s_input);

    /* BLE-keyboard pairing entry gesture: hold BACK+CONFIRM together on
     * the plain view (not while already navigating some other JSON-
     * composed screen — see this file's top comment on ble_pairing.c's
     * design). Level-checked (isPressed), not edge-checked like
     * InputSnapshot's fields, since "held together" needs both buttons
     * down at once, not a same-tick press edge on both. s_gestureArmed
     * debounces so this fires once per hold, not every tick while held. */
    static bool s_gestureArmed = true;
    const bool backHeld = s_input->isPressed(InputManager::BTN_BACK);
    const bool confirmHeld = s_input->isPressed(InputManager::BTN_CONFIRM);
    const bool comboHeld = backHeld && confirmHeld;
    if (comboHeld) {
        if (s_gestureArmed && !espclaw::screen_json_active()) {
            ble_pairing_start();
        }
        s_gestureArmed = false;
    } else {
        s_gestureArmed = true;
    }

    if (espclaw::screen_json_active()) {
        /* No v1 component registers InputBack (see screen_json.cpp), so a
         * BACK press never reaches render()'s ActionEvent on a JSON screen
         * — check it directly, same as the plain view's global hotkeys.
         * Also covers cancelling BLE pairing (hal_screen_close() resets
         * ble_pairing's own state via ble_pairing_cancel() above). */
        if (input.back && !comboHeld) hal_screen_close();
    } else if (!comboHeld) {
        /* Suppressed while the pairing combo is held — both buttons'
         * individual press edges would otherwise ALSO fire this same
         * tick (ask-for-status + sleep), stepping on the gesture. */
        if (input.confirm) eink_on_confirm();
        if (input.back) hal_eink_sleep();
    }

    freeink::ui::ActionEvent event = s_app->render(input);
    if (espclaw::screen_json_active() && event) {
        const char *name = espclaw::screen_json_action_name(event.action);
        if (name) eink_on_screen_action(espclaw::screen_json_id(), name, event.value);
    }

    freeink::ui::present(*s_display, s_app->lastRenderRefreshHint());
}
