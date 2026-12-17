#include "../../../components/gui/modules/byte_input.c"
void scr_byte(Canvas* c) {
    static uint8_t b[4] = {0x5A, 0x3C, 0x91, 0x07};
    ByteInputModel m = {0};
    m.header = "Enter key (hex)"; m.bytes = b; m.bytes_count = 4;
    m.selected_row = 0; m.selected_column = 3; m.selected_high_nibble = true; m.selected_byte = 2;
    byte_input_view_draw_callback(c, &m);
}
