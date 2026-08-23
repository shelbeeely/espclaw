/*
 * ESPClaw - mem/kv_store.h
 * Narrow key/value storage seam for the memory_* tools.
 *
 * Two implementations, selected at compile time in main/CMakeLists.txt:
 *   - kv_store_nvs.c (every board except xteink_x4) — a straight
 *     extraction of the NVS calls tool_memory.c used to make directly.
 *     Byte-for-byte same behavior, including the pre-existing fake delete
 *     (nvs_mgr_set_str(key, "") — NVS never actually erases the entry).
 *   - kv_store_sd.c (xteink_x4 only) — one file per key on the SD card
 *     (see hal_sd.h), with real deletion and a much higher value ceiling
 *     than NVS's 512-byte cap.
 */
#ifndef KV_STORE_H
#define KV_STORE_H

#include "esp_err.h"
#include <stdbool.h>
#include <stddef.h>

/* Fetch `key`'s value into value[0..max_len). Returns false if not found
 * (or, on the SD backend, if the card isn't ready). */
bool kv_store_get(const char *key, char *value, size_t max_len);

/* Store/overwrite `key` = `value`. */
esp_err_t kv_store_set(const char *key, const char *value);

/* Remove `key`. Real removal on the SD backend; on NVS it's the
 * pre-existing "set to empty string" behavior (unchanged). */
esp_err_t kv_store_delete(const char *key);

/*
 * Write a ", "-joined list of every stored key starting with `prefix` into
 * out[0..out_sz), NUL-terminated (out[0] = '\0' up front, so a failure or
 * empty result always leaves out safely readable as ""). Returns the
 * number of matching keys found, or -1 if the listing itself failed
 * (store not open / SD card not ready).
 */
int kv_store_list(const char *prefix, char *out, size_t out_sz);

#endif /* KV_STORE_H */
