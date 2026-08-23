/*
 * ESPClaw - components/xteink_x4/src/eink_bridge.cpp
 *
 * C++ bridge between ESPClaw's plain-C main component and the FreeInk SDK
 * (github.com/Free-Ink/freeink-sdk, vendored as a git submodule under
 * third_party/freeink-sdk). Implements the C API declared in
 * include/hal_eink.h. See that header for the calling contract.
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
 */
#include "hal_eink.h"
#include "eink_font5x7.h"

#include <Arduino.h>
#include <BoardConfig.h>
#include <FreeInkDisplay.h>
#include <InputManager.h>
#include <BatteryMonitor.h>
#include <XteinkDetect.h>

#include <cstring>

namespace {

freeink::FreeInkDisplay *s_display = nullptr;
InputManager *s_input = nullptr;
BatteryMonitor *s_battery = nullptr;
bool s_ready = false;

/* Set/clear one pixel in a FreeInkDisplay-format 1bpp buffer: MSB-first,
 * 1 = white, 0 = black (see FreeInkDisplay::blitImage doc comment). */
inline void set_pixel(uint8_t *fb, uint16_t widthBytes, uint16_t width, uint16_t height, int x, int y, bool black)
{
    if (x < 0 || y < 0 || x >= (int)width || y >= (int)height) return;
    uint32_t idx = (uint32_t)y * widthBytes + (uint32_t)(x / 8);
    uint8_t mask = (uint8_t)(0x80 >> (x % 8));
    if (black) {
        fb[idx] &= (uint8_t)~mask;
    } else {
        fb[idx] |= mask;
    }
}

void draw_char(uint8_t *fb, uint16_t widthBytes, uint16_t width, uint16_t height, int x, int y, char c, int scale)
{
    uint8_t rows[FONT5X7_HEIGHT];
    font5x7_glyph(c, rows);
    for (int r = 0; r < FONT5X7_HEIGHT; r++) {
        for (int col = 0; col < FONT5X7_WIDTH; col++) {
            bool on = (rows[r] >> (FONT5X7_WIDTH - 1 - col)) & 0x1;
            if (!on) continue;
            for (int sy = 0; sy < scale; sy++) {
                for (int sx = 0; sx < scale; sx++) {
                    set_pixel(fb, widthBytes, width, height, x + col * scale + sx, y + r * scale + sy, true);
                }
            }
        }
    }
}

/* Greedy word-wrap: draws `text` starting at (x,y), wrapping to fit
 * maxWidth, returns the y coordinate just below the last line drawn. */
int draw_wrapped(uint8_t *fb, uint16_t widthBytes, uint16_t width, uint16_t height, int x, int y, int maxWidth,
                  const char *text, int scale)
{
    const int charW = (FONT5X7_WIDTH + 1) * scale; /* +1 col spacing */
    const int lineH = (FONT5X7_HEIGHT + 3) * scale; /* +3 row spacing */
    const int maxCols = maxWidth / charW;
    if (maxCols <= 0 || !text) return y;

    int cx = x;
    int cy = y;
    size_t len = strlen(text);
    size_t i = 0;
    int col = 0;

    while (i < len) {
        if (cy + lineH > (int)height) break; /* out of vertical room */

        /* Find the next word (or single char if it's whitespace/oversized). */
        size_t wordStart = i;
        while (i < len && text[i] != ' ' && text[i] != '\n') i++;
        size_t wordLen = i - wordStart;

        if (text[wordStart] == '\n') {
            /* handled below when i==wordStart (wordLen==0) */
        }

        if (wordLen > 0) {
            if ((int)wordLen > maxCols) {
                /* Word too long for a whole line: hard-wrap it. */
                for (size_t k = 0; k < wordLen; k++) {
                    if (col >= maxCols) {
                        col = 0;
                        cx = x;
                        cy += lineH;
                        if (cy + lineH > (int)height) return cy;
                    }
                    draw_char(fb, widthBytes, width, height, cx, cy, text[wordStart + k], scale);
                    cx += charW;
                    col++;
                }
            } else {
                if (col + (int)wordLen > maxCols) {
                    col = 0;
                    cx = x;
                    cy += lineH;
                    if (cy + lineH > (int)height) return cy;
                }
                for (size_t k = 0; k < wordLen; k++) {
                    draw_char(fb, widthBytes, width, height, cx, cy, text[wordStart + k], scale);
                    cx += charW;
                    col++;
                }
            }
        }

        if (i < len && text[i] == '\n') {
            col = 0;
            cx = x;
            cy += lineH;
            i++;
            continue;
        }
        if (i < len && text[i] == ' ') {
            if (col + 1 > maxCols) {
                col = 0;
                cx = x;
                cy += lineH;
            } else {
                cx += charW;
                col++;
            }
            i++;
        }
    }
    return cy + lineH;
}

} /* namespace */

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

    s_ready = true;
    return true;
}

extern "C" void hal_eink_show(const char *header, const char *body, bool full_refresh)
{
    if (!s_ready || !s_display) return;

    uint16_t w = s_display->getDisplayWidth();
    uint16_t h = s_display->getDisplayHeight();
    uint16_t wb = s_display->getDisplayWidthBytes();
    uint8_t *fb = s_display->getFrameBuffer();
    if (!fb) return;

    const int margin = 12;
    s_display->clearScreen(0xFF);

    int y = margin;
    if (header && header[0]) {
        y = draw_wrapped(fb, wb, w, h, margin, y, w - 2 * margin, header, 4);
        y += 8;
        /* underline */
        for (int x = margin; x < w - margin; x++) set_pixel(fb, wb, w, h, x, y, true);
        y += 16;
    }
    if (body && body[0]) {
        draw_wrapped(fb, wb, w, h, margin, y, w - 2 * margin, body, 3);
    }

    s_display->displayBuffer(full_refresh ? freeink::FreeInkDisplay::FULL_REFRESH
                                           : freeink::FreeInkDisplay::FAST_REFRESH);
}

extern "C" void hal_eink_sleep(void)
{
    if (!s_ready || !s_display) return;
    s_display->deepSleep();
}

extern "C" eink_button_t hal_eink_poll_button(void)
{
    if (!s_ready || !s_input) return EINK_BTN_NONE;

    s_input->update();

    static const uint8_t kOrder[] = {
        InputManager::BTN_CONFIRM, InputManager::BTN_BACK,  InputManager::BTN_UP,
        InputManager::BTN_DOWN,    InputManager::BTN_LEFT,  InputManager::BTN_RIGHT,
        InputManager::BTN_POWER,
    };
    for (uint8_t idx : kOrder) {
        if (s_input->wasPressed(idx)) {
            return (eink_button_t)idx;
        }
    }
    return EINK_BTN_NONE;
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
