# ESPClaw <-> FreeInk SDK bridge component (Xteink X4 only).
#
# This directory is only added to the build via EXTRA_COMPONENT_DIRS when
# building with `-D ESPCLAW_BOARD=xteink_x4` (see the top-level
# CMakeLists.txt), so it never affects any other ESPClaw board/target.
#
# It vendors three FreeInk SDK libraries straight from the
# third_party/freeink-sdk git submodule (no CMakeLists.txt exists upstream —
# FreeInk ships as PlatformIO libraries, so this file is ESPClaw's own
# ESP-IDF glue, not something copied from FreeInk):
#   - BoardConfig     (header-only: pin/capability tables, incl. XTEINK_X4)
#   - FreeInkDisplay   (SSD1677/UC8179/UC8279 panel drivers + framebuffer)
#   - InputManager     (Xteink ADC button ladder)
#   - BatteryMonitor   (ADC battery percentage)
#   - XteinkDetect     (runtime probe for the UC8179/UC8279 hardware
#                        revisions some X4 batches ship instead of SSD1677)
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

if(NOT CONFIG_ESPCLAW_CHANNEL_EINK)
    return()
endif()

set(FREEINK_LIBS_DIR "${CMAKE_CURRENT_LIST_DIR}/../../third_party/freeink-sdk/libs")

if(NOT EXISTS "${FREEINK_LIBS_DIR}/hardware/BoardConfig/include/BoardConfig.h")
    message(FATAL_ERROR
        "third_party/freeink-sdk submodule is empty. Run:\n"
        "  git submodule update --init --recursive\n"
        "before building the xteink_x4 board.")
endif()

file(GLOB_RECURSE FREEINK_DISPLAY_SRCS "${FREEINK_LIBS_DIR}/display/FreeInkDisplay/src/*.cpp")
file(GLOB FREEINK_INPUT_SRCS           "${FREEINK_LIBS_DIR}/hardware/InputManager/src/*.cpp")
file(GLOB FREEINK_BATTERY_SRCS         "${FREEINK_LIBS_DIR}/hardware/BatteryMonitor/src/*.cpp")
file(GLOB FREEINK_XTEINKDETECT_SRCS    "${FREEINK_LIBS_DIR}/hardware/XteinkDetect/src/*.cpp")

idf_component_register(
    SRCS
        "src/eink_bridge.cpp"
        "src/eink_font5x7.c"
        ${FREEINK_DISPLAY_SRCS}
        ${FREEINK_INPUT_SRCS}
        ${FREEINK_BATTERY_SRCS}
        ${FREEINK_XTEINKDETECT_SRCS}
    INCLUDE_DIRS
        "include"
    PRIV_INCLUDE_DIRS
        "${FREEINK_LIBS_DIR}/hardware/BoardConfig/include"
        "${FREEINK_LIBS_DIR}/display/FreeInkDisplay/include"
        "${FREEINK_LIBS_DIR}/hardware/InputManager/include"
        "${FREEINK_LIBS_DIR}/hardware/BatteryMonitor/include"
        "${FREEINK_LIBS_DIR}/hardware/XteinkDetect/include"
    REQUIRES arduino-esp32
)

# Device selection + single-framebuffer mode, matching FreeInk's own
# platformio.sample.ini [env:xteink_x4]. Scoped to this component only.
target_compile_definitions(${COMPONENT_LIB} PRIVATE
    FREEINK_DEVICE_X4=1
    EINK_DISPLAY_SINGLE_BUFFER_MODE=1
)

# FreeInk's BoardConfig.h uses C++20 features (PlatformIO builds it with
# -std=gnu++2a). Force the same standard for this component regardless of
# the project-wide default so it compiles the same way upstream does.
target_compile_options(${COMPONENT_LIB} PRIVATE -std=gnu++2a)
