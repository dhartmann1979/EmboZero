#pragma once
#include <stddef.h>
typedef struct FuriString FuriString;
FuriString* furi_string_alloc(void);
FuriString* furi_string_alloc_set(const FuriString* s);
FuriString* furi_string_alloc_set_str(const char* s);
FuriString* furi_string_alloc_printf(const char* fmt, ...);
void furi_string_free(FuriString* s);
void furi_string_set(FuriString* s, const FuriString* o);
void furi_string_set_str(FuriString* s, const char* o);
void furi_string_set_strn(FuriString* s, const char* o, size_t n);
const char* furi_string_get_cstr(const FuriString* s);
size_t furi_string_size(const FuriString* s);
char furi_string_get_char(const FuriString* s, size_t i);
void furi_string_left(FuriString* s, size_t n);
void furi_string_right(FuriString* s, size_t n);
void furi_string_cat(FuriString* s, const FuriString* o);
void furi_string_cat_str(FuriString* s, const char* o);
#define furi_string_alloc_set(x) _Generic((x), const char*: furi_string_alloc_set_str, char*: furi_string_alloc_set_str, default: furi_string_alloc_set)(x)
#define furi_string_set(a,b) _Generic((b), const char*: furi_string_set_str, char*: furi_string_set_str, default: furi_string_set)(a,b)
#define furi_string_cat(a,b) _Generic((b), const char*: furi_string_cat_str, char*: furi_string_cat_str, default: furi_string_cat)(a,b)
