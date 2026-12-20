/* hd_toast.c on the PC: the card is composited into the n8shots frame. */
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>
#include <furi_hal_display.h>
extern uint16_t n8_toast_field, n8_toast_ink;
static const uint16_t* t_rgb; static const uint8_t* t_a; static int t_w, t_h, t_x, t_y;
bool hdc_frame_valid(void) { return true; }
bool furi_hal_display_hd_available(void) { return true; }
uint16_t furi_hal_display_get_fg_color(void) { return n8_toast_field; }
uint16_t furi_hal_display_get_bg_color(void) { return n8_toast_ink; }
uint16_t furi_hal_display_topbar_height(void) { return 14; }
uint16_t furi_hal_display_get_v_res(void) { return 170; }
uint16_t furi_hal_display_get_h_res(void) { return 320; }
bool hdc_app_theme_active(void) { return false; }
uint16_t hdc_app_theme_accent(void) { return 0; }
bool hdc_place_sprite_px(const uint16_t* rgb, const uint8_t* alpha, int w, int h, int px, int py) {
    t_rgb = rgb; t_a = alpha; t_w = w; t_h = h; t_x = px; t_y = py; return true;
}
#include "../../../components/gui/modules/hd_toast.c"
void n8_toast_composite(uint16_t* fb) {
    for(int y = 0; y < t_h; y++)
        for(int x = 0; x < t_w; x++) {
            const uint8_t a = t_a[y * t_w + x];
            uint16_t* p = &fb[(t_y + y) * 320 + t_x + x];
            if(a) *p = a == 255 ? t_rgb[y * t_w + x] : nui_mix(*p, t_rgb[y * t_w + x], a);
        }
}
#include <stdio.h>
void n8_toast_debug(void){ printf("w%d h%d a_center=%d a00=%d\n",t_w,t_h,t_a[(t_h/2)*t_w+t_w/2],t_a[0]); }
void n8_toast_dump(const char* fn){ FILE* f=fopen(fn,"wb"); fprintf(f,"P6\n%d %d\n255\n",t_w,t_h); for(int i=0;i<t_w*t_h;i++){uint16_t c=(uint16_t)((t_rgb[i]<<8)|(t_rgb[i]>>8)); fputc(((c>>11)&31)*255/31,f);fputc(((c>>5)&63)*255/63,f);fputc((c&31)*255/31,f);} fclose(f);}
