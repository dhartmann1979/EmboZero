#include "canvas_i.h"
#include "icon_animation_i.h"

#include <furi.h>
#include <furi_hal.h>
#include <stdint.h>
#include <string.h>
#include <u8g2_glue.h>
#include <nui_screen.h>
#include <hdc.h>
#include <hdc_app.h>

/* ---- HD canvas glue ----------------------------------------------------
 * Every drawing call also goes to the HD canvas (hd_canvas/hdc.c), which
 * redraws it in the panel's resolution. Operations without a vector form
 * (bitmaps, custom fonts, vertical text) are drawn once more by u8g2 into a
 * scratch tile buffer and scaled up from there with smoothed edges. */
static uint8_t canvas_hd_scratch_buf[128 * 64 / 8];

static inline HdcMode canvas_hd_mode(const Canvas* canvas) {
    return (HdcMode)canvas->fb.draw_color;
}

static inline bool canvas_hd_on(const Canvas* canvas) {
    return hdc_mirroring() && canvas->orientation == CanvasOrientationHorizontal;
}

bool canvas_hd_native_begin(Canvas* canvas, int32_t* ox, int32_t* oy) {
    if(!canvas_hd_on(canvas)) return false;
    hdc_suspend(true);
    if(ox) *ox = (int32_t)canvas->offset_x;
    if(oy) *oy = (int32_t)canvas->offset_y;
    return true;
}

void canvas_hd_native_end(Canvas* canvas) {
    UNUSED(canvas);
    hdc_suspend(false);
}

uint8_t canvas_hd_color(const Canvas* canvas) {
    return canvas->fb.draw_color;
}

typedef struct {
    uint8_t* buf;
    uint8_t color;
    uint8_t transparency;
} CanvasHdSaved;

static CanvasHdSaved canvas_hd_scratch_begin(Canvas* canvas) {
    CanvasHdSaved saved = {
        .buf = canvas->fb.tile_buf_ptr,
        .color = canvas->fb.draw_color,
        .transparency = canvas->fb.bitmap_transparency,
    };
    memset(canvas_hd_scratch_buf, 0, sizeof(canvas_hd_scratch_buf));
    canvas->fb.tile_buf_ptr = canvas_hd_scratch_buf;
    canvas->fb.draw_color = 1;
    canvas->fb.bitmap_transparency = 1;
    return saved;
}

static void canvas_hd_scratch_end(
    Canvas* canvas,
    CanvasHdSaved saved,
    int32_t x,
    int32_t y,
    int32_t w,
    int32_t h,
    bool opaque) {
    canvas->fb.tile_buf_ptr = saved.buf;
    canvas->fb.draw_color = saved.color;
    canvas->fb.bitmap_transparency = saved.transparency;
    hdc_mono_region((HdcMode)saved.color, canvas_hd_scratch_buf, x, y, w, h, opaque);
}

/* Text that the HD fonts cannot draw: render it with u8g2 into the scratch
 * buffer and scale that up. */
static void canvas_hd_text_fallback(Canvas* canvas, int32_t x, int32_t y, const char* str) {
    const int32_t asc = u8g2_GetAscent(&canvas->fb);
    const int32_t desc = u8g2_GetDescent(&canvas->fb);
    const int32_t maxh = u8g2_GetMaxCharHeight(&canvas->fb);
    const int32_t w = u8g2_GetUTF8Width(&canvas->fb, str);
    CanvasHdSaved saved = canvas_hd_scratch_begin(canvas);
    u8g2_DrawUTF8(&canvas->fb, x, y, str);
    if(canvas->fb.font_decode.dir == 0) {
        canvas_hd_scratch_end(canvas, saved, x - 1, y - asc - 2, w + 2, asc - desc + 4, false);
    } else {
        /* rotated text: just take a generous square around the origin */
        const int32_t r = (w > maxh ? w : maxh) + 2;
        canvas_hd_scratch_end(canvas, saved, x - r, y - r, 2 * r, 2 * r, false);
    }
}

static void canvas_draw_hd_bitmap(
    Canvas* canvas,
    int32_t x,
    int32_t y,
    size_t width,
    size_t height,
    const uint8_t* bitmap,
    IconRotation rotation);

