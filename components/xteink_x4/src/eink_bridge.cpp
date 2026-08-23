/*
 * ESPClaw - components/xteink_x4/src/eink_bridge.cpp
 *
 * C++ bridge between ESPClaw's plain-C main component and the FreeInk SDK
 * (github.com/Free-Ink/freeink-sdk, vendored as a git submodule under
 * third_party/freeink-sdk). Implements the C APIs declared in
 * include/hal_eink.h (display/battery bring-up, the header+body convenience
 * path) and include/hal_screen.h (FreeInkUI/FreeInkApp-driven screen
 * composition). See those headers for the calling contract.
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
 * FreeInkApp::on() ACTION DISPATCH: a screen built purely from raw
 * DrawTarget primitives (fill/stroke/line/text/bitmap via screen.target())
 * never calls Frame::hit(), so it registers zero interactions.
 * InteractionBuffer::routeAgainst() only dispatches CONFIRM to a *focused*
 * interaction and BACK to any interaction accepting InputBack — with none
 * registered, neither ever reaches an on() handler no matter what's drawn.
 * So the two global hotkeys (CONFIRM = ask for status, BACK = sleep) are
 * checked directly against the InputSnapshot in hal_screen_tick(), not
 * routed through FreeInkApp::on(). FreeInkApp still owns screen
 * transitions/redraw (setScreen/render/invalidate) and on() stays wired up
 * for any future screen that adds a real interactive component.
 */
#include "hal_eink.h"
#include "hal_screen.h"
#include "hal_sd.h"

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
#include <Icon.h>
#include <FreeInkUIIcon.h>
#include "icons_gen.h"

#include <cstring>
#include <cstdint>

