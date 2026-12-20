/* FRN for Embo Zero: the few OS services the protocol and config code need, so they also build on the PC (tests). */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

uint32_t frn_ms(void);
void frn_sleep(uint32_t ms);

typedef struct FrnLock FrnLock;
FrnLock* frn_lock_new(void);
void frn_lock(FrnLock* l);
void frn_unlock(FrnLock* l);
void frn_lock_free(FrnLock* l);

/** Whole file as a 0-terminated string (caller frees), NULL when missing or larger than max. */
char* frn_file_read(const char* path, size_t max);
bool frn_file_write(const char* path, const char* data, size_t len);
void frn_dir_make(const char* path);

void frn_log(const char* fmt, ...);

typedef struct FrnThread FrnThread;
typedef int32_t (*FrnThreadFn)(void* ctx);
FrnThread* frn_thread_start(const char* name, uint32_t stack, FrnThreadFn fn, void* ctx);
/** Wait for the thread to end and free it. */
void frn_thread_join(FrnThread* t);