static void canvas_hd_text(
    Canvas* canvas,
    int32_t x,
    int32_t y,
    int32_t mono_w,
    HdcAlign align,
    const char* str) {
    if(!canvas_hd_on(canvas)) return;
    if(canvas->hd_font >= 0 && canvas->fb.font_decode.dir == 0 &&
       hdc_text_supported((HdcFont)canvas->hd_font, str)) {
        hdc_text(canvas_hd_mode(canvas), (HdcFont)canvas->hd_font, x, y, mono_w, align, str);
    } else {
        canvas_hd_text_fallback(canvas, x, y, str);
    }
}

const CanvasFontParameters canvas_font_params[FontTotalNumber] = {
    [FontPrimary] = {.leading_default = 12, .leading_min = 11, .height = 8, .descender = 2},
    [FontSecondary] = {.leading_default = 11, .leading_min = 9, .height = 7, .descender = 2},
    [FontKeyboard] = {.leading_default = 11, .leading_min = 9, .height = 7, .descender = 2},
    [FontBigNumbers] = {.leading_default = 18, .leading_min = 16, .height = 15, .descender = 0},
    [FontBatteryPercent] = {.leading_default = 11, .leading_min = 9, .height = 6, .descender = 0},
};

Canvas* canvas_init(void) {
    Canvas* canvas = malloc(sizeof(Canvas));
    canvas->compress_icon = compress_icon_alloc(ICON_DECOMPRESSOR_BUFFER_SIZE);

    // Initialize mutex
    canvas->mutex = furi_mutex_alloc(FuriMutexTypeNormal);

    // Initialize callback array
    CanvasCallbackPairArray_init(canvas->canvas_callback_pair);

    // Setup u8g2 - use ESP32 glue callbacks
    u8g2_Setup_st756x_flipper(&canvas->fb, U8G2_R0, u8x8_hw_spi_esp32, u8g2_gpio_and_delay_esp32);
    canvas->orientation = CanvasOrientationHorizontal;
    hdc_sprites_init();
    canvas->hd_font = FontSecondary;
    // Initialize display
    u8g2_InitDisplay(&canvas->fb);
    // Wake up display
    u8g2_SetPowerSave(&canvas->fb, 0);

    // Clear buffer and send to device
    canvas_clear(canvas);
    canvas_commit(canvas);

    return canvas;
}

void canvas_free(Canvas* canvas) {
    furi_check(canvas);
    compress_icon_free(canvas->compress_icon);
    CanvasCallbackPairArray_clear(canvas->canvas_callback_pair);
    furi_mutex_free(canvas->mutex);
    free(canvas);
}

static void canvas_lock(Canvas* canvas) {
    furi_assert(canvas);
    furi_check(furi_mutex_acquire(canvas->mutex, FuriWaitForever) == FuriStatusOk);
}

static void canvas_unlock(Canvas* canvas) {
    furi_assert(canvas);
    furi_check(furi_mutex_release(canvas->mutex) == FuriStatusOk);
}

void canvas_reset(Canvas* canvas) {
    furi_check(canvas);

    canvas_clear(canvas);

    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontSecondary);
    canvas_set_font_direction(canvas, CanvasDirectionLeftToRight);
}