namespace {

using freeink::ui::BitmapFormat;
using freeink::ui::BitmapMode;
using freeink::ui::BitmapRef;
using freeink::ui::Color;
using freeink::ui::DeviceContext;
using freeink::ui::Orientation;
using freeink::ui::Paint;
using freeink::ui::Point;
using freeink::ui::Rect;
using freeink::ui::RefreshHint;
using freeink::ui::TextStyle;

constexpr size_t kMaxInteractions = 8;
constexpr size_t kMaxHandlers = 2;
using App = freeink::ui::FreeInkApp<kMaxInteractions, kMaxHandlers>;
using ScreenT = App::ScreenType;

freeink::FreeInkDisplay *s_display = nullptr;
InputManager *s_input = nullptr;
BatteryMonitor *s_battery = nullptr;
bool s_ready = false;

freeink::ui::DisplayTarget *s_draw = nullptr;
App *s_app = nullptr;

/* ------------------------------------------------------------------------
 * Screen spec — the mutable `void*` context every render reads. See
 * hal_screen.h's doc comment for the model.
 * ------------------------------------------------------------------------ */

enum elem_type_t { ELEM_TEXT, ELEM_RECT, ELEM_LINE, ELEM_IMAGE, ELEM_ICON };

struct screen_elem_t {
    elem_type_t type;
    int16_t x, y, w, h; /* LINE reuses (x,y)/(w,h) as endpoint 0 / endpoint 1.
                          * ICON reuses w as the requested size (icons are
                          * square; h is unused). */
    bool filled;
    bool bold;
    char text[EINK_SCREEN_TEXT_MAX_LEN]; /* TEXT content, IMAGE's SD path, or ICON's name */
};

/* Fixed, compiled-in icon set — generated once offline from real Lucide
 * SVGs (icons_gen.h), no on-device SVG rendering. Table built once from
 * that generated data so hal_screen_add_icon()/draw_elements() can look
 * icons up by (name, size) in O(n) over a small, fixed n. */
struct icon_entry_t {
    const char *name;
    uint8_t size;
    const freeink::Icon *icon;
};

static const icon_entry_t kIconTable[] = {
    {"battery", 16, &icon_battery_16},
    {"battery", 24, &icon_battery_24},
    {"battery_charging", 16, &icon_battery_charging_16},
    {"battery_charging", 24, &icon_battery_charging_24},
    {"wifi", 16, &icon_wifi_16},
    {"wifi", 24, &icon_wifi_24},
    {"wifi_off", 16, &icon_wifi_off_16},
    {"wifi_off", 24, &icon_wifi_off_24},
    {"bell", 16, &icon_bell_16},
    {"bell", 24, &icon_bell_24},
    {"bell_off", 16, &icon_bell_off_16},
    {"bell_off", 24, &icon_bell_off_24},
    {"check", 16, &icon_check_16},
    {"check", 24, &icon_check_24},
    {"close", 16, &icon_close_16},
    {"close", 24, &icon_close_24},
    {"chevron_left", 16, &icon_chevron_left_16},
    {"chevron_left", 24, &icon_chevron_left_24},
    {"chevron_right", 16, &icon_chevron_right_16},
    {"chevron_right", 24, &icon_chevron_right_24},
    {"chevron_up", 16, &icon_chevron_up_16},
    {"chevron_up", 24, &icon_chevron_up_24},
    {"chevron_down", 16, &icon_chevron_down_16},
    {"chevron_down", 24, &icon_chevron_down_24},
    {"settings", 16, &icon_settings_16},
    {"settings", 24, &icon_settings_24},
    {"book", 16, &icon_book_16},
    {"book", 24, &icon_book_24},
    {"book_open", 16, &icon_book_open_16},
    {"book_open", 24, &icon_book_open_24},
    {"clock", 16, &icon_clock_16},
    {"clock", 24, &icon_clock_24},
    {"message", 16, &icon_message_16},
    {"message", 24, &icon_message_24},
    {"mail", 16, &icon_mail_16},
    {"mail", 24, &icon_mail_24},
    {"sun", 16, &icon_sun_16},
    {"sun", 24, &icon_sun_24},
    {"moon", 16, &icon_moon_16},
    {"moon", 24, &icon_moon_24},
    {"sd", 16, &icon_sd_16},
    {"sd", 24, &icon_sd_24},
    {"image", 16, &icon_image_16},
    {"image", 24, &icon_image_24},
    {"alert", 16, &icon_alert_16},
    {"alert", 24, &icon_alert_24},
    {"success", 16, &icon_success_16},
    {"success", 24, &icon_success_24},
    {"warning", 16, &icon_warning_16},
    {"warning", 24, &icon_warning_24},
    {"info", 16, &icon_info_16},
    {"info", 24, &icon_info_24},
    {"thermometer", 16, &icon_thermometer_16},
    {"thermometer", 24, &icon_thermometer_24},
    {"signal", 16, &icon_signal_16},
    {"signal", 24, &icon_signal_24},
};
constexpr size_t kIconTableLen = sizeof(kIconTable) / sizeof(kIconTable[0]);

const freeink::Icon *find_icon(const char *name, uint8_t size)
{
    if (!name) return nullptr;
    for (size_t i = 0; i < kIconTableLen; i++) {
        if (kIconTable[i].size == size && strcmp(kIconTable[i].name, name) == 0) {
            return kIconTable[i].icon;
        }
    }
    return nullptr;
}

struct screen_spec_t {
    bool has_header = false;
    char header[EINK_SCREEN_HEADER_MAX_LEN] = {0};
    int count = 0;
    screen_elem_t elements[EINK_SCREEN_MAX_ELEMENTS];
};

screen_spec_t s_pending_spec;
screen_spec_t s_active_spec;

/* Separate, simpler spec for hal_eink_show()'s header+body convenience path
 * (used by channel_eink.c's eink_post()) — kept out of the generic element
 * array so the body isn't capped at EINK_SCREEN_TEXT_MAX_LEN; a chat reply
 * needs much more headroom than a short drawing-element label. */
constexpr size_t kMessageBodyMaxLen = 1024;
char s_message_header[EINK_SCREEN_HEADER_MAX_LEN] = {0};
char s_message_body[kMessageBodyMaxLen] = {0};
bool s_message_has_header = false;
bool s_message_has_body = false;

/* Shared scratch buffer for one IMAGE element's decoded pixels at a time —
 * re-read from SD at render time rather than cached per-element, so up to
 * EINK_SCREEN_MAX_ELEMENTS images cost one buffer, not N. Format: u16
 * width, u16 height (LE), then packed BW1 rows (row-major, MSB-first, set
 * bit = ink/black) — see hal_screen.h. */
uint8_t s_image_buf[EINK_IMAGE_MAX_BYTES];

bool load_image_header(const char *path, uint16_t *w, uint16_t *h)
{
    /* hal_sd_read_file() NUL-terminates at buf[bytes_read], so the buffer
     * must be at least one byte larger than the 4 header bytes we want. */
    uint8_t hdr[5];
    int n = hal_sd_read_file(path, reinterpret_cast<char *>(hdr), sizeof(hdr));
    if (n < 4) return false;
    *w = (uint16_t)(hdr[0] | (hdr[1] << 8));
    *h = (uint16_t)(hdr[2] | (hdr[3] << 8));
    return true;
}

/* Reads the full image at render time. Returns a pointer into s_image_buf
 * at the pixel data (past the 4-byte header), or nullptr on failure. */
const uint8_t *load_image_pixels(const char *path, uint16_t expect_w, uint16_t expect_h)
{
    int n = hal_sd_read_file(path, reinterpret_cast<char *>(s_image_buf), sizeof(s_image_buf));
    if (n < 4) return nullptr;
    uint16_t w = (uint16_t)(s_image_buf[0] | (s_image_buf[1] << 8));
    uint16_t h = (uint16_t)(s_image_buf[2] | (s_image_buf[3] << 8));
    if (w != expect_w || h != expect_h) return nullptr;
    size_t row_bytes = (size_t)(w + 7) / 8;
    size_t need = 4 + row_bytes * h;
    if (need > (size_t)n) return nullptr;
    return s_image_buf + 4;
}

void draw_elements(ScreenT &screen, const screen_spec_t &spec)
{
    if (spec.has_header) screen.header(spec.header);

    for (int i = 0; i < spec.count; i++) {
        const screen_elem_t &e = spec.elements[i];
        Rect r{e.x, e.y, e.w, e.h};
        switch (e.type) {
        case ELEM_TEXT: {
            TextStyle style{};
            style.bold = e.bold;
            style.maxLines = 24;
            screen.target().text(r, e.text, style);
            break;
        }
        case ELEM_RECT:
            if (e.filled) {
                screen.target().fill(r, Paint::solid(Color::Black));
            } else {
                screen.target().stroke(r, Paint::solid(Color::Black), 1);
            }
            break;
        case ELEM_LINE:
            screen.target().line(Point{e.x, e.y}, Point{e.w, e.h}, 1, Paint::solid(Color::Black));
            break;
        case ELEM_IMAGE: {
            uint16_t iw = 0, ih = 0;
            if (!load_image_header(e.text, &iw, &ih)) break;
            const uint8_t *pixels = load_image_pixels(e.text, iw, ih);
            if (!pixels) break;
            BitmapRef bmp{pixels, iw, ih, BitmapFormat::BW1, /*progmem=*/false};
            Rect ir{e.x, e.y, (int16_t)(e.w > 0 ? e.w : iw), (int16_t)(e.h > 0 ? e.h : ih)};
            screen.target().bitmap(ir, bmp, BitmapMode::Contain);
            break;
        }
        case ELEM_ICON: {
            const freeink::Icon *icon = find_icon(e.text, (uint8_t)e.w);
            if (!icon) break;
            Rect ir{e.x, e.y, e.w, e.w};
            screen.target().bitmap(ir, freeink::ui::bitmapFromIcon(*icon), BitmapMode::Center);
            break;
        }
        }
    }
}

void agent_screen_fn(ScreenT &screen, void *user)
{
    auto *spec = static_cast<screen_spec_t *>(user);
    draw_elements(screen, *spec);
}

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

bool spec_in_bounds(int16_t x, int16_t y, int16_t w, int16_t h)
{
    if (!s_draw) return false;
    DeviceContext dc = s_draw->deviceContext();
    if (w <= 0 || h <= 0) return false;
    if (x < 0 || y < 0) return false;
    if (x + w > dc.width || y + h > dc.height) return false;
    return true;
}

} /* namespace */

