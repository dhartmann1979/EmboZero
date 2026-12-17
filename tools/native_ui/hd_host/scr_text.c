#include "../../../components/gui/modules/text_input.c"
void scr_text(Canvas* c) {
    static char buf[32] = "Garage_Door";
    TextInputModel m = {0};
    m.header = "Name the signal";
    m.text_buffer = buf; m.text_buffer_size = sizeof buf;
    m.cursor_pos = strlen(buf);
    m.selected_row = 1; m.selected_column = 4;
    m.validator_text = furi_string_alloc();
    text_input_view_draw_callback(c, &m);
}