void canvas_commit(Canvas* canvas) {
    furi_check(canvas);
    u8g2_SendBuffer(&canvas->fb);

    // Send framebuffer to physical display
    uint8_t* buf = u8g2_GetBufferPtr(&canvas->fb);
    size_t buf_size = canvas_get_buffer_size(canvas);

    /* Classic mono screens get the profile's colour background under their
     * ink when the native look is on (views that paint the backdrop
     * themselves have already requested it). */
    if(!furi_hal_display_backdrop_is_requested()) nui_screen_background_frame();

    if(hdc_frame_valid() && canvas->orientation == CanvasOrientationHorizontal &&
       furi_hal_display_hd_available()) {
        size_t n = 0;
        const HdcSprite* sp = hdc_placed_sprites(&n);
        FuriHalDisplayHdSprite out[FURI_HAL_DISPLAY_HD_SPRITES_MAX];
        if(n > FURI_HAL_DISPLAY_HD_SPRITES_MAX) n = FURI_HAL_DISPLAY_HD_SPRITES_MAX;
        for(size_t i = 0; i < n; i++) {
            out[i] = (FuriHalDisplayHdSprite){
                sp[i].rgb, sp[i].alpha, sp[i].x, sp[i].y, sp[i].w, sp[i].h};
        }
        furi_hal_display_hd_set_sprites(out, n);
        hdc_app_theme_commit();
        furi_hal_display_hd_set_opaque(hdc_accent_mask());
        furi_hal_display_commit_hd(hdc_coverage(), buf);
    } else {
        furi_hal_display_commit(buf, buf_size);
    }

    // Iterate over callbacks
    canvas_lock(canvas);
    for
        M_EACH(p, canvas->canvas_callback_pair, CanvasCallbackPairArray_t) {
            p->callback(
                canvas_get_buffer(canvas),
                canvas_get_buffer_size(canvas),
                canvas_get_orientation(canvas),
                p->context);
        }
    canvas_unlock(canvas);
}

uint8_t* canvas_get_buffer(Canvas* canvas) {
    furi_check(canvas);
    /* Someone draws into the raw buffer: the HD picture is no longer complete. */
    hdc_frame_invalidate();
    return u8g2_GetBufferPtr(&canvas->fb);
}

size_t canvas_get_buffer_size(const Canvas* canvas) {
    furi_check(canvas);
    return u8g2_GetBufferTileWidth(&canvas->fb) * u8g2_GetBufferTileHeight(&canvas->fb) * 8;
}

void canvas_frame_set(
    Canvas* canvas,
    int32_t offset_x,
    int32_t offset_y,
    size_t width,
    size_t height) {
    furi_check(canvas);
    canvas->offset_x = offset_x;
    canvas->offset_y = offset_y;
    canvas->width = width;
    canvas->height = height;
}

size_t canvas_width(const Canvas* canvas) {
    furi_check(canvas);
    return canvas->width;
}

size_t canvas_height(const Canvas* canvas) {
    furi_check(canvas);
    return canvas->height;
}

size_t canvas_current_font_height(const Canvas* canvas) {
    furi_check(canvas);
    size_t font_height = u8g2_GetMaxCharHeight(&canvas->fb);

    if(canvas->fb.font == u8g2_font_haxrcorp4089_tr) {
        font_height += 1;
    }

    return font_height;
}

size_t canvas_current_font_width(const Canvas* canvas) {
    furi_assert(canvas);
    return (size_t)u8g2_GetMaxCharWidth(&canvas->fb);
}

const CanvasFontParameters* canvas_get_font_params(const Canvas* canvas, Font font) {
    furi_check(canvas);
    furi_check(font < FontTotalNumber);
    return &canvas_font_params[font];
}

void canvas_clear(Canvas* canvas) {
    furi_check(canvas);
    u8g2_ClearBuffer(&canvas->fb);
    hdc_set_enabled(furi_hal_display_hd_available());
    hdc_frame_begin();
}

void canvas_set_color(Canvas* canvas, Color color) {
    furi_check(canvas);
    u8g2_SetDrawColor(&canvas->fb, color);
}

void canvas_set_font_direction(Canvas* canvas, CanvasDirection dir) {
    furi_check(canvas);
    u8g2_SetFontDirection(&canvas->fb, dir);
}

void canvas_invert_color(Canvas* canvas) {
    canvas->fb.draw_color = !canvas->fb.draw_color;
}

void canvas_set_font(Canvas* canvas, Font font) {
    furi_check(canvas);
    u8g2_SetFontMode(&canvas->fb, 1);
    canvas->hd_font = (font < FontTotalNumber) ? (int8_t)font : -1;
    if(font == FontPrimary) {
        u8g2_SetFont(&canvas->fb, u8g2_font_helvB08_tr);
    } else if(font == FontSecondary) {
        u8g2_SetFont(&canvas->fb, u8g2_font_haxrcorp4089_tr);
    } else if(font == FontKeyboard) {
        u8g2_SetFont(&canvas->fb, u8g2_font_profont11_mr);
    } else if(font == FontBigNumbers) {
        u8g2_SetFont(&canvas->fb, u8g2_font_profont22_tn);
    } else if(font == FontBatteryPercent) {
        u8g2_SetFont(&canvas->fb, u8g2_font_5x7_tr); //u8g2_font_micro_tr);
    } else {
        furi_crash();
    }
}

