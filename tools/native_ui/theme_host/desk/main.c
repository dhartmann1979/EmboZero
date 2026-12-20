#include <furi.h>
#include <gui/view.h>
#include <nui_screen.h>
#include <nui.h>
#include <hdc_statusbar.h>
#include "views/desktop_view_lock_menu.h"
#include "views/desktop_view_embo.h"
#include "views/desktop_view_usb_storage.h"
#include "embo_pet.h"
#include "embo_env.h"
#include "embo_pet_icons.h"
#include <button_menu.h>
#include <button_panel.h>
#include <nui_list.h>
#include <assets_icons.h>
struct View { ViewDrawCallback draw; ViewInputCallback input; void* ctx; void* model; ViewCallback enter; };
View* view_alloc(void) { return calloc(1, sizeof(View)); }
void view_free(View* v) { free(v->model); free(v); }
void view_set_draw_callback(View* v, ViewDrawCallback c) { v->draw = c; }
void view_set_input_callback(View* v, ViewInputCallback c) { v->input = c; }
void view_set_context(View* v, void* c) { v->ctx = c; }
void view_allocate_model(View* v, ViewModelType t, size_t s) { v->model = calloc(1, s); }
void* view_get_model(View* v) { return v->model; }
void view_commit_model(View* v, bool u) {}
void view_set_enter_callback(View* v, ViewCallback c) { v->enter = c; }
void view_set_exit_callback(View* v, ViewCallback c) {}
void view_set_previous_callback(View* v, ViewNavigationCallback c) {}
void view_set_orientation(View* v, ViewOrientation o) {}
void canvas_clear(Canvas* c) {}
FuriTimer* furi_timer_alloc(FuriTimerCallback cb, FuriTimerType t, void* ctx) { return malloc(1); }
void furi_timer_free(FuriTimer* t) { free(t); }
FuriStatus furi_timer_start(FuriTimer* t, uint32_t x) { return 0; }
FuriStatus furi_timer_stop(FuriTimer* t) { return 0; }
uint32_t furi_ms_to_ticks(uint32_t x) { return x; }
static uint16_t fb[320 * 170];
static NuiSurface surf;
static uint16_t fgc, bgc;
NuiSurface* nui_screen_begin(NuiTheme* t) {
    surf.px = fb + 14 * 320; surf.w = 320; surf.h = 156; surf.stride = 320;
    nui_theme_from_colors(t, fgc, bgc);
    return &surf;
}
void nui_screen_end(void) {}
/* sprites from the SD folder */
static const struct { const Icon* i; const char* n; } names[] = {
    {&I_EmboPetHappy_56x56, "EmboPetHappy_56x56"}, {&I_EmboPetHungry_56x56, "EmboPetHungry_56x56"},
    {&I_EmboPetTired_56x56, "EmboPetTired_56x56"}, {&I_EmboPetSad_56x56, "EmboPetSad_56x56"},
    {&I_EmboPetSleeping_56x56, "EmboPetSleeping_56x56"}, {&I_EmboPetEat_56x56, "EmboPetEat_56x56"},
    {&I_EmboPetLove_56x56, "EmboPetLove_56x56"}, {&I_EmboPetPlay_56x56, "EmboPetPlay_56x56"}};
