#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

void furi_hal_memory_init(void);
void* furi_hal_memory_alloc(size_t size);
size_t furi_hal_memory_get_free(void);
size_t furi_hal_memory_max_pool_block(void);

#ifdef __cplusplus
}
#endif

#ifdef __cplusplus
extern "C" {
#endif

/** Run fn(ctx) on a short-lived helper task whose stack is in internal DRAM and
 * wait until it returns.
 *
 * Furi threads have their stacks in PSRAM. Writing flash (nvs_commit, esp_partition_write)
 * switches the cache off, so a PSRAM stack becomes unreachable and the chip dies with a
 * DoubleException. Every NVS write from app or service code must go through this helper.
 * If the caller already runs on an internal stack, fn runs directly.
 *
 * If no helper task can be started (internal RAM full), fn runs in place.
 * @return true if fn ran (false only for fn == NULL).
 */
bool furi_hal_memory_run_internal(void (*fn)(void* ctx), void* ctx);

#ifdef __cplusplus
}
#endif