void canvas_set_custom_u8g2_font(Canvas* canvas, const uint8_t* font) {
    furi_check(canvas);
    u8g2_SetFontMode(&canvas->fb, 1);
    u8g2_SetFont(&canvas->fb, font);
    canvas->hd_font = -1;
}

void canvas_draw_str(Canvas* canvas, int32_t x, int32_t y, const char* str) {
    furi_check(canvas);
    if(!str) return;
    x += canvas->offset_x;
    y += canvas->offset_y;
    u8g2_DrawUTF8(&canvas->fb, x, y, str);
    canvas_hd_text(canvas, x, y, u8g2_GetUTF8Width(&canvas->fb, str), HdcAlignLeft, str);
}

void canvas_draw_str_aligned(
    Canvas* canvas,
    int32_t x,
    int32_t y,
    Align horizontal,
    Align vertical,
    const char* str) {
    furi_check(canvas);
    if(!str) return;
    x += canvas->offset_x;
    y += canvas->offset_y;

    const int32_t mono_w = u8g2_GetUTF8Width(&canvas->fb, str);
    HdcAlign hd_align = HdcAlignLeft;
    switch(horizontal) {
    case AlignLeft:
        break;
    case AlignRight:
        x -= mono_w;
        hd_align = HdcAlignRight;
        break;
    case AlignCenter:
        x -= (mono_w / 2);
        hd_align = HdcAlignCenter;
        break;
    default:
        furi_crash();
        break;
    }

    switch(vertical) {
    case AlignTop:
        y += u8g2_GetAscent(&canvas->fb);
        break;
    case AlignBottom:
        break;
    case AlignCenter:
        y += (u8g2_GetAscent(&canvas->fb) / 2);
        break;
    default:
        furi_crash();
        break;
    }

    u8g2_DrawUTF8(&canvas->fb, x, y, str);
    canvas_hd_text(canvas, x, y, mono_w, hd_align, str);
}

uint16_t canvas_string_width(Canvas* canvas, const char* str) {
    furi_check(canvas);
    if(!str) return 0;
    return u8g2_GetUTF8Width(&canvas->fb, str);
}

size_t canvas_glyph_width(Canvas* canvas, uint16_t symbol) {
    furi_check(canvas);
    return u8g2_GetGlyphWidth(&canvas->fb, symbol);
}

void canvas_draw_bitmap(
    Canvas* canvas,
    int32_t x,
    int32_t y,
    size_t width,
    size_t height,
    const uint8_t* compressed_bitmap_data) {
    furi_check(canvas);

    x += canvas->offset_x;
    y += canvas->offset_y;
    uint8_t* bitmap_data = NULL;
    compress_icon_decode(canvas->compress_icon, compressed_bitmap_data, &bitmap_data);
    canvas_draw_hd_bitmap(canvas, x, y, width, height, bitmap_data, IconRotation0);
}

static void canvas_draw_icon_animation_scaled(
    Canvas* canvas,
    int32_t x,
    int32_t y,
    int32_t width_scale,
    int32_t height_scale,
    IconAnimation* icon_animation) {
    furi_check(canvas);
    furi_check(icon_animation);
    furi_check(width_scale > 0 && height_scale > 0);
    furi_check(width_scale <= 100 && height_scale <= 100);

    x += canvas->offset_x;
    y += canvas->offset_y;
    uint8_t* icon_data = NULL;
    compress_icon_decode(
        canvas->compress_icon, icon_animation_get_data(icon_animation), &icon_data);
    const int32_t width = (icon_animation_get_width(icon_animation) * width_scale) / 100;
    const int32_t height = (icon_animation_get_height(icon_animation) * height_scale) / 100;
    canvas_draw_hd_bitmap(canvas, x, y, width, height, icon_data, IconRotation0);
}

