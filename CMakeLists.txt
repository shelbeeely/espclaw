cmake_minimum_required(VERSION 3.16)

# The xteink_x4 board pulls in board_components/xteink_x4 (the FreeInk SDK
# bridge, which itself depends on the Arduino-ESP32 core via the IDF
# Component Manager) through EXTRA_COMPONENT_DIRS below, gated on this one
# board — pass -D ESPCLAW_BOARD=xteink_x4 on the idf.py command line
# (build.sh does this automatically).
#
# This directory is deliberately NOT named "components": ESP-IDF's own
# tools/cmake/project.cmake unconditionally scans
# "${CMAKE_CURRENT_LIST_DIR}/components" for every board, regardless of
# EXTRA_COMPONENT_DIRS or any CMake/Kconfig guard inside the component
# itself — confirmed by reading project.cmake directly and by an actual
# regression: with the bridge living at components/xteink_x4, the IDF
# Component Manager read its idf_component.yml (a metadata file processed
# before any CMakeLists.txt code runs, so no ENV/Kconfig guard can stop it)
# for EVERY board and pulled arduino-esp32 + esp-nimble-cpp into xiao_c3
# and c3 builds too, breaking them ("esp32-arduino requires
# CONFIG_FREERTOS_HZ=1000"). Renaming the directory is what actually makes
# EXTRA_COMPONENT_DIRS the sole discovery path, which is what this gate was
# always meant to guarantee.
if(ESPCLAW_BOARD STREQUAL "xteink_x4")
    set(EXTRA_COMPONENT_DIRS "${CMAKE_CURRENT_LIST_DIR}/board_components")
endif()

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(espclaw)