bool hdc_sprites_get(const void* icon, const uint16_t** rgb, const uint8_t** alpha, uint16_t* w, uint16_t* h) {
    for(size_t k = 0; k < 8; k++) if(names[k].i == icon) {
        char p[256]; snprintf(p, sizeof p, "%s/sdcard/embo/ui/%s.hds", getenv("R") ? getenv("R") : "../../..", names[k].n);
        FILE* f = fopen(p, "rb"); if(!f) return false;
        uint8_t hd[8]; fread(hd, 1, 8, f);
        *w = hd[4] | hd[5] << 8; *h = hd[6] | hd[7] << 8;
        size_t n = (size_t)*w * *h; uint8_t* d = malloc(n * 3); fread(d, 1, n * 3, f); fclose(f);
        *rgb = (const uint16_t*)d; *alpha = d + n * 2; return true;
    }
    return false;
}
void hdc_sprites_register(const void* i, const char* n) {}
static EmboPet g_pet = {.satiety = 35, .mood = 82, .energy = 64};
void embo_pet_get(EmboPet* o) { *o = g_pet; }
EmboPetLook embo_pet_look(const EmboPet* p) { return p->satiety < 40 ? EmboPetLookHungry : EmboPetLookHappy; }
EmboPetResult embo_pet_do(EmboPetAction a) { return 0; }
/* places for the screenshots (real pure logic from embo_env.c) */
static EmboEnv g_env;
static uint32_t g_now = 1797800000;
uint32_t furi_hal_rtc_get_timestamp(void) { return g_now; }
void embo_env_get(EmboEnv* o) { *o = g_env; }
bool embo_env_scan_request(bool r) { return true; }
static bool g_busy = false;
bool embo_env_scan_busy(void) { return g_busy; }
static uint32_t g_seq = 0;
static EmboEnvResult g_res = EmboEnvResultNone;
EmboEnvResult embo_env_last_result(uint32_t* seq) { if(seq) *seq = g_seq; return g_res; }
static EmboScanAp ap(int id, const char* ssid) { EmboScanAp a = {0}; snprintf(a.ssid, 33, "%s", ssid); a.bssid[1] = id; a.bssid[4] = id * 3; a.rssi = -40 - id; return a; }
static void env_demo(void) {
    embo_env_reset(&g_env);
    EmboScanAp home[5] = {ap(1, "FRITZ!Box 7590 KL"), ap(2, "Nachbar"), ap(3, "Vodafone-2A"), ap(4, ""), ap(5, "o2-WLAN")};
    EmboScanAp work[4] = {ap(40, "Werkstatt-Gast"), ap(41, "LAGER"), ap(42, ""), ap(43, "Drucker")};
    EmboScanAp cafe[3] = {ap(70, "Cafe Mokka"), ap(71, "Telekom_FON"), ap(72, "Kasse")};
    EmboScanAp club[3] = {ap(90, "OV Funk-Club"), ap(91, "Relais"), ap(92, "Gast")};
    int p; uint32_t t = g_now - 9 * 86400;
    for(int d = 0; d < 9; d++) {
        for(int k = 0; k < 40; k++) embo_env_learn(&g_env, home, 5, t + d * 86400 + k * 600, (22 + k / 6) % 24, &p);
        for(int k = 0; k < 30; k++) embo_env_learn(&g_env, work, 4, t + d * 86400 + 30000 + k * 600, 9 + k / 6, &p);
        if(d % 3 == 0) for(int k = 0; k < 6; k++) embo_env_learn(&g_env, cafe, 3, t + d * 86400 + 52000 + k * 600, 15, &p);
        if(d % 4 == 1) for(int k = 0; k < 12; k++) embo_env_learn(&g_env, club, 3, t + d * 86400 + 64000 + k * 600, 18 + k / 6, &p);
    }
    for(int k = 0; k < 8; k++) embo_env_learn(&g_env, home, 5, g_now - 4800 + k * 600, 21, &p);
    g_env.arrived_ts = g_now - 2 * 3600 - 15 * 60;
}
static const char* out;
static void shot(const char* name, const char* title) {
    HdcStatusState st = {0};
    st.time_valid = true; st.hour = 21; st.minute = 42;
    st.battery_valid = true; st.battery_pct = 78; st.sd = true; st.bt = true;
    snprintf(st.title, sizeof st.title, "%s", title);
    hdc_statusbar_render(fb, 320, &st);
    char fn[512]; snprintf(fn, sizeof fn, "%s/%s.ppm", out, name);
    FILE* f = fopen(fn, "wb"); fprintf(f, "P6\n320 170\n255\n");
    for(int i = 0; i < 320 * 170; i++) {
        const uint16_t c = (uint16_t)((fb[i] << 8) | (fb[i] >> 8));
        fputc(((c >> 11) & 31) * 255 / 31, f); fputc(((c >> 5) & 63) * 255 / 63, f); fputc((c & 31) * 255 / 31, f);
    }
    fclose(f);
}
static void key(View* v, InputKey k) { InputEvent e = {.key = k, .type = InputTypeShort}; v->input(&e, v->ctx); v->draw(NULL, v->model); }
static uint16_t hx(uint32_t c) { return nui_rgb(c >> 16, c >> 8, c); }
int main(int argc, char** argv) {
    out = argv[1];
    const char* prof = argc > 2 ? argv[2] : "n8";
    fgc = hx(0x070B17); bgc = hx(0x5AC8FA);
    if(!strcmp(prof, "ember")) { fgc = hx(0x140906); bgc = hx(0xFB923C); }
    if(!strcmp(prof, "daylight")) { fgc = hx(0xEEF3F9); bgc = hx(0x152235); }
    DesktopLockMenuView* lm = desktop_lock_menu_alloc();
    desktop_lock_menu_set_callback(lm, (void*)1, NULL);
    desktop_lock_menu_set_states(lm, true, false, true, false);
    View* v = desktop_lock_menu_get_view(lm);
    v->draw(NULL, v->model); shot("d01_schnellmenue", "Embo Zero");
    key(v, InputKeyDown); key(v, InputKeyDown); key(v, InputKeyDown); key(v, InputKeyDown); shot("d02_schnellmenue_web", "Embo Zero");
    for(int i = 0; i < 1000; i++) { key(v, (InputKey)(i * 7 % 3 == 0 ? InputKeyUp : InputKeyDown)); desktop_lock_menu_set_states(lm, i & 1, i & 2, i & 4, i & 8); }
    DesktopEmboView* ev = desktop_embo_view_alloc();
    View* e = desktop_embo_view_get_view(ev);
    e->enter(e->ctx);
    e->draw(NULL, e->model); shot("d03_embo_pflege", "Embo");
    { InputEvent ok = {.key = InputKeyOk, .type = InputTypeShort}; e->input(&ok, e->ctx); e->draw(NULL, e->model); }
    shot("d04_embo_reaktion", "Embo");
    DesktopUsbStorageView* us = desktop_usb_storage_alloc();
    View* u = desktop_usb_storage_get_view(us);
    desktop_usb_storage_set_state(us, DesktopUsbStorageStateActive, NULL);
    u->draw(NULL, u->model); shot("d05_usb_speicher", "USB Storage");
    /* main menu with the new "Embo" entry (same calls as gui/modules/menu.c) */
    {
        static const struct { const char* l; const Icon* i; } mm[] = {
            {"Sub-GHz", &A_Sub1ghz_14}, {"NFC", &A_NFC_14}, {"Infrared", &A_Infrared_14}, {"iButton", &A_iButton_14},
            {"Bad USB", &A_BadUsb_14}, {"U2F", &A_U2F_14}, {"Clock", &A_Clock_14}, {"Embo", &A_Embo_14},
            {"Apps", &A_Plugins_14}, {"Settings", &A_Settings_14}};
        const size_t n = sizeof(mm) / sizeof(mm[0]);
        NuiListItem rows[10];
        for(size_t i = 0; i < n; i++) rows[i] = (NuiListItem){.label = mm[i].l, .icon = mm[i].i};
        NuiTheme t;
        NuiSurface* s = nui_screen_begin(&t);
        const size_t vis = nui_list_visible_rows(s->h, true);
        NuiList list = {.title = "Main Menu", .items = rows, .count = n, .selected = 7};
        list.first = nui_list_scroll(0, 7, n, vis);
        NuiListItem* shown = rows + list.first;
        list.items = shown; list.items_offset = list.first;
        nui_list_draw(s, &t, &list);
        shot("d06_hauptmenue_embo", "Embo Zero");
        /* tiles */
        s = nui_screen_begin(&t);
        nui_draw_background(s, &t);
        const int cols_vis = 4, tw = 74, th = 70, gap = 4;
        const int x0 = (s->w - cols_vis * tw - (cols_vis - 1) * gap) / 2, y0 = (s->h - 2 * th - gap) / 2;
        const size_t first_col = 1;
        for(int c = 0; c < cols_vis; c++)
            for(int r = 0; r < 2; r++) {
                const size_t idx = (first_col + c) * 2 + r;
                if(idx >= n) continue;
                const uint32_t rgb = idx == 7 ? 0xF28C28 : 0xE0B640;
                nui_tile(s, &t, x0 + c * (tw + gap), y0 + r * (th + gap), tw, th, nui_icon_find(mm[idx].i, 34), mm[idx].l,
                         nui_rgb(rgb >> 16, rgb >> 8, rgb), idx == 7);
            }
        nui_page_dots(s, &t, s->w / 2, s->h - 5, (n + 1) / 2, first_col, cols_vis);
        shot("d07_kacheln_embo", "Embo Zero");
    }
    /* button menu (Infrared remote) in HD */
    {
        ButtonMenu* bm = button_menu_alloc();
        View* b = button_menu_get_view(bm);
        static const char* const labels[] = {"Power", "Vol +", "Vol -", "Mute", "Ch +", "Ch -", "Input", "Menu", "Netflix"};
        button_menu_set_header(bm, "Wohnzimmer TV");
        for(int i = 0; i < 9; i++) button_menu_add_item(bm, labels[i], i, NULL, ButtonMenuItemTypeCommon, NULL);
        button_menu_add_item(bm, "+", 98, NULL, ButtonMenuItemTypeControl, NULL);
        button_menu_add_item(bm, "Edit", 99, NULL, ButtonMenuItemTypeControl, NULL);
        button_menu_set_selected_item(bm, 0);
        b->draw((Canvas*)fb, b->model); shot("d08_fernbedienung", "Infrared");
        button_menu_set_selected_item(bm, 98);
        b->draw((Canvas*)fb, b->model); shot("d09_fernbedienung_seite2", "Infrared");
        for(int i = 0; i < 2000; i++) {
            InputEvent ev = {.key = (InputKey)(i * 7 % 4), .type = InputTypeShort};
            b->input(&ev, b->ctx);
            b->draw((Canvas*)fb, b->model);
        }
        button_menu_free(bm);
    }
    /* universal remote (button_panel) in HD, layout of the TV remote */
    {
        ButtonPanel* button_panel = button_panel_alloc();
        View* b = button_panel_get_view(button_panel);
        uint32_t i = 0;
        button_panel_reserve(button_panel, 2, 3);
        button_panel_add_item(
        button_panel,
        i,
        0,
        0,
        6,
        16,
        &I_power_19x20,
        &I_power_hover_19x20,
        NULL,
        NULL);
        i++;
        button_panel_add_icon(button_panel, 4, 38, &I_power_text_24x5);
        button_panel_set_item_label(button_panel, i - 1, "Power");
        button_panel_add_item(
        button_panel,
        i,
        1,
        0,
        39,
        16,
        &I_mute_19x20,
        &I_mute_hover_19x20,
        NULL,
        NULL);
        i++;
        button_panel_add_icon(button_panel, 39, 38, &I_mute_text_19x5);
        button_panel_add_icon(button_panel, 0, 66, &I_ch_text_31x34);
        button_panel_add_icon(button_panel, 35, 66, &I_vol_tv_text_29x34);
        button_panel_set_item_label(button_panel, i - 1, "Mute");
        button_panel_add_item(
        button_panel,
        i,
        1,
        1,
        38,
        53,
        &I_volup_24x21,
        &I_volup_hover_24x21,
        NULL,
        NULL);
        i++;
        button_panel_set_item_label(button_panel, i - 1, "Vol +");
        button_panel_add_item(
        button_panel,
        i,
        0,
        1,
        3,
        53,
        &I_ch_up_24x21,
        &I_ch_up_hover_24x21,
        NULL,
        NULL);
        i++;
        button_panel_set_item_label(button_panel, i - 1, "Ch +");
        button_panel_add_item(
        button_panel,
        i,
        1,
        2,
        38,
        91,
        &I_voldown_24x21,
        &I_voldown_hover_24x21,
        NULL,
        NULL);
        i++;
        button_panel_set_item_label(button_panel, i - 1, "Vol -");
        button_panel_add_item(
        button_panel,
        i,
        0,
        2,
        3,
        91,
        &I_ch_down_24x21,
        &I_ch_down_hover_24x21,
        NULL,
        NULL);
        i++;
        button_panel_set_item_label(button_panel, i - 1, "Ch -");
        button_panel_add_label(button_panel, 25, 10, FontPrimary, "TV");
        b->draw((Canvas*)fb, b->model); shot("d10_universal_tv", "Infrared");
        for(int k = 0; k < 3; k++) { InputEvent ev = {.key = InputKeyLeft, .type = InputTypeShort}; b->input(&ev, b->ctx); }
        b->draw((Canvas*)fb, b->model); shot("d11_universal_tv_auswahl", "Infrared");
        button_panel_free(button_panel);
    }
    /* Embo with places: grid with "Umschauen"/"Orte", places card, scan reaction */
    {
        env_demo();
        DesktopEmboView* ev2 = desktop_embo_view_alloc();
        View* e2 = desktop_embo_view_get_view(ev2);
        e2->enter(e2->ctx);
        e2->draw((Canvas*)fb, e2->model); shot("d20_embo_aktionen", "Embo");
        for(int i = 0; i < 5; i++) key(e2, InputKeyDown);
        { InputEvent ok = {.key = InputKeyOk, .type = InputTypeShort}; e2->input(&ok, e2->ctx); e2->draw((Canvas*)fb, e2->model); }
        shot("d21_embo_orte", "Embo");
        { InputEvent bk = {.key = InputKeyBack, .type = InputTypeShort}; e2->input(&bk, e2->ctx); }
        key(e2, InputKeyUp);
        { InputEvent ok = {.key = InputKeyOk, .type = InputTypeShort}; e2->input(&ok, e2->ctx); e2->draw((Canvas*)fb, e2->model); }
        shot("d22_embo_schaut", "Embo");
        g_seq = 1; g_res = EmboEnvResultArrived;
        for(int i = 0; i < 2000; i++) { key(e2, (InputKey)(i * 5 % 4)); if(i % 7 == 0) { InputEvent ok = {.key = InputKeyOk, .type = InputTypeShort}; e2->input(&ok, e2->ctx); } }
        desktop_embo_view_free(ev2);
    }
    return 0;
}
