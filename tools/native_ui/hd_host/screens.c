#include <string.h>
#include <furi.h>
#include <canvas_i.h>
#include <elements.h>
#include <assets_icons.h>
#include <hdc_app.h>
extern const char* g_out;
void scr_dialog(Canvas*); void scr_popup(Canvas*, int); void scr_text(Canvas*); void scr_byte(Canvas*);
void scr_receiver(Canvas*); void scr_scanning(Canvas*); void scr_embo(Canvas*, int);
static Canvas* c;
void glue_sprites_on(void);
static void go(const char* name) { g_out = name; canvas_commit(c); }
static void pre(const char* name) { char fn[256]; g_out = name; snprintf(fn, sizeof fn, "%s_sprites.txt", name); remove(fn); }
int main(int argc, char** argv) {
    c = canvas_init();
    canvas_frame_set(c, 0, 0, 128, 64);
    if(argc > 1 && !strcmp(argv[1], "embo")) {
        glue_sprites_on();
        static const char* n[] = {"e_happy", "e_hungry", "e_pet", "e_sleep"};
        for(int k = 0; k < 4; k++) { pre(n[k]); canvas_reset(c); scr_embo(c, k); go(n[k]); }
        return 0;
    }
    if(argc > 1 && !strcmp(argv[1], "icons")) {
        /* dump the mono pictures the Embo sprites replace (sprites.py --ref) */
        static const struct { const Icon* i; const char* n; } ic[] = {
            {&I_DolphinDone_80x58, "DolphinDone_80x58"}, {&I_DolphinMafia_119x62, "DolphinMafia_119x62"},
            {&I_DolphinReadingSuccess_59x63, "DolphinReadingSuccess_59x63"}, {&I_DolphinSaved_92x58, "DolphinSaved_92x58"},
            {&I_DolphinSuccess_91x55, "DolphinSuccess_91x55"}, {&I_DolphinWait_59x54, "DolphinWait_59x54"},
            {&I_WarningDolphinFlip_45x42, "WarningDolphinFlip_45x42"}, {&I_WarningDolphin_45x42, "WarningDolphin_45x42"},
            {&I_NFC_dolphin_emulation_51x64, "NFC_dolphin_emulation_51x64"}, {&I_NFC_manual_60x50, "NFC_manual_60x50"},
            {&I_RFIDDolphinReceive_97x61, "RFIDDolphinReceive_97x61"}, {&I_RFIDDolphinSend_97x61, "RFIDDolphinSend_97x61"},
            {&I_Scanning_123x52, "Scanning_123x52"}, {&I_iButtonDolphinVerySuccess_92x55, "iButtonDolphinVerySuccess_92x55"},
        };
        for(size_t k = 0; k < sizeof(ic) / sizeof(ic[0]); k++) {
            canvas_reset(c); canvas_draw_icon(c, 0, 0, ic[k].i); go(ic[k].n);
        }
        return 0;
    }
    glue_sprites_on();
    hdc_app_theme_begin("subghz", "/ext/apps/Sub-GHz/subghz.fap");
    pre("s_dialog"); canvas_reset(c); scr_dialog(c); go("s_dialog");
    pre("s_saved"); canvas_reset(c); scr_popup(c, 0); go("s_saved");
    pre("s_nfcread"); canvas_reset(c); scr_popup(c, 1); go("s_nfcread");
    pre("s_textinput"); canvas_reset(c); scr_text(c); go("s_textinput");
    pre("s_byteinput"); canvas_reset(c); scr_byte(c); go("s_byteinput");
    pre("s_receiver"); canvas_reset(c); scr_receiver(c); go("s_receiver");
    pre("s_scanning"); canvas_reset(c); scr_scanning(c); go("s_scanning");
    return 0;
}
