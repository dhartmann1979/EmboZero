#include <string.h>
#include <stdlib.h>
#include <hdc.h>
#include <furi.h>
#include <canvas_i.h>
#include <elements.h>
#include <assets_icons.h>
#include <hdc_app.h>
extern const char* g_out;
void scr_dialog(Canvas*); void scr_popup(Canvas*, int); void scr_text(Canvas*); void scr_byte(Canvas*);
void scr_receiver(Canvas*); void scr_scanning(Canvas*); void scr_embo(Canvas*, int); void scr_status(Canvas*, int);
static Canvas* c;
void glue_sprites_on(void);
static void go(const char* name) { g_out = name; canvas_commit(c); }
static void pre(const char* name) { char fn[256]; g_out = name; snprintf(fn, sizeof fn, "%s_sprites.txt", name); remove(fn); }
int main(int argc, char** argv) {
    c = canvas_init();
    /* HDBAR=1: layout below the HD status bar like the firmware (UI at y 14) */
    if(getenv("HDBAR")) hdc_set_geometry(4.0f, 14.0f, 2.4375f, 2.4375f);
    canvas_frame_set(c, 0, 0, 128, 64);
    if(argc > 1 && !strcmp(argv[1], "status")) {
        pre("s_status"); canvas_reset(c); scr_status(c, 0); go("s_status"); pre("s_status2"); canvas_reset(c); scr_status(c, 1); go("s_status2");
        return 0;
    }
    if(argc > 1 && !strcmp(argv[1], "embo")) {
        glue_sprites_on();
        static const char* n[] = {"e_happy", "e_hungry", "e_pet", "e_sleep"};
        for(int k = 0; k < 4; k++) { pre(n[k]); canvas_reset(c); scr_embo(c, k); go(n[k]); }
        return 0;
    }
    if(argc > 1 && !strcmp(argv[1], "sicons")) {
        static const struct { const Icon* i; const char* n; } ic[] = {
            {&I_Battery_26x8, "Battery"}, {&I_SDcardMounted_11x8, "SD"}, {&I_SDcardFail_11x8, "SDfail"},
            {&I_Bluetooth_Idle_5x8, "BtIdle"}, {&I_Bluetooth_Connected_16x8, "BtConn"}, {&I_BLE_beacon_7x8, "Beacon"},
            {&I_Lock_7x8, "Lock"}, {&I_Muted_8x8, "Muted"}, {&I_Hidden_window_9x8, "Hidden"}, {&I_Rpc_active_7x8, "Rpc"},
            {&I_Exp_module_connected_12x8, "Exp"}, {&I_GameMode_11x8, "Game"}, {&I_Charging_lightning_9x10, "Chg"},
        };
        for(size_t k = 0; k < sizeof(ic) / sizeof(ic[0]); k++) {
            canvas_reset(c); canvas_draw_icon(c, 0, 0, ic[k].i);
            uint8_t* b = u8g2_GetBufferPtr(&c->fb);
            printf("%s\n", ic[k].n);
            for(int y = 0; y < icon_get_height(ic[k].i); y++) {
                for(int x = 0; x < icon_get_width(ic[k].i); x++) putchar((b[(y / 8) * 128 + x] >> (y % 8)) & 1 ? '#' : '.');
                putchar('\n');
            }
        }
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
    if(argc > 1 && !strcmp(argv[1], "upscale")) {
        /* mono icons as apps draw them: shows how the HD upscaler handles pixel art */
        canvas_reset(c);
        canvas_draw_icon(c, 0, 0, &I_SDQuestion_35x43);
        canvas_draw_icon(c, 36, 0, &I_iButtonKey_49x44);
        canvas_draw_icon(c, 86, 0, &I_Keychain_39x36);
        canvas_draw_icon(c, 0, 45, &I_Warning_30x23);
        canvas_set_font(c, FontSecondary);
        canvas_draw_str(c, 40, 56, "Pixel text");
        go("s_upscale");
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
