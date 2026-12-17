#include "../../../components/gui/modules/popup.c"
#include <assets_icons.h>
void scr_popup(Canvas* c, int which) {
    PopupModel m = {0};
    if(which == 0) {
        m.icon.icon = &I_DolphinSaved_92x58; m.icon.x = 36; m.icon.y = 5;
        m.header.text = "Saved!"; m.header.x = 13; m.header.y = 22; m.header.horizontal = AlignLeft; m.header.vertical = AlignBottom;
    } else {
        m.icon.icon = &I_NFC_manual_60x50; m.icon.x = 0; m.icon.y = 8;
        m.header.text = "Reading"; m.header.x = 97; m.header.y = 15; m.header.horizontal = AlignCenter; m.header.vertical = AlignTop;
        m.text.text = "Hold card next\nto the back"; m.text.x = 94; m.text.y = 27; m.text.horizontal = AlignCenter; m.text.vertical = AlignTop;
    }
    popup_view_draw_callback(c, &m);
}
