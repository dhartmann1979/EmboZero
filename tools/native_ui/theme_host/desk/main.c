#include <furi.h>
#include <gui/view.h>
#include <nui_screen.h>
#include <nui.h>
#include <hdc_statusbar.h>
#include "views/desktop_view_lock_menu.h"
#include "views/desktop_view_embo.h"
#include "views/desktop_view_usb_storage.h"
#include "embo_pet.h"
#include "embo_pet_icons.h"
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
    return 0;
}
