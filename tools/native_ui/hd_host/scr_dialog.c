#include "../../../components/gui/modules/dialog_ex.c"
void scr_dialog(Canvas* c) {
    DialogExModel m = {0};
    m.header.text = furi_string_alloc_set_str("Delete Garage_Door?");
    m.header.x = 64; m.header.y = 0; m.header.horizontal = AlignCenter; m.header.vertical = AlignTop;
    m.text.text = furi_string_alloc_set_str("433.92 MHz  AM650\nPrinceton 24 bit\nKey: 0x5A3C91");
    m.text.x = 64; m.text.y = 14; m.text.horizontal = AlignCenter; m.text.vertical = AlignTop;
    m.left_text = furi_string_alloc_set_str("Cancel");
    m.center_text = furi_string_alloc();
    m.right_text = furi_string_alloc_set_str("Delete");
    dialog_ex_view_draw_callback(c, &m);
}
