/*
 * ESPClaw - components/xteink_x4/src/memory_bridge.cpp
 * Thin C wrapper over FreeInk's MemoryManager — see include/hal_memory.h.
 */
#include "hal_memory.h"
#include <MemoryManager.h>

extern "C" size_t hal_memory_free_bytes(void)
{
    return freeink::MemoryManager::instance().freeBytes(freeink::MemPool::Internal);
}

extern "C" size_t hal_memory_largest_free_block(void)
{
    return freeink::MemoryManager::instance().largestFreeBlock(freeink::MemPool::Internal);
}

extern "C" size_t hal_memory_min_free_ever(void)
{
    return freeink::MemoryManager::instance().minEverFree(freeink::MemPool::Internal);
}
