/* FRN for Embo Zero: frn_port.h on the device (furi). */
#include "frn_port.h"

#include <furi.h>
#include <storage/storage.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>

uint32_t frn_ms(void) {
    return furi_get_tick() * (1000 / furi_kernel_get_tick_frequency());
}

void frn_sleep(uint32_t ms) {
    furi_delay_ms(ms);
}

struct FrnLock {
    FuriMutex* m;
};

FrnLock* frn_lock_new(void) {
    FrnLock* l = malloc(sizeof(FrnLock));
    l->m = furi_mutex_alloc(FuriMutexTypeRecursive);
    return l;
}

void frn_lock(FrnLock* l) {
    furi_mutex_acquire(l->m, FuriWaitForever);
}

void frn_unlock(FrnLock* l) {
    furi_mutex_release(l->m);
}

void frn_lock_free(FrnLock* l) {
    if(!l) return;
    furi_mutex_free(l->m);
    free(l);
}

char* frn_file_read(const char* path, size_t max) {
    Storage* st = furi_record_open(RECORD_STORAGE);
    File* f = storage_file_alloc(st);
    char* out = NULL;
    if(storage_file_open(f, path, FSAM_READ, FSOM_OPEN_EXISTING)) {
        const uint64_t size = storage_file_size(f);
        if(size <= max) {
            out = malloc((size_t)size + 1);
            const size_t got = storage_file_read(f, out, (size_t)size);
            out[got] = '\0';
        }
    }
    storage_file_close(f);
    storage_file_free(f);
    furi_record_close(RECORD_STORAGE);
    return out;
}

bool frn_file_write(const char* path, const char* data, size_t len) {
    Storage* st = furi_record_open(RECORD_STORAGE);
    File* f = storage_file_alloc(st);
    bool ok = false;
    if(storage_file_open(f, path, FSAM_WRITE, FSOM_CREATE_ALWAYS)) {
        ok = storage_file_write(f, data, len) == len;
    }
    storage_file_close(f);
    storage_file_free(f);
    furi_record_close(RECORD_STORAGE);
    return ok;
}

void frn_dir_make(const char* path) {
    Storage* st = furi_record_open(RECORD_STORAGE);
    storage_simply_mkdir(st, path);
    furi_record_close(RECORD_STORAGE);
}

void frn_log(const char* fmt, ...) {
    char buf[160];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    FURI_LOG_I("FRN", "%s", buf);
}

struct FrnThread {
    FuriThread* t;
};

FrnThread* frn_thread_start(const char* name, uint32_t stack, FrnThreadFn fn, void* ctx) {
    FrnThread* t = malloc(sizeof(FrnThread));
    t->t = furi_thread_alloc_ex(name, stack, fn, ctx);
    furi_thread_start(t->t);
    return t;
}

void frn_thread_join(FrnThread* t) {
    if(!t) return;
    furi_thread_join(t->t);
    furi_thread_free(t->t);
    free(t);
}

#include <esp_random.h>
uint32_t frn_random(void) {
    return esp_random();
}