/* Implemented in main/channel/channel_eink.c (plain C) — posts the
 * status-query inbound message. Kept out of this C++ TU since it touches
 * message_bus_post_inbound()/s_bus, both C-only concepts. */
extern "C" void eink_on_confirm(void);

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

extern "C" void hal_screen_begin(const char *header)
{
    s_pending_spec = screen_spec_t{};
    if (header && header[0]) {
        strncpy(s_pending_spec.header, header, sizeof(s_pending_spec.header) - 1);
        s_pending_spec.header[sizeof(s_pending_spec.header) - 1] = '\0';
        s_pending_spec.has_header = true;
    }
}

extern "C" bool hal_screen_add_text(int16_t x, int16_t y, int16_t w, int16_t h, bool bold, const char *text)
{
    if (!text || !spec_in_bounds(x, y, w, h)) return false;
    if (s_pending_spec.count >= EINK_SCREEN_MAX_ELEMENTS) return false;

    screen_elem_t &e = s_pending_spec.elements[s_pending_spec.count];
    e.type = ELEM_TEXT;
    e.x = x; e.y = y; e.w = w; e.h = h;
    e.bold = bold;
    e.filled = false;
    strncpy(e.text, text, sizeof(e.text) - 1);
    e.text[sizeof(e.text) - 1] = '\0';
    s_pending_spec.count++;
    return true;
}

