#include <nui.h>
#include <furi_hal_display.h>
#include <furi.h>
#include <u8g2.h>
#include <stdio.h>
static const u8x8_display_info_t info = {
    .chip_enable_level = 0, .chip_disable_level = 1, .post_chip_enable_wait_ns = 0,
    .pre_chip_disable_wait_ns = 0, .reset_pulse_width_ms = 1, .post_reset_wait_ms = 1,
    .sda_setup_time_ns = 0, .sck_pulse_width_ns = 0, .sck_clock_hz = 1000000UL, .spi_mode = 0,
    .i2c_bus_clock_100kHz = 4, .data_setup_time_ns = 0, .write_pulse_width_ns = 0,
    .tile_width = 16, .tile_height = 8, .default_x_offset = 0, .flipmode_x_offset = 0,
    .pixel_width = 128, .pixel_height = 64};
static uint8_t dcb(u8x8_t* u8x8, uint8_t msg, uint8_t a, void* p) {
    (void)a; (void)p;
    if(msg == U8X8_MSG_DISPLAY_SETUP_MEMORY) u8x8_d_helper_display_setup_memory(u8x8, &info);
    return 1;
}
static uint8_t nop(u8x8_t* u8x8, uint8_t msg, uint8_t a, void* p) { (void)u8x8;(void)msg;(void)a;(void)p; return 1; }
uint8_t u8x8_hw_spi_esp32(u8x8_t* u8x8, uint8_t msg, uint8_t arg_int, void* arg_ptr) { return nop(u8x8,msg,arg_int,arg_ptr); }
uint8_t u8g2_gpio_and_delay_esp32(u8x8_t* u8x8, uint8_t msg, uint8_t arg_int, void* arg_ptr) { return nop(u8x8,msg,arg_int,arg_ptr); }
void u8g2_Setup_st756x_flipper(u8g2_t* u8g2, const u8g2_cb_t* rotation, u8x8_msg_cb byte_cb, u8x8_msg_cb g) {
    uint8_t th; uint8_t* buf;
    u8g2_SetupDisplay(u8g2, dcb, u8x8_cad_001, byte_cb, g);
    buf = u8g2_m_16_8_f(&th);
    u8g2_SetupBuffer(u8g2, buf, th, u8g2_ll_hvline_vertical_top_lsb, rotation);
}
/* display stubs: dump frames */
#include <hdc.h>
static int bd_req = 0;
bool furi_hal_display_backdrop_is_requested(void) { return bd_req; }
const char* g_out = "out";
int g_frame = 0;
static void dump(const uint8_t* mono, const uint8_t* cov) {
    char fn[256];
    snprintf(fn, sizeof fn, "%s_mono.pbm", g_out);
    FILE* f = fopen(fn, "wb"); fprintf(f, "P5\n128 64\n255\n");
    for(int y=0;y<64;y++) for(int x=0;x<128;x++) fputc(((mono[(y>>3)*128+x]>>(y&7))&1)?255:0, f);
    fclose(f);
    if(cov) { snprintf(fn, sizeof fn, "%s_hd.pgm", g_out); f = fopen(fn, "wb"); fprintf(f, "P5\n320 170\n255\n"); fwrite(cov,1,320*170,f); fclose(f); }
}
void furi_hal_display_commit(const uint8_t* data, uint32_t size) { (void)size; dump(data, NULL); }
bool furi_hal_display_hd_available(void) { return true; }
static const uint8_t* th_mask; static int th_on;
void furi_hal_display_hd_set_theme(const uint8_t* mask, bool on, uint16_t ink, uint16_t accent) { (void)ink; (void)accent; th_mask = mask; th_on = on; }
uint16_t furi_hal_display_get_fg_color(void) { return 0x2210; }
uint16_t furi_hal_display_get_bg_color(void) { return 0x45f4; }
bool nui_screen_is_enabled(void) { return true; }
void furi_hal_display_commit_hd(const uint8_t* cov, const uint8_t* mono) {
    dump(mono, cov);
    if(th_on && th_mask) { char fn[256]; snprintf(fn, sizeof fn, "%s_acc.pgm", g_out); FILE* f = fopen(fn, "wb"); fprintf(f, "P5\n320 170\n255\n"); for(int i=0;i<320*170;i++) fputc(th_mask[i]?255:0,f); fclose(f); }
    th_mask = NULL; th_on = 0;
}
#include <assets_icons.h>
static FILE* spr_log;
static struct { const void* icon; const char* name; } reg[32];
static int reg_n = 0;
void hdc_sprites_register(const void* icon, const char* name) { if(reg_n < 32) { reg[reg_n].icon = icon; reg[reg_n].name = name; reg_n++; } }
static bool spr_hook(const void* icon, int x, int y) {
    const char* n = NULL;
    if(icon == &I_DolphinSaved_92x58) n = "DolphinSaved_92x58";
    else if(icon == &I_Scanning_123x52) n = "Scanning_123x52";
    else if(icon == &I_NFC_manual_60x50) n = "NFC_manual_60x50";
    else if(icon == &I_WarningDolphin_45x42) n = "WarningDolphin_45x42";
    for(int i = 0; !n && i < reg_n; i++)
        if(reg[i].icon == icon) n = reg[i].name;
    if(!n) return false;
    char fn[256]; snprintf(fn, sizeof fn, "%s_sprites.txt", g_out);
    FILE* f = fopen(fn, "a"); fprintf(f, "%s %d %d\n", n, x, y); fclose(f);
    return true;
}
void glue_sprites_on(void) { hdc_set_sprite_hook(spr_hook); }
/* The firmware's SD sprite set is not part of the host build. */
void hdc_sprites_init(void) {}
void furi_hal_display_hd_set_sprites(const FuriHalDisplayHdSprite* s, size_t n) { (void)s; (void)n; }
NuiSurface* nui_screen_begin(NuiTheme* t) { (void)t; return NULL; }
void nui_screen_end(void) {}
void furi_hal_display_hd_set_opaque(const uint8_t* mask) { (void)mask; }
bool furi_hal_display_backdrop_claim(uint32_t owner) { (void)owner; return false; }
uint16_t furi_hal_display_topbar_height(void) { return 0; }
void furi_hal_display_topbar_set(const uint16_t* px, uint16_t h) { (void)px; (void)h; }
void furi_hal_display_topbar_invalidate(void) {}
