#pragma once
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdarg.h>
#define furi_check(x, ...) do { if(!(x)) { fprintf(stderr, "check failed %s:%d\n", __FILE__, __LINE__); abort(); } } while(0)
#define furi_assert(x, ...) furi_check(x)
#define furi_crash(...) abort()
#ifndef UNUSED
#define UNUSED(x) (void)(x)
#endif
#define FURI_SWAP(a, b) do { __typeof__(a) _t = (a); (a) = (b); (b) = _t; } while(0)
#ifndef COUNT_OF
#define COUNT_OF(x) (sizeof(x) / sizeof(x[0]))
#endif
#define MIN(a,b) ((a)<(b)?(a):(b))
#define MAX(a,b) ((a)>(b)?(a):(b))
#define CLAMP(x, upper, lower) (MIN(upper, MAX(x, lower)))
typedef void FuriMutex;
typedef enum { FuriMutexTypeNormal } FuriMutexType;
typedef enum { FuriStatusOk = 0 } FuriStatus;
#define FuriWaitForever 0xFFFFFFFFU
static inline FuriMutex* furi_mutex_alloc(FuriMutexType t) { (void)t; return malloc(1); }
static inline void furi_mutex_free(FuriMutex* m) { free(m); }
static inline FuriStatus furi_mutex_acquire(FuriMutex* m, uint32_t t) { (void)m; (void)t; return FuriStatusOk; }
static inline FuriStatus furi_mutex_release(FuriMutex* m) { (void)m; return FuriStatusOk; }
#include "fstring.h"
#define FURI_WARN_UNUSED __attribute__((warn_unused_result))
#define FURI_PACKED __attribute__((packed))
typedef void FuriTimer;
#ifndef FURI_ALWAYS_INLINE
#define FURI_ALWAYS_INLINE inline
#endif
#define FURI_DEPRECATED
typedef enum { FuriTimerTypeOnce, FuriTimerTypePeriodic } FuriTimerType;
typedef void (*FuriTimerCallback)(void*);
FuriTimer* furi_timer_alloc(FuriTimerCallback cb, FuriTimerType t, void* ctx);
void furi_timer_free(FuriTimer*); FuriStatus furi_timer_start(FuriTimer*, uint32_t); FuriStatus furi_timer_stop(FuriTimer*);
uint32_t furi_ms_to_ticks(uint32_t);
#define FURI_LOG_D(...) 
#define FURI_LOG_I(...)
#define FURI_LOG_E(...)
#define FURI_LOG_W(...)
#define furi_get_tick() 0
typedef void FuriMessageQueue; typedef void FuriPubSub; typedef void FuriThread; typedef void FuriEventFlag; typedef void FuriSemaphore;
#define furi_record_open(x) ((void*)stub_record(x))
#define furi_record_close(x)
void* stub_record(const char*);
#define RECORD_NOTIFICATION "notification"
#define RECORD_GUI "gui"
#ifndef furi_kernel_get_tick_frequency
#define furi_kernel_get_tick_frequency() 1000
#endif