extern "C" bool hal_screen_add_rect(int16_t x, int16_t y, int16_t w, int16_t h, bool filled)
{
    if (!spec_in_bounds(x, y, w, h)) return false;
    if (s_pending_spec.count >= EINK_SCREEN_MAX_ELEMENTS) return false;

    screen_elem_t &e = s_pending_spec.elements[s_pending_spec.count];
    e.type = ELEM_RECT;
    e.x = x; e.y = y; e.w = w; e.h = h;
    e.filled = filled;
    e.bold = false;
    e.text[0] = '\0';
    s_pending_spec.count++;
    return true;
}

extern "C" bool hal_screen_add_line(int16_t x0, int16_t y0, int16_t x1, int16_t y1)
{
    if (!s_draw) return false;
    DeviceContext dc = s_draw->deviceContext();
    if (x0 < 0 || y0 < 0 || x1 < 0 || y1 < 0) return false;
    if (x0 >= dc.width || x1 >= dc.width || y0 >= dc.height || y1 >= dc.height) return false;
    if (s_pending_spec.count >= EINK_SCREEN_MAX_ELEMENTS) return false;

    screen_elem_t &e = s_pending_spec.elements[s_pending_spec.count];
    e.type = ELEM_LINE;
    e.x = x0; e.y = y0; e.w = x1; e.h = y1;
    e.filled = false;
    e.bold = false;
    e.text[0] = '\0';
    s_pending_spec.count++;
    return true;
}

extern "C" bool hal_screen_add_image(int16_t x, int16_t y, const char *path)
{
    if (!path || !path[0] || !s_draw) return false;
    if (s_pending_spec.count >= EINK_SCREEN_MAX_ELEMENTS) return false;

    uint16_t w = 0, h = 0;
    if (!load_image_header(path, &w, &h)) return false;
    size_t row_bytes = (size_t)(w + 7) / 8;
    size_t need = 4 + row_bytes * (size_t)h;
    if (need > sizeof(s_image_buf)) return false;
    if (!spec_in_bounds(x, y, (int16_t)w, (int16_t)h)) return false;

    screen_elem_t &e = s_pending_spec.elements[s_pending_spec.count];
    e.type = ELEM_IMAGE;
    e.x = x; e.y = y; e.w = (int16_t)w; e.h = (int16_t)h;
    e.filled = false;
    e.bold = false;
    strncpy(e.text, path, sizeof(e.text) - 1);
    e.text[sizeof(e.text) - 1] = '\0';
    s_pending_spec.count++;
    return true;
}

extern "C" bool hal_screen_add_icon(int16_t x, int16_t y, uint8_t size, const char *name)
{
    if (!find_icon(name, size)) return false;
    if (!spec_in_bounds(x, y, (int16_t)size, (int16_t)size)) return false;
    if (s_pending_spec.count >= EINK_SCREEN_MAX_ELEMENTS) return false;

    screen_elem_t &e = s_pending_spec.elements[s_pending_spec.count];
    e.type = ELEM_ICON;
    e.x = x; e.y = y; e.w = (int16_t)size; e.h = 0;
    e.filled = false;
    e.bold = false;
    strncpy(e.text, name, sizeof(e.text) - 1);
    e.text[sizeof(e.text) - 1] = '\0';
    s_pending_spec.count++;
    return true;
}

extern "C" void hal_screen_commit(bool full_refresh)
{
    if (!s_ready || !s_app) return;

    /* Whole-struct copy (~1.4KB): cheap, and keeps the render task from
     * ever reading a spec hal_screen_add_*() is mid-building. setScreen()
     * (not a plain invalidate()) because the active screen may currently
     * be message_screen_fn (hal_eink_show's convenience path) — switching
     * ScreenFn is exactly what setScreen() is for. */
    s_active_spec = s_pending_spec;
    s_app->setScreen(agent_screen_fn, &s_active_spec,
                      full_refresh ? RefreshHint::Full : RefreshHint::Fast);
}

extern "C" void hal_screen_tick(void)
{
    if (!s_ready || !s_app || !s_input || !s_display) return;

    s_input->update();
    freeink::ui::InputSnapshot input = freeink::ui::snapshotFrom(*s_input);

    /* Global hotkeys — see this file's top-of-file doc comment for why
     * these bypass FreeInkApp::on() dispatch. */
    if (input.confirm) eink_on_confirm();
    if (input.back) hal_eink_sleep();

    s_app->render(input);
    freeink::ui::present(*s_display, s_app->lastRenderRefreshHint());
}
