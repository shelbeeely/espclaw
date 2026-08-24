/*
 * ESPClaw - components/xteink_x4/include/hal_eink.h
 *
 * Pure-C API the main component's channel_eink.c uses to bring up the
 * Xteink X4's e-paper display and battery gauge, plus the simple
 * header+body convenience path (hal_eink_show). Button/screen-composition
 * input and rendering live in hal_screen.h (FreeInkUI/FreeInkApp-driven).
 * The implementation (src/eink_bridge.cpp) is C++ and links the FreeInk
 * SDK + Arduino-ESP32 core; these headers are the only things that cross
 * back into ESPClaw's plain-C main component, so main/ never needs to know
 * C++ is involved.
 *
 * NOT YET VERIFIED ON PHYSICAL HARDWARE. Pin assignments and refresh timing
 * come straight from FreeInk SDK's BoardConfig.h (XTEINK_X4 profile); the
 * integration has not been flash-tested on a real Xteink X4 unit. Treat
 * this the same way as the project's other "compiled but unverified"
 * channels (see README.md).
 */
#ifndef ESPCLAW_HAL_EINK_H
#define ESPCLAW_HAL_EINK_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * One-time bring-up of the Arduino-ESP32 core (initArduino()). Must be
 * called exactly once, early in app_main(), BEFORE any other hal_eink_*
 * call and before ESPClaw's own nvs_mgr_init() (initArduino() also calls
 * nvs_flash_init() internally; ESP-IDF's nvs_flash_init() is safe to call
 * more than once regardless of order).
 *
 * Deliberately does NOT touch Serial/USB-CDC: ESPClaw's serial channel owns
 * the USB-Serial-JTAG peripheral via usb_serial_jtag_driver_install(), and
 * initArduino() itself never touches it (that only happens in Arduino's own
 * app_main(), which ESPClaw does not use — see sdkconfig's
 * CONFIG_AUTOSTART_ARDUINO=n).
 */
void espclaw_arduino_bootstrap(void);

/* Bring up the SSD1677/UC8179/UC8279 panel, ADC button ladder and battery
 * ADC. Returns false if the panel driver failed to initialize. */
bool hal_eink_init(void);

/*
 * Render a two-part message (e.g. role + text, or a status line) as a full
 * screen of wrapped text and push a refresh to the panel. `full_refresh`
 * requests a slower FULL_REFRESH (clears ghosting) instead of the faster
 * FAST_REFRESH; channel_eink.c uses FULL_REFRESH periodically to keep the
 * panel clean, per FreeInk's own guidance that FAST refreshes accumulate
 * ghosting over time.
 */
void hal_eink_show(const char *header, const char *body, bool full_refresh);

/* Put the panel into its low-power deep-sleep state. */
void hal_eink_sleep(void);

/* Battery percentage 0-100, or -1 if unavailable. */
int hal_eink_battery_percent(void);

/* True while the board's charge-status line reports active charging. */
bool hal_eink_is_charging(void);

#ifdef __cplusplus
}
#endif

#endif /* ESPCLAW_HAL_EINK_H */
