#include <furi.h>
uint32_t (furi_kernel_get_tick_frequency)(void) { return 1000; }
bool furi_string_empty(const FuriString* s) { return furi_string_size(s) == 0; }
void furi_string_reset(FuriString* s) { furi_string_set_str(s, ""); }
