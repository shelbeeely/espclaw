/*
 * ESPClaw - components/xteink_x4/src/sd_bridge.cpp
 *
 * C++ bridge between ESPClaw's plain-C main component and FreeInk's
 * SDCardManager (github.com/Free-Ink/freeink-sdk, vendored under
 * third_party/freeink-sdk), which itself sits on greiman/SdFat (vendored
 * under third_party/SdFat). Implements the C API declared in
 * include/hal_sd.h.
 *
 * Why this goes through FreeInk's SDCardManager instead of ESP-IDF's own
 * esp_vfs_fat_sdspi_mount(): the X4's SD card and e-ink display share ONE
 * physical SPI bus (BoardConfig.h: the SD profile's sclk/mosi are
 * PIN_UNASSIGNED, reusing the display's SCLK8/MOSI10 — only MISO=7/CS=12
 * are distinct to SD). ESP-IDF's native SD-over-SPI driver would call its
 * own independent spi_bus_initialize() on that same physical peripheral,
 * conflicting with the Arduino SPIClass instance the display's EpdBus
 * already owns. SdFat's default Arduino driver (SdSpiArduinoDriver, see
 * SdSpiDriver.h) shares that same Arduino `SPI` object instead, and
 * SDCardManager::begin() itself handles deselecting the display's CS
 * before talking to the card — see hal_sd_init()'s doc comment in
 * hal_sd.h for the resulting required init order.
 */
#include "hal_sd.h"

#include <Arduino.h>
#include <BoardConfig.h>
#include <SDCardManager.h>

#include <cstring>
#include <vector>

extern "C" bool hal_sd_init(void)
{
    return SdMan.begin();
}

extern "C" bool hal_sd_ready(void)
{
    return SdMan.ready();
}

extern "C" int hal_sd_read_file(const char *path, char *buf, size_t buf_sz)
{
    if (!path || !buf || buf_sz == 0) return -1;
    if (!SdMan.ready() || !SdMan.exists(path)) return -1;

    size_t n = SdMan.readFileToBuffer(path, buf, buf_sz, 0);
    return (int)n;
}

namespace {

/* Splits "/a/b/c.txt" into parent "/a/b" (empty/root-only paths yield no
 * parent to create). Writes into a caller-owned buffer; returns true if a
 * non-root parent was found. */
bool parent_dir_of(const char *path, char *out, size_t out_sz)
{
    const char *slash = strrchr(path, '/');
    if (!slash || slash == path) return false; /* no parent, or parent is "/" itself */
    size_t len = (size_t)(slash - path);
    if (len == 0 || len >= out_sz) return false;
    memcpy(out, path, len);
    out[len] = '\0';
    return true;
}

} /* namespace */

extern "C" bool hal_sd_write_file(const char *path, const char *data, size_t data_len)
{
    if (!path || (!data && data_len > 0)) return false;
    if (!SdMan.ready()) return false;

    char parent[128];
    if (parent_dir_of(path, parent, sizeof(parent))) {
        if (!SdMan.ensureDirectoryExists(parent)) return false;
    }

    String content(data ? data : "", (unsigned int)data_len);
    return SdMan.writeFile(path, content);
}

extern "C" bool hal_sd_exists(const char *path)
{
    if (!path || !SdMan.ready()) return false;
    return SdMan.exists(path);
}

extern "C" bool hal_sd_remove_file(const char *path)
{
    if (!path || !SdMan.ready()) return false;
    return SdMan.remove(path);
}

extern "C" bool hal_sd_mkdir(const char *path)
{
    if (!path || !SdMan.ready()) return false;
    return SdMan.ensureDirectoryExists(path);
}

extern "C" int hal_sd_list_dir(const char *dir, const char *suffix,
                                char out_names[][HAL_SD_MAX_NAME_LEN], int max_names)
{
    if (!dir || !out_names || max_names <= 0) return -1;
    if (!SdMan.ready()) return -1;

    std::vector<String> files = SdMan.listFiles(dir, max_names);
    int count = 0;
    bool want_suffix = suffix && suffix[0] != '\0';

    for (size_t i = 0; i < files.size() && count < max_names; i++) {
        if (want_suffix && !files[i].endsWith(suffix)) continue;
        strncpy(out_names[count], files[i].c_str(), HAL_SD_MAX_NAME_LEN - 1);
        out_names[count][HAL_SD_MAX_NAME_LEN - 1] = '\0';
        count++;
    }
    return count;
}
