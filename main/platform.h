/*
 * ESPClaw - platform.h
 * ESPClaw targets the Xteink X4 only: a single-core ESP32-C3 with no PSRAM.
 * Every source file should include this header to know platform capabilities.
 */
#ifndef PLATFORM_H
#define PLATFORM_H

#include "sdkconfig.h"

#if !defined(CONFIG_IDF_TARGET_ESP32C3)
  #error "ESPClaw is Xteink X4-only firmware and only targets ESP32-C3."
#endif

/* -----------------------------------------------------------------------
 * Target capabilities
 * ----------------------------------------------------------------------- */
#define ESPCLAW_DUAL_CORE        0
#define ESPCLAW_HAS_PSRAM        0
#define ESPCLAW_FLASH_SIZE_MB    16
#define ESPCLAW_TARGET_NAME      "esp32c3"

/* -----------------------------------------------------------------------
 * Memory allocation helpers
 * ----------------------------------------------------------------------- */
#include <stdlib.h>
#define ESPCLAW_MALLOC(sz)       malloc(sz)
#define ESPCLAW_CALLOC(n, sz)    calloc((n), (sz))
#define ESPCLAW_REALLOC(p, sz)   realloc((p), (sz))
#define ESPCLAW_FREE(ptr)        free(ptr)

/* -----------------------------------------------------------------------
 * Task core affinity (single core: everything runs on core 0)
 * ----------------------------------------------------------------------- */
#define ESPCLAW_CORE_IO          0
#define ESPCLAW_CORE_AGENT       0
#define ESPCLAW_CREATE_PINNED(name, fn, stack, param, prio, handle, core) \
    xTaskCreate(fn, name, stack, param, prio, handle)

/* -----------------------------------------------------------------------
 * Utility macros
 * ----------------------------------------------------------------------- */
#define ARRAY_SIZE(a)  (sizeof(a) / sizeof((a)[0]))

/* -----------------------------------------------------------------------
 * Global TLS mutex — serializes HTTPS connections on low-memory targets
 * to prevent concurrent mbedTLS sessions from exhausting heap.
 * Call espclaw_tls_init() once at startup.
 * ----------------------------------------------------------------------- */
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

extern SemaphoreHandle_t g_tls_mutex;

static inline void espclaw_tls_init(void) {
    if (!g_tls_mutex) g_tls_mutex = xSemaphoreCreateMutex();
}
static inline bool espclaw_tls_lock(TickType_t wait) {
    return g_tls_mutex && xSemaphoreTake(g_tls_mutex, wait) == pdTRUE;
}
static inline void espclaw_tls_unlock(void) {
    if (g_tls_mutex) xSemaphoreGive(g_tls_mutex);
}

#endif /* PLATFORM_H */
