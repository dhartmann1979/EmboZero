#include "furi_hal_memory.h"
#include <stdlib.h>
#include <stdbool.h>

void furi_hal_memory_init(void) {
}

void* furi_hal_memory_alloc(size_t size) {
    // No separate memory pool on ESP32, fall back to regular malloc
    (void)size;
    return NULL;
}

size_t furi_hal_memory_get_free(void) {
    return 0;
}

size_t furi_hal_memory_max_pool_block(void) {
    return 0;
}

#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <esp_memory_utils.h>
#include <esp_log.h>

typedef struct {
    void (*fn)(void* ctx);
    void* ctx;
    volatile bool done;
} FuriHalMemoryInternalJob;

static void furi_hal_memory_internal_task(void* p) {
    FuriHalMemoryInternalJob* job = p;
    job->fn(job->ctx);
    job->done = true;
    vTaskDelete(NULL);
}

bool furi_hal_memory_run_internal(void (*fn)(void* ctx), void* ctx) {
    if(!fn) return false;

    /* Already on an internal stack (main task, IDF tasks, ISR-free system tasks): run here. */
    uint8_t probe;
    if(esp_ptr_internal(&probe)) {
        fn(ctx);
        return true;
    }

    FuriHalMemoryInternalJob job = {
        .fn = fn,
        .ctx = ctx,
        .done = false,
    };
    /* xTaskCreate always places the stack in internal RAM (only static tasks may use PSRAM). */
    if(xTaskCreate(
           furi_hal_memory_internal_task,
           "int_stack",
           4096,
           &job,
           uxTaskPriorityGet(NULL),
           NULL) != pdPASS) {
        /* Internal RAM full. Flash auto-suspend (sdkconfig) normally keeps the cache
         * serviceable, so running here is the better choice than losing the write. */
        ESP_LOGW("FuriHalMemory", "no internal RAM for helper stack, running in place");
        fn(ctx);
        return true;
    }
    /* No task notification here: Furi thread flags already use the notification slot. */
    while(!job.done) {
        vTaskDelay(1);
    }
    return true;
}
