/*
 * ESPClaw - components/xteink_x4/include/hal_memory.h
 *
 * Pure-C API over FreeInk's MemoryManager (libs/hardware/MemoryManager) —
 * hardware-agnostic heap diagnostics ("nothing here is board-specific",
 * its own header comment), wired up here for get_diagnostics
 * (main/tool/tool_system.c) since it reports things esp_get_free_heap_size()
 * alone can't: fragmentation (largest contiguous free block) and an
 * all-time low-water mark. Both matter more than raw free bytes on a
 * device meant to stay up for weeks under WiFi/TLS/LLM load — heap
 * fragmentation, not exhaustion, is the failure mode that actually bites
 * long-uptime microcontrollers.
 *
 * Only the internal-SRAM pool is exposed: the X4's ESP32-C3 has no PSRAM
 * chip at all, so a PSRAM reading would always be a meaningless zero.
 * MemoryManager's cache-sink registry, bump
 * arenas, and named task-stack-slot reuse are deliberately NOT exposed
 * here — real features, but retrofitting every existing task's stack
 * allocation is a much larger change than reporting three heap numbers,
 * and nothing today indicates ESPClaw is hitting fragmentation problems
 * they'd fix. Add them later if real usage shows a need.
 *
 * Implemented in src/memory_bridge.cpp.
 */
#ifndef ESPCLAW_HAL_MEMORY_H
#define ESPCLAW_HAL_MEMORY_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Currently free bytes in internal SRAM (the same pool
 * esp_get_free_heap_size() reports from, but read through MemoryManager
 * for consistency with the other two calls below). */
size_t hal_memory_free_bytes(void);

/* Largest single contiguous free block in internal SRAM. A low number
 * relative to hal_memory_free_bytes() means the heap is fragmented —
 * plenty of free bytes but no allocation above a certain size will
 * succeed. */
size_t hal_memory_largest_free_block(void);

/* All-time low-water mark of internal-SRAM free bytes since boot. */
size_t hal_memory_min_free_ever(void);

#ifdef __cplusplus
}
#endif

#endif /* ESPCLAW_HAL_MEMORY_H */
