cmake_minimum_required(VERSION 3.16)

# The xteink_x4 board pulls in components/xteink_x4 (the FreeInk SDK bridge,
# which itself depends on the Arduino-ESP32 core via the IDF Component
# Manager). That component directory is only discovered for this one board —
# pass -D ESPCLAW_BOARD=xteink_x4 on the idf.py command line (build.sh does
# this automatically) — so every other board's build never sees it and never
# fetches/compiles arduino-esp32.
if(ESPCLAW_BOARD STREQUAL "xteink_x4")
    set(EXTRA_COMPONENT_DIRS "${CMAKE_CURRENT_LIST_DIR}/components")
endif()

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(espclaw)
