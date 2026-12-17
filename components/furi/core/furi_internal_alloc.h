/**
 * @file furi_internal_alloc.h
 * Kernel objects (mutex, semaphore, event flag, thread) prefer internal RAM.
 * When internal RAM is exhausted they fall back to PSRAM instead of handing
 * NULL to FreeRTOS (which aborts in xEventGroupCreateStatic & co.): slightly
 * slower, but no reset. Only a completely full heap still stops via furi_check.
 */
#pragma once

#include <esp_heap_caps.h>
#include <esp_log.h>
#include <furi.h>

static inline void* furi_internal_calloc(size_t size) {
    void* p = heap_caps_calloc(1, size, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if(!p) {
        static uint32_t warned = 0;
        if(warned++ < 4)
            ESP_LOGW("FuriMem", "internal RAM full (%u free), kernel object in PSRAM",
                     (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL));
        p = heap_caps_calloc(1, size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    }
    furi_check(p, "Out of memory");
    return p;
}
