/* Renders the native HD screens of Embo Zero with the real nui/statusbar code
 * (320x170 RGB565 like the T-Embed panel) into PPM files: ./n8shots <outdir> [profile]
 * profile: n8 (default) | tembed | ember | daylight */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <nui.h>
#include <nui_list.h>
#include <nui_app.h>
#include <nui_dialog.h>
#include <nui_files.h>
#include <hdc_statusbar.h>
#include <assets_icons.h>

#define PW 320
#define PH 170
static uint16_t fb[PW * PH];
static const char* outdir = ".";
static uint16_t field, ink;
uint16_t n8_toast_field, n8_toast_ink;
#include "../../../components/gui/modules/hd_toast.h"
void n8_toast_composite(uint16_t* fb);
static void load_hds(const char* name, uint8_t* buf, int* w, int* h) {
    char fn[256];
    snprintf(fn, sizeof fn, "../../../sdcard/embo/ui/%s.hds", name);
    FILE* f = fopen(fn, "rb");
    unsigned char hd[8];
    fread(hd, 1, 8, f);
    *w = hd[4] | (hd[5] << 8); *h = hd[6] | (hd[7] << 8);
    fread(buf, 1, (size_t)*w * *h * 3, f);
    fclose(f);
}

static void save(const char* name) {
    char fn[512];
    snprintf(fn, sizeof fn, "%s/%s.ppm", outdir, name);
    FILE* f = fopen(fn, "wb");
    fprintf(f, "P6\n%d %d\n255\n", PW, PH);
    for(int i = 0; i < PW * PH; i++) {
        const uint16_t c = (uint16_t)((fb[i] << 8) | (fb[i] >> 8));
        const int r = (c >> 11) & 31, g = (c >> 5) & 63, b = c & 31;
        fputc(r * 255 / 31, f); fputc(g * 255 / 63, f); fputc(b * 255 / 31, f);
    }
    fclose(f);
}

static NuiSurface surf;
static NuiTheme th;
static void frame(const char* title, uint32_t accent, uint16_t app_ink) {
    HdcStatusState st = {0};
    st.time_valid = true; st.hour = 21; st.minute = 42;
    st.battery_valid = true; st.battery_pct = 78; st.sd = true; st.bt = true; st.wifi = true;
    st.accent = accent;
    snprintf(st.title, sizeof st.title, "%s", title);
    hdc_statusbar_render(fb, PW, &st);
    surf.px = fb + 14 * PW; surf.w = PW; surf.h = PH - 14; surf.stride = PW;
    nui_theme_from_colors(&th, field, ink);
    if(app_ink) nui_theme_set_app_accent(&th, app_ink);
}

void n8_render_number(void);
void n8_render_datetime(void);
static uint16_t hex(uint32_t c) { return nui_rgb(c >> 16, c >> 8, c); }

