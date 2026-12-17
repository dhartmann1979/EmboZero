#include <furi.h>
#include <canvas_i.h>
#include <elements.h>
#include <assets_icons.h>
extern const char* g_out;
void scr_dialog(Canvas*); void scr_popup(Canvas*, int); void scr_text(Canvas*); void scr_byte(Canvas*);
void scr_receiver(Canvas*); void scr_scanning(Canvas*);
static Canvas* c;
void glue_sprites_on(void);
static void go(const char* name) { g_out = name; canvas_commit(c); }
static void pre(const char* name) { char fn[256]; g_out = name; snprintf(fn, sizeof fn, "%s_sprites.txt", name); remove(fn); }
int main(void) {
    c = canvas_init();
    canvas_frame_set(c, 0, 0, 128, 64);
    glue_sprites_on();
    pre("s_dialog"); canvas_reset(c); scr_dialog(c); go("s_dialog");
    pre("s_saved"); canvas_reset(c); scr_popup(c, 0); go("s_saved");
    pre("s_nfcread"); canvas_reset(c); scr_popup(c, 1); go("s_nfcread");
    pre("s_textinput"); canvas_reset(c); scr_text(c); go("s_textinput");
    pre("s_byteinput"); canvas_reset(c); scr_byte(c); go("s_byteinput");
    pre("s_receiver"); canvas_reset(c); scr_receiver(c); go("s_receiver");
    pre("s_scanning"); canvas_reset(c); scr_scanning(c); go("s_scanning");
    return 0;
}
