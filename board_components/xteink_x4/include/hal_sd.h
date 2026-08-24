/*
 * ESPClaw - components/xteink_x4/include/hal_sd.h
 *
 * Pure-C API for the Xteink X4's SD card, backed by FreeInk's
 * SDCardManager (+ vendored greiman/SdFat, third_party/SdFat). Implemented
 * in src/sd_bridge.cpp — see that file for the shared-SPI-bus rationale.
 *
 * NOT YET VERIFIED ON PHYSICAL HARDWARE — same caveat as hal_eink.h.
 */
#ifndef ESPCLAW_HAL_SD_H
#define ESPCLAW_HAL_SD_H

#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Bare filename buffer size for hal_sd_list_dir() (no path component). */
#define HAL_SD_MAX_NAME_LEN 64

/*
 * Mount the card via FreeInk's SDCardManager (SdMan singleton).
 *
 * MUST be called after espclaw_arduino_bootstrap() (hal_eink.h) and BEFORE
 * hal_eink_init(): SDCardManager::begin() itself deselects the display's CS
 * pin before probing the card (shared-SPI-bus handling, see
 * SDCardManager.cpp's own "SD init runs before the display driver's
 * begin()" comment) — hal_eink_init() never touches the SD's CS, so this
 * order is the only one both libraries actually support. main.c calls this
 * right after nvs_mgr_init(), well before hal_eink_init() (which only runs
 * later, from channel_eink.c during channel_start_all()).
 *
 * Idempotent. Returns false if no card is detected/mounted — callers MUST
 * degrade gracefully (memory/session persistence and the sd_* tools simply
 * report "unavailable"), not treat this as fatal.
 */
bool hal_sd_init(void);
bool hal_sd_ready(void);

/* Whole-file read, NUL-terminated into buf. Returns bytes read (< buf_sz),
 * or -1 if missing/not-ready/error. */
int hal_sd_read_file(const char *path, char *buf, size_t buf_sz);

/* Overwrite `path` with `data_len` bytes from `data` (not required to be
 * NUL-terminated). Creates any missing parent directory first — plain
 * SDCardManager::writeFile() does not do this itself. */
bool hal_sd_write_file(const char *path, const char *data, size_t data_len);

bool hal_sd_exists(const char *path);
bool hal_sd_remove_file(const char *path);
bool hal_sd_mkdir(const char *path);

/*
 * Bare filenames (no path, no subdirectories — SDCardManager::listFiles()
 * already skips subdirectories) directly inside `dir`. Writes up to
 * max_names entries into out_names[i] (each HAL_SD_MAX_NAME_LEN, truncated
 * if a real name is longer). If `suffix` is non-NULL/non-empty, only names
 * ending in it are returned, with the suffix left intact (callers that
 * want it stripped, e.g. kv_store_sd.c, do that themselves). Returns count
 * written, or -1 on error (not ready / bad dir).
 */
int hal_sd_list_dir(const char *dir, const char *suffix,
                     char out_names[][HAL_SD_MAX_NAME_LEN], int max_names);

#ifdef __cplusplus
}
#endif

#endif /* ESPCLAW_HAL_SD_H */