int main(int argc, char** argv) {
    if(argc > 1) outdir = argv[1];
    const char* prof = argc > 2 ? argv[2] : "n8";
    field = hex(0x070B17); ink = hex(0x5AC8FA);
    if(!strcmp(prof, "tembed")) { field = hex(0x0B0704); ink = hex(0xFF8A1F); }
    if(!strcmp(prof, "ember")) { field = hex(0x140906); ink = hex(0xFB923C); }
    if(!strcmp(prof, "daylight")) { field = hex(0xEEF3F9); ink = hex(0x152235); }
    if(!strcmp(prof, "violet")) { field = hex(0x0D0918); ink = hex(0xC084FC); }

    /* 1 main menu (list) */
    frame("Embo Zero", 0, 0);
    static const struct { const char* l; const Icon* i; } mm[] = {
        {"Sub-GHz", &A_Sub1ghz_14}, {"125 kHz RFID", &A_125khz_14}, {"NFC", &A_NFC_14}, {"Infrared", &A_Infrared_14},
        {"GPIO", &A_GPIO_14}, {"iButton", &A_iButton_14}, {"Bad USB", &A_BadUsb_14}, {"U2F", &A_U2F_14},
        {"Apps", &A_Plugins_14}, {"Archive", &A_FileManager_14}, {"Settings", &A_Settings_14}};
    NuiListItem rows[11];
    for(int i = 0; i < 11; i++) rows[i] = (NuiListItem){.label = mm[i].l, .icon = mm[i].i};
    NuiList list = {.title = "Main Menu", .items = rows, .count = 11, .selected = 0, .first = 0};
    nui_list_draw(&surf, &th, &list);
    save("01_hauptmenue_liste");
    list.selected = 2;
    frame("Embo Zero", 0, 0);
    nui_list_draw(&surf, &th, &list);
    save("01b_hauptmenue_liste_nfc");

    /* 2 main menu (tiles) – same layout as menu.c */
    frame("Embo Zero", 0, 0);
    nui_draw_background(&surf, &th);
    static const uint32_t tacc[] = {0xF28C28, 0xA080DC, 0x34B8A8, 0xE8604C, 0xE0B640, 0xA080DC, 0x5492EC, 0x5492EC};
    static const char* tl[] = {"Sub-GHz", "RFID", "NFC", "Infrared", "GPIO", "iButton", "Bad USB", "U2F"};
    const int cols_vis = 4, tw = 74, tth = 70, gap = 4;
    const int x0 = (surf.w - cols_vis * tw - (cols_vis - 1) * gap) / 2, y0 = (surf.h - 2 * tth - gap) / 2;
    for(int c = 0; c < 4; c++)
        for(int r = 0; r < 2; r++) {
            const int idx = c * 2 + r;
            nui_tile(&surf, &th, x0 + c * (tw + gap), y0 + r * (tth + gap), tw, tth, nui_icon_find(mm[idx].i, 34), tl[idx],
                     hex(tacc[idx]), idx == 0);
        }
    nui_page_dots(&surf, &th, surf.w / 2, surf.h - 5, 6, 0, 4);
    save("02_hauptmenue_kacheln");

    /* 3 settings: Sound & Display */
    frame("Settings", 0, 0);
    NuiListItem sv[] = {{.label = "Color Profile", .value = "N8 Night"}, {.label = "Screen Scaling", .value = "HD"},
                        {.label = "Menu Style", .value = "List"}, {.label = "Status Bar", .value = "On"},
                        {.label = "Brightness", .value = "80%"}};
    NuiList sl = {.title = "Sound & Display", .items = sv, .count = 5, .selected = 0, .first = 0, .value_arrows = true};
    nui_list_draw(&surf, &th, &sl);
    save("03_einstellungen_farbprofil");

    /* 4 dialog */
    frame("Sub-GHz", 0xF28C28, hex(0xF28C28));
    NuiDialog d = {.header = "Signal speichern?", .text = "Garage_Door wurde empfangen (433,92 MHz, Princeton).",
                   .left = "Verwerfen", .right = "Speichern"};
    nui_dialog_draw(&surf, &th, &d);
    save("04_dialog");

    /* 5 file browser: Archive with tab and folder in the status bar (nui_files.c) */
    {
        NuiFilesScreen fs = {0};
        static const NuiFilesRow fr[] = {{"Tore", NuiFilesRowFolder}, {"Garage_Door.sub", NuiFilesRowFile, "SUB", 0xF28C28},
            {"Doorbell_Nice_FLO_433.sub", NuiFilesRowFile, "SUB", 0xF28C28, 0, 0, true}, {"Wetterstation.sub", NuiFilesRowFile, "SUB", 0xF28C28},
            {"Tesla_Charge.sub", NuiFilesRowFile, "SUB", 0xF28C28}};
        memcpy(fs.rows, fr, sizeof fr);
        fs.row_count = 5; fs.rows_max = 5; fs.item_cnt = 9; fs.list_offset = 1; fs.sel_row = 1; fs.tab_count = 11; fs.tab_pos = 3;
        char ttl[HDC_STATUSBAR_TITLE_LEN];
        nui_files_title(ttl, sizeof ttl, "Sub-GHz", "Garage");
        frame(ttl, 0, 0);
        nui_files_draw(&surf, &th, &fs);
    }
    save("05_dateibrowser");

    /* 6 app screen: card rows + footer (receiver style) */
    frame("Sub-GHz", 0xF28C28, hex(0xF28C28));
    nui_draw_background(&surf, &th);
    nui_card_row(&surf, &th, 6, 6, surf.w - 12, 36, "433", hex(0xF28C28), "Princeton 24 bit", "0x5A3C21 · 433,92 MHz · vor 3 s", true);
    nui_card_row(&surf, &th, 6, 46, surf.w - 12, 36, "868", hex(0x5AC8FA), "Wetterstation TFA", "21,4 °C · 63 % · Kanal 2", false);
    nui_card_row(&surf, &th, 6, 86, surf.w - 12, 36, "433", hex(0xF28C28), "Nice FLO 12 bit", "0x0A1 · vor 41 s", false);
    nui_footer(&surf, &th, "Config", "433,92 MHz · AM650", "Hold");
    save("06_app_empfang");

    /* 7 meter / ring (frequency analyzer style) */
    frame("Frequenzanalyse", 0xF28C28, hex(0xF28C28));
    nui_draw_background(&surf, &th);
    nui_glass(&surf, &th, 10, 8, surf.w - 20, 74, 14);
    nui_text(&surf, &nui_font_big, 24, 18, "433.92", th.text, 0);
    nui_text(&surf, &nui_font_body, 200, 34, "MHz", th.text_dim, 0);
    nui_meter(&surf, &th, 24, 96, surf.w - 48, 10, 180, th.accent);
    nui_text(&surf, &nui_font_small, 24, 112, "RSSI -42 dBm", th.text_dim, 0);
    nui_footer(&surf, &th, "Zurück", "Signal gefunden", "Lauschen");
    save("07_frequenzanalyse");

    /* 8 statusbar alone, all states */
    {
        HdcStatusState st = {0};
        st.time_valid = true; st.hour = 21; st.minute = 42; st.battery_valid = true; st.battery_pct = 78;
        st.sd = true; st.bt = true; st.bt_connected = true; st.wifi = true; st.rpc = true; st.locked = true;
        snprintf(st.title, sizeof st.title, "Embo Zero");
        frame("Embo Zero", 0, 0);
        nui_draw_background(&surf, &th);
        hdc_statusbar_render(fb, PW, &st);
        save("08_statusleiste");
    }
    frame("Sub-GHz", 0xF28C28, hex(0xF28C28));
    n8_render_number();
    save("09_zahleneingabe");
    frame("Clock & Alarm", 0, 0);
    n8_render_datetime();
    save("10_datum_uhrzeit");
    /* 21-23 progress screens (nui_progress_draw) */
    {
        NuiProgress pr = {.title = "Firmware update", .status = "Installing 2.9.0", .detail = "1840 / 5260 KB · 412 kB/s",
                          .note = "Do not power off", .left = "Cancel", .percent = 35};
        frame("Update", 0, 0); nui_progress_draw(&surf, &th, &pr); save("21_progress_update");
        NuiProgress sd = {.title = "SD update", .status = "Sync files", .detail = "212 / 480 · Embo_Hello.tca",
                          .left = "Cancel", .percent = 44};
        frame("Update", 0, 0); nui_progress_draw(&surf, &th, &sd); save("22_progress_sd");
        NuiProgress ir = {.title = "Sending", .status = "TV · Power", .note = "Hold OK to repeat", .left = "Stop", .percent = 200, .phase = 40};
        frame("Infrared", 0xE8604C, hex(0xE8604C)); nui_progress_draw(&surf, &th, &ir); save("23_progress_busy");
    }
    /* 17-20 toasts over an Embo picture (hd_toast.c) */
    {
        n8_toast_field = field; n8_toast_ink = ink;
        static uint8_t eb[200 * 200 * 3];
        int ew, eh;
        load_hds("EmboPetHappy_56x56", eb, &ew, &eh);
        static const HdToast ts[] = {
            {.glyph = NuiVGlyphLock, .title = "Locked", .meter = HD_TOAST_NO_METER},
            {.glyph = NuiVGlyphBack, .title = "Locked", .text = "Press Back 3x to unlock", .meter = HD_TOAST_NO_METER},
            {.glyph = NuiVGlyphUnlock, .title = "Unlocked", .meter = HD_TOAST_NO_METER},
            {.glyph = NuiVGlyphBolt, .title = "Charging", .text = "78 % · full in 0:42 h", .meter = 78, .accent = 0x46D26E, .big = true},
        };
        static const char* tn[] = {"17_toast_locked", "18_toast_hint", "19_toast_unlocked", "20_toast_charging"};
        for(int k = 0; k < 4; k++) {
            frame("Embo Zero", 0, 0);
            nui_draw_background(&surf, &th);
            nui_sprite(&surf, (PW - ew) / 2, 10, (const uint16_t*)eb, eb + (size_t)ew * eh * 2, ew, eh);
            hd_toast_draw(&ts[k]);
            n8_toast_composite(fb); { void n8_toast_dump(const char*); char dn[64]; snprintf(dn,64,"/tmp/n8/card%d.ppm",k); n8_toast_dump(dn); }
            save(tn[k]);
        }
    }
    /* 11-14 popups / dialogs with Embo pictures (dialog_hd.c layout) */
    {
        static const struct { const char* f; const char* t; uint32_t acc; NuiDialog d; } pd[] = {
            {"DolphinSaved_92x58", "Sub-GHz", 0xF28C28, {.header = "Gespeichert!", .text = "Garage_Door.sub liegt jetzt im Archiv."}},
            {"NFC_manual_60x50", "NFC", 0x34B8A8, {.header = "Lesen", .text = "Karte an die Rückseite halten"}},
            {"WarningDolphinFlip_45x42", "NFC", 0x34B8A8, {.header = "Zurück zum Menü?", .text = "Ungespeicherte Daten gehen verloren.", .left = "Bleiben", .right = "Verlassen"}},
            {"RFIDDolphinSend_97x61", "Sub-GHz", 0xF28C28, {.header = "Sende …", .text = "433,92 MHz · AM650"}},
            {"DolphinSuccess_91x55", "Embo Zero", 0, {.header = "Fertig!", .text = "Update installiert."}},
            {"DolphinMafia_119x62", "Infrared", 0xE8604C, {.header = "Gelernt!", .text = "Signal „Power“ ist bereit.", .left = "Neu", .right = "Speichern"}},
        };
        for(size_t k = 0; k < sizeof(pd) / sizeof(pd[0]); k++) {
            char fn[256];
            snprintf(fn, sizeof fn, "../../../sdcard/embo/ui/%s.hds", pd[k].f);
            FILE* f = fopen(fn, "rb");
            static uint8_t buf[400 * 200 * 3];
            unsigned char h[8];
            fread(h, 1, 8, f);
            const int w = h[4] | (h[5] << 8), hh = h[6] | (h[7] << 8);
            fread(buf, 1, (size_t)w * hh * 3, f);
            fclose(f);
            frame(pd[k].t, pd[k].acc, pd[k].acc ? hex(pd[k].acc) : 0);
            NuiDialog d = pd[k].d;
            d.pic_rgb = (const uint16_t*)buf; d.pic_alpha = buf + (size_t)w * hh * 2; d.pic_w = w; d.pic_h = hh;
            nui_dialog_draw(&surf, &th, &d);
            snprintf(fn, sizeof fn, "%02d_popup_%s", (int)(11 + k), pd[k].f);
            save(fn);
        }
    }
    return 0;
}
/* nui_screen for the PC: the surface below the status bar */
NuiSurface* nui_screen_begin(NuiTheme* theme) { *theme = th; return &surf; }
void nui_screen_end(void) {}
bool nui_screen_is_enabled(void) { return true; }
