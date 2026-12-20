#include "crash_log.h"

#include <furi.h>
#include <furi_hal_rtc.h>
#include <furi_hal_crash_record.h>
#include <furi_hal_version.h>
#include <toolbox/version.h>
#include <storage/storage.h>
#include <stdio.h>

#define TAG "CrashLog"
#define CRASH_LOG_DIR EXT_PATH("embo")
#define CRASH_LOG_PATH EXT_PATH("embo/crash.log")
#define CRASH_LOG_MAX_BYTES (16 * 1024)
#define CRASH_LOG_SD_WAIT_MS 15000

static int32_t crash_log_thread(void* ctx) {
    UNUSED(ctx);
    Storage* storage = furi_record_open(RECORD_STORAGE);

    uint32_t waited = 0;
    while(storage_sd_status(storage) != FSE_OK && waited < CRASH_LOG_SD_WAIT_MS) {
        furi_delay_ms(500);
        waited += 500;
    }

    if(storage_sd_status(storage) == FSE_OK) {
        storage_common_mkdir(storage, CRASH_LOG_DIR);

        /* Klein halten: zu groß → neu beginnen (die letzten Abstürze sind die interessanten). */
        FileInfo info;
        if(storage_common_stat(storage, CRASH_LOG_PATH, &info) == FSE_OK &&
           info.size > CRASH_LOG_MAX_BYTES) {
            storage_common_remove(storage, CRASH_LOG_PATH);
        }

        const Version* fw = furi_hal_version_get_firmware_version();
        DateTime dt;
        furi_hal_rtc_get_datetime(&dt);
        char line[256];
        int n = snprintf(
            line,
            sizeof(line),
            "%04u-%02u-%02u %02u:%02u:%02u %s %s %s\n",
            dt.year,
            dt.month,
            dt.day,
            dt.hour,
            dt.minute,
            dt.second,
            furi_hal_crash_record_reset_reason(),
            fw ? version_get_version(fw) : "?",
            furi_hal_crash_record_text());

        File* file = storage_file_alloc(storage);
        if(n > 0 && storage_file_open(file, CRASH_LOG_PATH, FSAM_WRITE, FSOM_OPEN_APPEND)) {
            storage_file_write(file, line, (size_t)MIN(n, (int)sizeof(line) - 1));
        } else {
            FURI_LOG_W(TAG, "cannot write %s", CRASH_LOG_PATH);
        }
        storage_file_close(file);
        storage_file_free(file);
    }

    furi_record_close(RECORD_STORAGE);
    return 0;
}

/* Den Thread nicht aus sich selbst freigeben (das wäre sein eigener Stack): der Timer-Dienst erledigt das. */
static void crash_log_thread_free(void* ctx, uint32_t arg) {
    UNUSED(arg);
    FuriThread* thread = ctx;
    furi_thread_join(thread);
    furi_thread_free(thread);
}

static void crash_log_thread_done(FuriThread* thread, FuriThreadState state, void* ctx) {
    UNUSED(ctx);
    if(state == FuriThreadStateStopped) furi_timer_pending_callback(crash_log_thread_free, thread, 0);
}

void crash_log_write_async(void) {
    if(!furi_hal_crash_record_was_crash()) return;
    FURI_LOG_W(TAG, "previous run crashed: %s", furi_hal_crash_record_text());
    FuriThread* thread = furi_thread_alloc_ex("CrashLog", 3072, crash_log_thread, NULL);
    if(!thread) return;
    furi_thread_set_priority(thread, FuriThreadPriorityLow);
    furi_thread_set_state_callback(thread, crash_log_thread_done);
    furi_thread_start(thread);
}
