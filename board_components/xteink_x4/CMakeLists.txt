# ESPClaw <-> FreeInk SDK bridge component (Xteink X4 only).
#
# This directory is only added to the build via EXTRA_COMPONENT_DIRS when
# building with `-D ESPCLAW_BOARD=xteink_x4` (see the top-level
# CMakeLists.txt), so it never affects any other ESPClaw board/target.
#
# It vendors four FreeInk SDK libraries straight from the
# third_party/freeink-sdk git submodule (no CMakeLists.txt exists upstream —
# FreeInk ships as PlatformIO libraries, so this file is ESPClaw's own
# ESP-IDF glue, not something copied from FreeInk):
#   - BoardConfig     (header-only: pin/capability tables, incl. XTEINK_X4)
#   - FreeInkDisplay   (SSD1677/UC8179/UC8279 panel drivers + framebuffer)
#   - InputManager     (Xteink ADC button ladder)
#   - BatteryMonitor   (ADC battery percentage)
#   - XteinkDetect     (runtime probe for the UC8179/UC8279 hardware
#                        revisions some X4 batches ship instead of SSD1677)
#   - SDCardManager    (SD card over the SAME SPI bus as the display — see
#                        third_party/SdFat below for why this can't be a
#                        native ESP-IDF SD driver)
#   - FreeInkUI        (immediate-mode UI components + FreeInkApp screen
#                        runtime — dependency-free, freestanding C++17, no
#                        internal driver-selection macros, so a plain glob
#                        of its one src/*.cpp is all it needs)
#   - Icons            (header-only freeink::Icon struct definition, from
#                        libs/assets/Icons/include/Icon.h — the actual icon
#                        BITMAPS are NOT generated at ESPClaw build time; see
#                        src/icons_gen.h, generated once offline)
#   - MemoryManager    (hardware-agnostic heap diagnostics/pressure
#                        management over ESP-IDF's heap-capabilities
#                        allocator — no board-specific code, its own header
#                        says so; wired up for get_diagnostics's
#                        fragmentation/low-water-mark reporting, see
#                        include/hal_memory.h)
#   - BleKeyboardHost  (NimBLE central: pairs with an external BLE HID
#                        keyboard and emits translated key events. The X4's
#                        ESP32-C3 has a real BLE radio; this is the first
#                        free-text input path the eink channel has ever
#                        had. Opt-in via FREEINK_CAP_BLE_HID_HOST=1 below —
#                        off by default in BoardConfig.h, and its stub
#                        bodies pull in no BLE code when off. See
#                        include/hal_ble_keyboard.h)
#
# Every FreeInk driver file is guarded internally by `#if FREEINK_DRIVER_*`
# (derived from -DFREEINK_DEVICE_X4=1 below), so globbing the whole
# FreeInkDisplay/src tree is safe: drivers for other panels (M5, LilyGo,
# IT8951, ...) compile down to empty translation units instead of pulling in
# libraries this build doesn't have. See freeink-sdk/README.md, "Adding a
# new panel driver" section.
#
# These libraries are C++ and pull in Arduino APIs (SPI, analogRead, Wire),
# hence the arduino-esp32 dependency declared in idf_component.yml.
#
# SDCardManager itself depends on the external Arduino library
# greiman/SdFat (third_party/SdFat submodule, MIT licensed) — vendored
# separately since it isn't part of the freeink-sdk repo. The X4's SD card
# shares the display's SPI bus (BoardConfig.h: SD's sclk/mosi are
# PIN_UNASSIGNED, reusing the display's SCLK8/MOSI10; only MISO=7/CS=12 are
# distinct to SD), which is exactly why this goes through SdFat's Arduino
# SPI driver (SdSpiArduinoDriver, the default for SPI_DRIVER_SELECT<2) —
# it shares the same Arduino `SPI` object/bus the display's EpdBus already
# owns, instead of opening a second, conflicting SPI bus the way ESP-IDF's
# native esp_vfs_fat_sdspi_mount() would.