void canvas_draw_icon_animation(
    Canvas* canvas,
    int32_t x,
    int32_t y,
    IconAnimation* icon_animation) {
    canvas_draw_icon_animation_scaled(canvas, x, y, 100, 100, icon_animation);
}

void canvas_draw_icon_animation_ex(
    Canvas* canvas,
    int32_t x,
    int32_t y,
    int32_t width_scale,
    int32_t height_scale,
    IconAnimation* icon_animation) {
    canvas_draw_icon_animation_scaled(
        canvas, x, y, width_scale, height_scale, icon_animation);
}

static void canvas_draw_u8g2_bitmap_int(
    u8g2_t* u8g2,
    u8g2_uint_t x,
    u8g2_uint_t y,
    u8g2_uint_t w,
    u8g2_uint_t h,
    bool mirror,
    bool rotation,
    const uint8_t* bitmap) {
    u8g2_uint_t blen;
    blen = w;
    blen += 7;
    blen >>= 3;

    if(rotation && !mirror) {
        x += w + 1;
    } else if(mirror && !rotation) {
        y += h - 1;
    }

    while(h > 0) {
        const uint8_t* b = bitmap;
        uint16_t len = w;
        uint16_t x0 = x;
        uint16_t y0 = y;
        uint8_t mask;
        uint8_t color = u8g2->draw_color;
        uint8_t ncolor = (color == 0 ? 1 : 0);
        mask = 1;

        while(len > 0) {
            if(u8x8_pgm_read(b) & mask) {
                u8g2->draw_color = color;
                u8g2_DrawHVLine(u8g2, x0, y0, 1, 0);
            } else if(u8g2->bitmap_transparency == 0) {
                u8g2->draw_color = ncolor;
                u8g2_DrawHVLine(u8g2, x0, y0, 1, 0);
            }

            if(rotation) {
                y0++;
            } else {
                x0++;
            }

            mask <<= 1;
            if(mask == 0) {
                mask = 1;
                b++;
            }
            len--;
        }

        u8g2->draw_color = color;
        bitmap += blen;

        if(mirror) {
            if(rotation) {
                x++;
            } else {
                y--;
            }
        } else {
            if(rotation) {
                x--;
            } else {
                y++;
            }
        }
        h--;
    }
}

void canvas_draw_u8g2_bitmap(
    u8g2_t* u8g2,
    int32_t x,
    int32_t y,
    size_t width,
    size_t height,
    const uint8_t* bitmap,
    IconRotation rotation) {
#ifdef U8G2_WITH_INTERSECTION
    if(u8g2_IsIntersection(u8g2, x, y, x + width, y + height) == 0) return;
#endif /* U8G2_WITH_INTERSECTION */

    switch(rotation) {
    case IconRotation0:
        canvas_draw_u8g2_bitmap_int(u8g2, x, y, width, height, 0, 0, bitmap);
        break;
    case IconRotation90:
        canvas_draw_u8g2_bitmap_int(u8g2, x, y, width, height, 0, 1, bitmap);
        break;
    case IconRotation180:
        canvas_draw_u8g2_bitmap_int(u8g2, x, y, width, height, 1, 0, bitmap);
        break;
    case IconRotation270:
        canvas_draw_u8g2_bitmap_int(u8g2, x, y, width, height, 1, 1, bitmap);
        break;
    default:
        break;
    }
}

/* Draw a bitmap into the mono buffer and, scaled up, into the HD canvas. */
static void canvas_draw_hd_bitmap(
    Canvas* canvas,
    int32_t x,
    int32_t y,
    size_t width,
    size_t height,
    const uint8_t* bitmap,
    IconRotation rotation) {
    canvas_draw_u8g2_bitmap(&canvas->fb, x, y, width, height, bitmap, rotation);
    if(!canvas_hd_on(canvas)) return;
    const bool opaque = canvas->fb.bitmap_transparency == 0;
    CanvasHdSaved saved = canvas_hd_scratch_begin(canvas);
    canvas_draw_u8g2_bitmap(&canvas->fb, x, y, width, height, bitmap, rotation);
    const bool turned = rotation == IconRotation90 || rotation == IconRotation270;
    const int32_t bw = turned ? (int32_t)height : (int32_t)width;
    const int32_t bh = turned ? (int32_t)width : (int32_t)height;
    /* u8g2's 90/270 paths start a pixel off; include a 2 px border */
    canvas_hd_scratch_end(
        canvas, saved, turned ? x - 2 : x, turned ? y - 2 : y, turned ? bw + 4 : bw,
        turned ? bh + 4 : bh, opaque && !turned);
}

