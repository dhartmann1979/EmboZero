/* Includes real GUI modules so their *_draw_hd code renders on the PC. */
#include <furi.h>
#define furi_string_empty n8_fs_empty
bool n8_fs_empty(const FuriString* s);
#include <stdio.h>
#include "../../../components/gui/modules/number_input.c"
#include "../../../components/gui/modules/date_time_input.c"
void n8_render_number(void) {
    NumberInputModel m = {0};
    m.header = furi_string_alloc_set_str("Frequenz (kHz)");
    m.text_buffer = furi_string_alloc_set_str("433920");
    m.max_value = 999999; m.min_value = 300000; m.current_number = 433920;
    m.selected_row = 1; m.selected_column = 6;
    number_input_draw_hd(&m);
}
void n8_render_datetime(void) {
    static DateTime dt = {.year = 2026, .month = 12, .day = 19, .hour = 21, .minute = 42, .second = 7};
    DateTimeInputModel m = {0};
    m.datetime = &dt;
    m.editable.year = m.editable.month = m.editable.day = m.editable.hour = m.editable.minute = 1;
    m.editable.second = 0;
    m.row = 1; m.column = 1; m.editing = true;
    date_time_input_draw_hd(&m);
}
bool n8_fs_empty(const FuriString* s) { return furi_string_size(s) == 0; }
