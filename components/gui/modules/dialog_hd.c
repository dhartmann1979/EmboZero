#include "dialog_hd.h"
#include "../icon_i.h"
#include <nui_screen.h>
#include <hdc.h>
#include <math.h>

bool dialog_hd_draw(Canvas* canvas, NuiDialog* d, const Icon* icon) {
    NuiTheme theme;
    NuiSurface* surface = nui_screen_begin(&theme);
    if(!surface) return false;
    float ox, oy, sx, sy;
    hdc_get_geometry(&ox, &oy, &sx, &sy);
    if(icon) {
        const uint16_t* rgb;
        const uint8_t* alpha;
        uint16_t w, h;
        if(hdc_sprites_get(icon, &rgb, &alpha, &w, &h)) {
            d->pic_rgb = rgb;
            d->pic_alpha = alpha;
            d->pic_w = w;
            d->pic_h = h;
        } else {
            d->pic_ext_w = (int)(icon_get_width(icon) * sx + 0.5f);
            d->pic_ext_h = (int)(icon_get_height(icon) * sy + 0.5f);
        }
    }
    canvas_clear(canvas);
    nui_dialog_draw(surface, &theme, d);
    if(icon && d->pic_out_x >= 0) {
        /* surface pixel -> mono pixel of the HD canvas */
        const int top = nui_screen_top();
        const int mx = (int)lroundf((d->pic_out_x - ox) / sx);
        const int my = (int)lroundf((d->pic_out_y + top - oy) / sy);
        canvas_set_color(canvas, ColorBlack);
        canvas_draw_icon(canvas, mx, my, icon);
    }
    nui_screen_end();
    return true;
}