void canvas_draw_icon_ex(
    Canvas* canvas,
    int32_t x,
    int32_t y,
    const Icon* icon,
    IconRotation rotation) {
    furi_check(canvas);
    furi_check(icon);

    x += canvas->offset_x;
    y += canvas->offset_y;
    uint8_t* icon_data = NULL;
    compress_icon_decode(canvas->compress_icon, icon_get_frame_data(icon, 0), &icon_data);
    canvas_draw_hd_bitmap(
        canvas, x, y, icon_get_width(icon), icon_get_height(icon), icon_data, rotation);
}

void canvas_draw_icon(Canvas* canvas, int32_t x, int32_t y, const Icon* icon) {
    furi_check(canvas);
    furi_check(icon);

    x += canvas->offset_x;
    y += canvas->offset_y;
    uint8_t* icon_data = NULL;
    compress_icon_decode(canvas->compress_icon, icon_get_frame_data(icon, 0), &icon_data);
    if(canvas_hd_on(canvas) && hdc_vicon(icon, canvas_hd_mode(canvas), x, y)) {
        /* drawn as vector shapes on the HD canvas (status bar icons) */
        canvas_draw_u8g2_bitmap(
            &canvas->fb, x, y, icon_get_width(icon), icon_get_height(icon), icon_data, IconRotation0);
        return;
    }
    if(canvas_hd_on(canvas) && hdc_sprite(icon, x, y)) {
        /* a colour sprite stands in for this icon on the HD canvas */
        canvas_draw_u8g2_bitmap(
            &canvas->fb, x, y, icon_get_width(icon), icon_get_height(icon), icon_data, IconRotation0);
        return;
    }
    canvas_draw_hd_bitmap(
        canvas, x, y, icon_get_width(icon), icon_get_height(icon), icon_data, IconRotation0);
}

void canvas_draw_dot(Canvas* canvas, int32_t x, int32_t y) {
    furi_check(canvas);
    x += canvas->offset_x;
    y += canvas->offset_y;
    u8g2_DrawPixel(&canvas->fb, x, y);
    if(canvas_hd_on(canvas)) hdc_dot(canvas_hd_mode(canvas), x, y);
}

void canvas_draw_box(Canvas* canvas, int32_t x, int32_t y, size_t width, size_t height) {
    furi_check(canvas);
    x += canvas->offset_x;
    y += canvas->offset_y;
    u8g2_DrawBox(&canvas->fb, x, y, width, height);
    if(canvas_hd_on(canvas)) hdc_box(canvas_hd_mode(canvas), x, y, width, height);
}

void canvas_draw_rbox(
    Canvas* canvas,
    int32_t x,
    int32_t y,
    size_t width,
    size_t height,
    size_t radius) {
    furi_check(canvas);
    x += canvas->offset_x;
    y += canvas->offset_y;
    u8g2_DrawRBox(&canvas->fb, x, y, width, height, radius);
    if(canvas_hd_on(canvas)) hdc_rbox(canvas_hd_mode(canvas), x, y, width, height, radius);
}

void canvas_draw_frame(Canvas* canvas, int32_t x, int32_t y, size_t width, size_t height) {
    furi_check(canvas);
    x += canvas->offset_x;
    y += canvas->offset_y;
    u8g2_DrawFrame(&canvas->fb, x, y, width, height);
    if(canvas_hd_on(canvas)) hdc_frame(canvas_hd_mode(canvas), x, y, width, height);
}

void canvas_draw_rframe(
    Canvas* canvas,
    int32_t x,
    int32_t y,
    size_t width,
    size_t height,
    size_t radius) {
    furi_check(canvas);
    x += canvas->offset_x;
    y += canvas->offset_y;
    u8g2_DrawRFrame(&canvas->fb, x, y, width, height, radius);
    if(canvas_hd_on(canvas)) hdc_rframe(canvas_hd_mode(canvas), x, y, width, height, radius);
}

