cmake_minimum_required(VERSION 3.16)

# ESPClaw is Xteink X4-only firmware: board_components/xteink_x4 (the
# FreeInk SDK bridge, which itself depends on the Arduino-ESP32 core via the
# IDF Component Manager) is always part of the build.
#
# This directory is deliberately NOT named "components": ESP-IDF's own
# tools/cmake/project.cmake unconditionally scans
# "${CMAKE_CURRENT_LIST_DIR}/components" on every build, so naming it that
# would let the IDF Component Manager read its idf_component.yml before any
# opt-in guard could apply. EXTRA_COMPONENT_DIRS is what actually makes this
# an explicit, deliberate inclusion rather than an implicit one.
set(EXTRA_COMPONENT_DIRS "${CMAKE_CURRENT_LIST_DIR}/board_components")

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(espclaw)