# Gated on $ENV{ESPCLAW_BOARD}, not CONFIG_ESPCLAW_CHANNEL_EINK — see the
# matching comment in ../../main/CMakeLists.txt for why. The same sandboxed
# early-requirements-expansion `cmake -P` process that never sees
# CONFIG_ESPCLAW_CHANNEL_EINK also processes THIS file (to harvest its own
# REQUIRES); an early `return()` here before idf_component_register() runs
# means this component is never "registered" at all for that pass, so
# main's REQUIRES on it fails with "component not registered" even though
# main's own REQUIRES list correctly includes "xteink_x4" — confirmed by
# hitting exactly that error with this guard still on CONFIG_*. The OS
# environment variable survives into that sandboxed pass the same way it
# does for main, so this component now consistently registers (and its
# CONFIG_ESPCLAW_CHANNEL_EINK-based logic further down still applies to
# what it actually contains) whenever it's built as the xteink_x4 board.
if(NOT "$ENV{ESPCLAW_BOARD}" STREQUAL "xteink_x4")
    return()
endif()

set(FREEINK_LIBS_DIR "${CMAKE_CURRENT_LIST_DIR}/../../third_party/freeink-sdk/libs")
set(SDFAT_DIR "${CMAKE_CURRENT_LIST_DIR}/../../third_party/SdFat")

if(NOT EXISTS "${FREEINK_LIBS_DIR}/hardware/BoardConfig/include/BoardConfig.h")
    message(FATAL_ERROR
        "third_party/freeink-sdk submodule is empty. Run:\n"
        "  git submodule update --init --recursive\n"
        "before building the xteink_x4 board.")
endif()

if(NOT EXISTS "${SDFAT_DIR}/src/SdFat.h")
    message(FATAL_ERROR
        "third_party/SdFat submodule is empty. Run:\n"
        "  git submodule update --init --recursive\n"
        "before building the xteink_x4 board.")
endif()

if(NOT EXISTS "${FREEINK_LIBS_DIR}/ui/FreeInkUI/include/FreeInkUI.h")
    message(FATAL_ERROR
        "third_party/freeink-sdk submodule is missing FreeInkUI. Run:\n"
        "  git submodule update --init --recursive\n"
        "before building the xteink_x4 board.")
endif()

file(GLOB_RECURSE FREEINK_DISPLAY_SRCS "${FREEINK_LIBS_DIR}/display/FreeInkDisplay/src/*.cpp")
file(GLOB FREEINK_INPUT_SRCS           "${FREEINK_LIBS_DIR}/hardware/InputManager/src/*.cpp")
file(GLOB FREEINK_BATTERY_SRCS         "${FREEINK_LIBS_DIR}/hardware/BatteryMonitor/src/*.cpp")
file(GLOB FREEINK_XTEINKDETECT_SRCS    "${FREEINK_LIBS_DIR}/hardware/XteinkDetect/src/*.cpp")
file(GLOB FREEINK_SDCARD_SRCS          "${FREEINK_LIBS_DIR}/hardware/SDCardManager/src/*.cpp")
file(GLOB FREEINK_UI_SRCS              "${FREEINK_LIBS_DIR}/ui/FreeInkUI/src/*.cpp")
file(GLOB FREEINK_MEMORY_SRCS          "${FREEINK_LIBS_DIR}/hardware/MemoryManager/src/*.cpp")
file(GLOB FREEINK_BLE_KBD_SRCS         "${FREEINK_LIBS_DIR}/network/BleKeyboardHost/src/*.cpp")
file(GLOB_RECURSE SDFAT_SRCS           "${SDFAT_DIR}/src/*.cpp")