void canvas_draw_line(Canvas* canvas, int32_t x1, int32_t y1, int32_t x2, int32_t y2) {
    furi_check(canvas);
    x1 += canvas->offset_x;
    y1 += canvas->offset_y;
    x2 += canvas->offset_x;
    y2 += canvas->offset_y;
    u8g2_DrawLine(&canvas->fb, x1, y1, x2, y2);
    if(canvas_hd_on(canvas)) hdc_line(canvas_hd_mode(canvas), x1, y1, x2, y2);
}

void canvas_draw_circle(Canvas* canvas, int32_t x, int32_t y, size_t radius) {
    furi_check(canvas);
    x += canvas->offset_x;
    y += canvas->offset_y;
    u8g2_DrawCircle(&canvas->fb, x, y, radius, U8G2_DRAW_ALL);
    if(canvas_hd_on(canvas)) hdc_circle(canvas_hd_mode(canvas), x, y, radius);
}

void canvas_draw_disc(Canvas* canvas, int32_t x, int32_t y, size_t radius) {
    furi_check(canvas);
    x += canvas->offset_x;
    y += canvas->offset_y;
    u8g2_DrawDisc(&canvas->fb, x, y, radius, U8G2_DRAW_ALL);
    if(canvas_hd_on(canvas)) hdc_disc(canvas_hd_mode(canvas), x, y, radius);
}

void canvas_draw_triangle(
    Canvas* canvas,
    int32_t x,
    int32_t y,
    size_t base,
    size_t height,
    CanvasDirection dir) {
    furi_check(canvas);
    if(dir == CanvasDirectionBottomToTop) {
        canvas_draw_line(canvas, x - base / 2, y, x + base / 2, y);
        canvas_draw_line(canvas, x - base / 2, y, x, y - height + 1);
        canvas_draw_line(canvas, x, y - height + 1, x + base / 2, y);
    } else if(dir == CanvasDirectionTopToBottom) {
        canvas_draw_line(canvas, x - base / 2, y, x + base / 2, y);
        canvas_draw_line(canvas, x - base / 2, y, x, y + height - 1);
        canvas_draw_line(canvas, x, y + height - 1, x + base / 2, y);
    } else if(dir == CanvasDirectionRightToLeft) {
        canvas_draw_line(canvas, x, y - base / 2, x, y + base / 2);
        canvas_draw_line(canvas, x, y - base / 2, x - height + 1, y);
        canvas_draw_line(canvas, x - height + 1, y, x, y + base / 2);
    } else if(dir == CanvasDirectionLeftToRight) {
        canvas_draw_line(canvas, x, y - base / 2, x, y + base / 2);
        canvas_draw_line(canvas, x, y - base / 2, x + height - 1, y);
        canvas_draw_line(canvas, x + height - 1, y, x, y + base / 2);
    }
}

void canvas_draw_xbm(
    Canvas* canvas,
    int32_t x,
    int32_t y,
    size_t width,
    size_t height,
    const uint8_t* bitmap) {
    furi_check(canvas);
    canvas_draw_xbm_ex(canvas, x, y, width, height, IconRotation0, bitmap);
}

void canvas_draw_xbm_ex(
    Canvas* canvas,
    int32_t x,
    int32_t y,
    size_t width,
    size_t height,
    IconRotation rotation,
    const uint8_t* bitmap_data) {
    furi_check(canvas);
    x += canvas->offset_x;
    y += canvas->offset_y;
    canvas_draw_hd_bitmap(canvas, x, y, width, height, bitmap_data, rotation);
}

