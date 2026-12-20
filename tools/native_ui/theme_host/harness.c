#include <furi.h>
#include <gui/view.h>
#include <gui/view_dispatcher.h>
#include <gui/canvas.h>
#include <nui_screen.h>
#include <nui.h>
#include <notification/notification_app.h>
#include <furi_hal_display.h>
#include <momentum_settings.h>
#include <setjmp.h>

/* ---- view stubs ---- */
struct View { ViewDrawCallback draw; ViewInputCallback input; void* ctx; void* model; ViewNavigationCallback prev; };
View* view_alloc(void) { return calloc(1, sizeof(View)); }
void view_free(View* v) { free(v->model); free(v); }
void view_set_draw_callback(View* v, ViewDrawCallback c) { v->draw = c; }
void view_set_input_callback(View* v, ViewInputCallback c) { v->input = c; }
void view_set_previous_callback(View* v, ViewNavigationCallback c) { v->prev = c; }
void view_set_context(View* v, void* c) { v->ctx = c; }
void view_allocate_model(View* v, ViewModelType t, size_t s) { (void)t; v->model = calloc(1, s); }
void view_free_model(View* v) { free(v->model); v->model = NULL; }
void* view_get_model(View* v) { return v->model; }
void view_commit_model(View* v, bool u) { (void)v; (void)u; }
void view_set_enter_callback(View* v, ViewCallback c) {}
void view_set_exit_callback(View* v, ViewCallback c) {}
void view_set_orientation(View* v, ViewOrientation o) {}

/* ---- dispatcher ---- */
struct ViewDispatcher { View* views[4]; int cur; void* ctx; ViewDispatcherCustomEventCallback custom; uint32_t pending[16]; int np; };
ViewDispatcher* view_dispatcher_alloc(void) { return calloc(1, sizeof(ViewDispatcher)); }
void view_dispatcher_free(ViewDispatcher* d) { free(d); }
void view_dispatcher_attach_to_gui(ViewDispatcher* d, Gui* g, ViewDispatcherType t) {}
void view_dispatcher_set_event_callback_context(ViewDispatcher* d, void* c) { d->ctx = c; }
void view_dispatcher_set_custom_event_callback(ViewDispatcher* d, ViewDispatcherCustomEventCallback c) { d->custom = c; }
void view_dispatcher_add_view(ViewDispatcher* d, uint32_t id, View* v) { d->views[id] = v; }
void view_dispatcher_remove_view(ViewDispatcher* d, uint32_t id) { d->views[id] = NULL; }
void view_dispatcher_switch_to_view(ViewDispatcher* d, uint32_t id) { d->cur = id; }
void view_dispatcher_send_custom_event(ViewDispatcher* d, uint32_t e) { d->pending[d->np++] = e; }
static ViewDispatcher* g_d;
extern const char* g_out;
static uint16_t fb[320 * 170];
#include <hdc_statusbar.h>
static void shot(const char* name) {
    if(!g_out) return;
    HdcStatusState st = {0};
    st.time_valid = true; st.hour = 21; st.minute = 42;
    st.battery_valid = true; st.battery_pct = 78; st.sd = true; st.bt = true;
    snprintf(st.title, sizeof st.title, "%s", "Theme");
    hdc_statusbar_render(fb, 320, &st);
    char fn[512];
    snprintf(fn, sizeof fn, "%s/%s.ppm", g_out, name);
    FILE* f = fopen(fn, "wb");
    fprintf(f, "P6\n%d %d\n255\n", 320, 170);
    for(int i = 0; i < 320 * 170; i++) {
        const uint16_t c = (uint16_t)((fb[i] << 8) | (fb[i] >> 8));
        const int r = (c >> 11) & 31, g = (c >> 5) & 63, b = c & 31;
        fputc(r * 255 / 31, f); fputc(g * 255 / 63, f); fputc(b * 255 / 31, f);
    }
    fclose(f);
}
static void draw_cur(void) {
    View* v = g_d->views[g_d->cur];
    if(v->draw) v->draw(NULL, v->model);
}
static void press(InputKey k) {
    InputEvent e = {.key = k, .type = InputTypeShort};
    View* v = g_d->views[g_d->cur];
    v->input(&e, v->ctx);
    while(g_d->np) { uint32_t ev = g_d->pending[--g_d->np]; g_d->custom(g_d->ctx, ev); }
    draw_cur();
}
static unsigned rnd = 12345;
static unsigned rr(void) { rnd = rnd * 1103515245 + 12345; return (rnd >> 16); }
static void script(void);
void view_dispatcher_run(ViewDispatcher* d) {
    g_d = d;
    extern void real_apply(NotificationApp*); real_apply(stub_record("notification"));
    draw_cur();
    if(g_out) { script(); return; }
    static const InputKey keys[] = {InputKeyUp, InputKeyDown, InputKeyLeft, InputKeyRight, InputKeyOk, InputKeyBack};
    for(int i = 0; i < 60000; i++) {
        InputKey k = keys[rr() % 6];
        if(k == InputKeyBack && d->cur == 0) continue;
        press(k);
    }
    printf("fuzz done\n");
}