idf_component_register(
    SRCS
        "src/eink_bridge.cpp"
        "src/screen_json.cpp"
        "src/sd_bridge.cpp"
        "src/memory_bridge.cpp"
        "src/ble_keyboard_bridge.cpp"
        ${FREEINK_DISPLAY_SRCS}
        ${FREEINK_INPUT_SRCS}
        ${FREEINK_BATTERY_SRCS}
        ${FREEINK_XTEINKDETECT_SRCS}
        ${FREEINK_SDCARD_SRCS}
        ${FREEINK_UI_SRCS}
        ${FREEINK_MEMORY_SRCS}
        ${FREEINK_BLE_KBD_SRCS}
        ${SDFAT_SRCS}
    INCLUDE_DIRS
        "include"
    PRIV_INCLUDE_DIRS
        "${FREEINK_LIBS_DIR}/hardware/BoardConfig/include"
        "${FREEINK_LIBS_DIR}/display/FreeInkDisplay/include"
        "${FREEINK_LIBS_DIR}/hardware/InputManager/include"
        "${FREEINK_LIBS_DIR}/hardware/BatteryMonitor/include"
        "${FREEINK_LIBS_DIR}/hardware/XteinkDetect/include"
        "${FREEINK_LIBS_DIR}/hardware/SDCardManager/include"
        "${FREEINK_LIBS_DIR}/ui/FreeInkUI/include"
        "${FREEINK_LIBS_DIR}/assets/Icons/include"
        "${FREEINK_LIBS_DIR}/hardware/MemoryManager/include"
        "${FREEINK_LIBS_DIR}/network/BleKeyboardHost/include"
        "${SDFAT_DIR}/src"
        # src/screen_json.cpp (the eink JSON-screen interpreter) needs
        # main/util/json_util.h's field-extraction helpers to parse nested
        # component objects. A raw include path here, not a `main` entry in
        # REQUIRES: `main` already REQUIRES this component (see
        # ESPCLAW_EXTRA_REQUIRES in ../../main/CMakeLists.txt), and ESP-IDF
        # rejects a circular REQUIRES between two components. json_util.c's
        # object file still ends up in the same final link (it's part of
        # libmain.a, always linked), so only the header needs reaching for —
        # same pattern this file already uses to reach third_party/ above.
        "${CMAKE_CURRENT_LIST_DIR}/../../main/util"
    REQUIRES arduino-esp32 esp-nimble-cpp
)

# Device selection + single-framebuffer mode, matching FreeInk's own
# platformio.sample.ini [env:xteink_x4]. Scoped to this component only.
# USE_UTF8_LONG_NAMES: normally injected by FreeInk's PlatformIO
# inject_build_flags.py (SDCardManager/inject_build_flags.py), which doesn't
# run under this CMake build — SdFat mangles non-ASCII long filenames into
# unopenable paths without it.
target_compile_definitions(${COMPONENT_LIB} PRIVATE
    FREEINK_DEVICE_X4=1
    EINK_DISPLAY_SINGLE_BUFFER_MODE=1
    USE_UTF8_LONG_NAMES=1
    # Opt-in (default 0 in BoardConfig.h): compiles BleKeyboardHost's real
    # NimBLE central code instead of its no-op stub bodies. Must be defined
    # before any file in this component includes BoardConfig.h (a
    # target-wide -D flag satisfies that for every translation unit) — see
    # board_components/xteink_x4/include/hal_ble_keyboard.h.
    FREEINK_CAP_BLE_HID_HOST=1
)

# FreeInk's BoardConfig.h uses C++20 features (PlatformIO builds it with
# -std=gnu++2a). Force the same standard for this component regardless of
# the project-wide default so it compiles the same way upstream does.
#
# -Wno-error=comment: the project-wide build treats -Wall as -Werror. FreeInk's
# own FreeInkUIIcon.h (vendored, third_party/freeink-sdk submodule — not ours
# to edit) and this component's generated icons_gen.h both document the
# tools/gen_icons.py invocation with a `//`-commented example that continues
# across lines via a trailing backslash; GCC's -Wcomment flags that as a
# "multi-line comment" even though it's just two separate // comment lines,
# not an unterminated block comment. Confirmed by an actual build failing on
# exactly this in both files — scoped to this component, not project-wide,
# since it's specific to FreeInk's own comment style.
target_compile_options(${COMPONENT_LIB} PRIVATE -std=gnu++2a -Wno-error=comment)