void canvas_draw_glyph(Canvas* canvas, int32_t x, int32_t y, uint16_t ch) {
    furi_check(canvas);
    x += canvas->offset_x;
    y += canvas->offset_y;
    u8g2_DrawGlyph(&canvas->fb, x, y, ch);
    if(canvas_hd_on(canvas)) {
        char s[4] = {0};
        if(ch < 0x80) {
            s[0] = (char)ch;
        } else if(ch < 0x800) {
            s[0] = (char)(0xC0 | (ch >> 6));
            s[1] = (char)(0x80 | (ch & 0x3F));
        } else {
            s[0] = (char)(0xE0 | (ch >> 12));
            s[1] = (char)(0x80 | ((ch >> 6) & 0x3F));
            s[2] = (char)(0x80 | (ch & 0x3F));
        }
        canvas_hd_text(canvas, x, y, u8g2_GetGlyphWidth(&canvas->fb, ch), HdcAlignLeft, s);
    }
}

void canvas_draw_icon_bitmap(
    Canvas* canvas,
    uint8_t x,
    uint8_t y,
    int16_t w,
    int16_t h,
    const Icon* icon) {
    furi_assert(canvas);
    furi_assert(icon);

    x += canvas->offset_x;
    y += canvas->offset_y;
    uint8_t* icon_data = NULL;
    compress_icon_decode(canvas->compress_icon, icon_get_frame_data(icon, 0), &icon_data);
    u8g2_DrawXBM(&canvas->fb, x, y, w, h, icon_data);
    if(canvas_hd_on(canvas)) {
        const bool opaque = canvas->fb.bitmap_transparency == 0;
        CanvasHdSaved saved = canvas_hd_scratch_begin(canvas);
        u8g2_DrawXBM(&canvas->fb, x, y, w, h, icon_data);
        canvas_hd_scratch_end(canvas, saved, x, y, w, h, opaque);
    }
}

void canvas_set_bitmap_mode(Canvas* canvas, bool alpha) {
    u8g2_SetBitmapMode(&canvas->fb, alpha ? 1 : 0);
}

void canvas_set_orientation(Canvas* canvas, CanvasOrientation orientation) {
    furi_check(canvas);
    const u8g2_cb_t* rotate_cb = NULL;
    bool need_swap = false;
    if(canvas->orientation != orientation) {
        switch(orientation) {
        case CanvasOrientationHorizontal:
            need_swap = canvas->orientation == CanvasOrientationVertical ||
                        canvas->orientation == CanvasOrientationVerticalFlip;
            rotate_cb = U8G2_R0;
            break;
        case CanvasOrientationHorizontalFlip:
            need_swap = canvas->orientation == CanvasOrientationVertical ||
                        canvas->orientation == CanvasOrientationVerticalFlip;
            rotate_cb = U8G2_R2;
            break;
        case CanvasOrientationVertical:
            need_swap = canvas->orientation == CanvasOrientationHorizontal ||
                        canvas->orientation == CanvasOrientationHorizontalFlip;
            rotate_cb = U8G2_R3;
            break;
        case CanvasOrientationVerticalFlip:
            need_swap = canvas->orientation == CanvasOrientationHorizontal ||
                        canvas->orientation == CanvasOrientationHorizontalFlip;
            rotate_cb = U8G2_R1;
            break;
        default:
            furi_crash();
        }

        if(need_swap) FURI_SWAP(canvas->width, canvas->height);
        u8g2_SetDisplayRotation(&canvas->fb, rotate_cb);
        canvas->orientation = orientation;
    }
}

CanvasOrientation canvas_get_orientation(const Canvas* canvas) {
    return canvas->orientation;
}

void canvas_add_framebuffer_callback(Canvas* canvas, CanvasCommitCallback callback, void* context) {
    furi_check(canvas);

    const CanvasCallbackPair p = {callback, context};

    canvas_lock(canvas);
    furi_check(!CanvasCallbackPairArray_count(canvas->canvas_callback_pair, p));
    CanvasCallbackPairArray_push_back(canvas->canvas_callback_pair, p);
    canvas_unlock(canvas);
}

void canvas_remove_framebuffer_callback(
    Canvas* canvas,
    CanvasCommitCallback callback,
    void* context) {
    furi_check(canvas);

    const CanvasCallbackPair p = {callback, context};

    canvas_lock(canvas);
    furi_check(CanvasCallbackPairArray_count(canvas->canvas_callback_pair, p) == 1);
    CanvasCallbackPairArray_remove_val(canvas->canvas_callback_pair, p);
    canvas_unlock(canvas);
}
