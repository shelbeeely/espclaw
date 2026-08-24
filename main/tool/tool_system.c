/*
 * ESPClaw - tool/tool_system.c
 * System diagnostics tool handler. Included by tool_registry.c.
 */
#include "hal/hal_gpio.h"
#include "esp_system.h"
#include "esp_chip_info.h"
#include "esp_timer.h"
#include "platform.h"
#include "config.h"
#include "util/json_util.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <stdio.h>
#ifdef CONFIG_ESPCLAW_CHANNEL_EINK
#include "hal_memory.h"
#endif

static bool tool_delay(const char *input_json, char *result_buf, size_t result_sz)
__attribute__((unused));
static bool tool_system_diagnostics(const char *input_json, char *result_buf, size_t result_sz)
__attribute__((unused));
static bool tool_get_version(const char *input_json, char *result_buf, size_t result_sz)
__attribute__((unused));

static bool tool_delay(const char *input_json, char *result_buf, size_t result_sz)
{
    int ms = 0;
    if (!json_get_int(input_json, "milliseconds", &ms) || ms <= 0) {
        snprintf(result_buf, result_sz, "Error: 'milliseconds' required (positive integer)");
        return false;
    }
    if (ms > 60000) { ms = 60000; }
    vTaskDelay(pdMS_TO_TICKS(ms));
    snprintf(result_buf, result_sz, "Waited %d ms", ms);
    return true;
}

static bool tool_system_diagnostics(const char *input_json, char *result_buf, size_t result_sz)
{
    (void)input_json;
    char gpio_pins[64] = {0};
    hal_gpio_allowed_pins_str(gpio_pins, sizeof(gpio_pins));

    uint64_t uptime_s = (uint64_t)(esp_timer_get_time() / 1000000ULL);

#ifdef CONFIG_ESPCLAW_CHANNEL_EINK
    /* FreeInk's MemoryManager reports fragmentation (largest contiguous
     * free block) and an all-time low-water mark — esp_get_free_heap_size()
     * alone can't tell "plenty of free bytes but nothing above N allocates"
     * apart from "actually low on memory", and the low-water mark is the
     * only way to see a leak that's since been reclaimed. See hal_memory.h. */
    snprintf(result_buf, result_sz,
             "Chip: %s | Heap: %lu bytes free (largest block: %lu, min ever: %lu) | "
             "Uptime: %llus | GPIO allowed: [%s]",
             ESPCLAW_TARGET_NAME,
             (unsigned long)hal_memory_free_bytes(),
             (unsigned long)hal_memory_largest_free_block(),
             (unsigned long)hal_memory_min_free_ever(),
             uptime_s,
             gpio_pins[0] ? gpio_pins : "none");
#else
    snprintf(result_buf, result_sz,
             "Chip: %s | Heap: %lu bytes free | Uptime: %llus | GPIO allowed: [%s]",
             ESPCLAW_TARGET_NAME,
             (unsigned long)esp_get_free_heap_size(),
             uptime_s,
             gpio_pins[0] ? gpio_pins : "none");
#endif
    return true;
}

static bool tool_get_version(const char *input_json, char *result_buf, size_t result_sz)
{
    (void)input_json;
    snprintf(result_buf, result_sz,
        "ESPClaw v%s | Target: %s | ESP-IDF: %s",
        ESPCLAW_VERSION, ESPCLAW_TARGET_NAME, IDF_VER);
    return true;
}
