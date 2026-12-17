#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#define UNUSED(x) (void)(x)
#define COUNT_OF(a) (sizeof(a)/sizeof(a[0]))
typedef struct FuriString FuriString; typedef struct FuriThread FuriThread;
static inline uint32_t furi_get_tick(void){return 100000;}
static inline uint32_t furi_kernel_get_tick_frequency(void){return 1000;}