/* ---- canvas stubs (classic path unused when native) ---- */
void canvas_clear(Canvas* c) {}
size_t canvas_width(const Canvas* c) { return 128; }
size_t canvas_height(const Canvas* c) { return 64; }
void canvas_set_color(Canvas* c, Color col) {}
void canvas_set_font(Canvas* c, Font f) {}
void canvas_draw_str(Canvas* c, int32_t x, int32_t y, const char* s) {}
void canvas_draw_str_aligned(Canvas* c, int32_t x, int32_t y, Align h, Align v, const char* s) {}
void canvas_draw_rframe(Canvas* c, int32_t x, int32_t y, size_t w, size_t h, size_t r) {}
void canvas_draw_rbox(Canvas* c, int32_t x, int32_t y, size_t w, size_t h, size_t r) {}
void canvas_draw_frame(Canvas* c, int32_t x, int32_t y, size_t w, size_t h) {}
void canvas_draw_box(Canvas* c, int32_t x, int32_t y, size_t w, size_t h) {}
void canvas_draw_icon(Canvas* c, int32_t x, int32_t y, const Icon* i) {}
void elements_slightly_rounded_box(Canvas* c, int32_t x, int32_t y, size_t w, size_t h) {}
void elements_scrollbar(Canvas* c, size_t p, size_t t) {}
void elements_multiline_text_aligned(Canvas* c, int32_t x, int32_t y, Align h, Align v, const char* t) {}
void elements_scrollable_text_line_str(Canvas* c, int32_t x, int32_t y, int32_t w, const char* t, size_t s, bool e, bool r) {}

/* ---- nui screen ---- */
static NuiSurface surf;
static uint16_t fgc = 0x1234, bgc = 0x5678;
NuiSurface* nui_screen_begin(NuiTheme* t) {
    surf.px = fb + 14 * 320; surf.w = 320; surf.h = 156; surf.stride = 320;
    nui_theme_from_colors(t, fgc, bgc);
    return &surf;
}
void nui_screen_end(void) {}
bool nui_screen_is_enabled(void) { return true; }
void nui_screen_set_enabled(bool e) {}

/* ---- furi / hal ---- */
void* stub_record(const char* n) {
    static NotificationApp app;
    static int init;
    if(!init) { init = 1; app.settings.ui_color_index = 34; app.settings.ui_fg_color_index = 35; app.settings.display_brightness = 1; app.settings.night_shift = 1; app.settings.display_off_delay_ms = 30000; app.ui_scale_mode = 0; }
    if(!strcmp(n, "notification")) return &app;
    return (void*)1;
}
FuriTimer* furi_timer_alloc(FuriTimerCallback cb, FuriTimerType t, void* ctx) { return malloc(1); }
void furi_timer_free(FuriTimer* t) { free(t); }
FuriStatus furi_timer_start(FuriTimer* t, uint32_t x) { return 0; }
FuriStatus furi_timer_stop(FuriTimer* t) { return 0; }
uint32_t furi_timer_is_running(FuriTimer* t) { return 0; }
uint32_t furi_ms_to_ticks(uint32_t x) { return x; }
uint16_t furi_hal_display_get_h_res(void) { return 320; }
uint16_t furi_hal_display_get_v_res(void) { return 170; }
void furi_hal_display_set_fg_color(uint16_t c) { fgc = c; }
void furi_hal_display_set_bg_color(uint16_t c) { bgc = c; }
uint16_t furi_hal_display_get_fg_color(void) { return fgc; }
size_t furi_hal_light_pixel_count(void) { return 0; }
bool furi_hal_rtc_is_flag_set(int f) { return false; }
void notification_message(NotificationApp* a, const NotificationSequence* s) {}
void notification_message_save_settings(NotificationApp* a) {}
void notification_apply_ui_color(NotificationApp* a) {
    /* mimic real apply */
    extern void real_apply(NotificationApp*); real_apply(a);
}
void notification_apply_led_color(NotificationApp* a) {}
void notification_set_ui_scale_mode(NotificationApp* a, uint8_t m) {}
void notification_set_ui_native_menus(NotificationApp* a, bool n) {}
void night_shift_timer_start(NotificationApp* a) {}
void night_shift_timer_stop(NotificationApp* a) {}
bool momentum_settings_get_hd_statusbar(void) { return true; }
void momentum_settings_set_hd_statusbar(bool b) {}
void momentum_settings_save(void) {}
const NotificationSequence sequence_display_backlight_force_on, sequence_display_backlight_on;
const NotificationMessage message_note_c5, message_delay_100, message_sound_off;
int32_t theme_settings_app(void* p);
const char* g_out = NULL;
int main(int argc, char** argv) { if(argc > 1) g_out = argv[1]; theme_settings_app(NULL); return 0; }

static void script(void) {
    shot("t01_theme_liste");
    press(InputKeyOk); shot("t02_galerie_n8");          /* gallery at N8 Night */
    press(InputKeyDown); press(InputKeyDown); press(InputKeyDown); shot("t03_galerie_ember");
    press(InputKeyDown); shot("t04_galerie_violet");
    press(InputKeyDown); press(InputKeyDown); shot("t05_galerie_daylight");
    press(InputKeyDown); shot("t06_galerie_terminal");
    press(InputKeyBack); shot("t07_zurueck_unveraendert");
    press(InputKeyDown); press(InputKeyDown); press(InputKeyDown); press(InputKeyOk); shot("t08_farbwaehler");
    press(InputKeyOk); for(int i=0;i<8;i++) press(InputKeyUp); shot("t09_farbwaehler_bearbeiten");
    press(InputKeyOk); press(InputKeyDown); press(InputKeyDown); press(InputKeyDown); shot("t10_farbwaehler_save");
    press(InputKeyBack);
    /* every profile in the gallery, from Classic on */
    press(InputKeyUp); press(InputKeyUp); press(InputKeyUp); press(InputKeyOk);
    for(int i = 0; i < 2; i++) press(InputKeyUp);
    for(int i = 0; i < 12; i++) { char n[32]; snprintf(n, sizeof n, "g%02d_profil", i + 1); shot(n); press(InputKeyDown); }
    press(InputKeyBack);
}
