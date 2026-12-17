/* Desktop status bar as gui.c draws it (battery, clock, SD, BT, lock, wifi). */
#include <furi.h>
#include <canvas_i.h>
#include <assets_icons.h>
#include <hdc.h>
static void slot(Canvas* c, int x, int w) {
    canvas_frame_set(c, x - 1, 1, w + 2, 10);
    canvas_set_color(c, ColorWhite);
    canvas_draw_box(c, 0, 0, canvas_width(c), canvas_height(c));
    canvas_set_color(c, ColorBlack);
    canvas_frame_set(c, x, 2, w, 8);
}
static void group(Canvas* c, int x, int w) {
    bool hd = hdc_mirroring();
    if(hd) hdc_suspend(true);
    canvas_frame_set(c, x, 0, w, 13);
    canvas_draw_rframe(c, 0, 0, canvas_width(c), canvas_height(c), 1);
    canvas_draw_line(c, canvas_width(c) - 2, 1, canvas_width(c) - 2, canvas_height(c) - 2);
    canvas_draw_line(c, 1, canvas_height(c) - 2, canvas_width(c) - 2, canvas_height(c) - 2);
    if(hd) { hdc_suspend(false); hdc_v_rrect(HdcSet, x + 0.3f, 0.3f, w - 0.6f, 13 - 1.6f, 4.0f, 1.3f, 150); }
}
static void wifi(Canvas* c, bool full) {
    int32_t ox, oy;
    bool hd = canvas_hd_native_begin(c, &ox, &oy);
    canvas_draw_dot(c, 3, 6);
    if(hd) {
        const float cx = ox + 4.0f, cy = oy + 6.9f, a0 = -3.14159265f * 0.75f, a1 = -3.14159265f * 0.25f;
        hdc_v_disc(HdcSet, cx, cy, 0.85f, 255);
        hdc_v_arc(HdcSet, cx, cy, 2.6f, a0, a1, 2.0f, 255);
        hdc_v_arc(HdcSet, cx, cy, 4.6f, a0, a1, 2.0f, full ? 255 : 70);
        hdc_v_arc(HdcSet, cx, cy, 6.6f, a0, a1, 2.0f, full ? 255 : 70);
        canvas_hd_native_end(c);
    }
}
void scr_status(Canvas* c, int variant) {
    int x = 127, used = 0;
    x -= 28; used += 28; slot(c, x, 26);
    canvas_draw_icon(c, 0, 0, &I_Battery_26x8);
    canvas_set_font(c, FontBatteryPercent);
    if(variant == 0) {
        canvas_draw_box(c, 1, 1, 22, 6);
        canvas_set_color(c, ColorWhite);
        canvas_draw_str_aligned(c, 11, 4, AlignCenter, AlignCenter, "87");
    } else {
        canvas_set_bitmap_mode(c, 1);
        canvas_draw_box(c, 1, 1, 22, 6);
        canvas_draw_icon(c, 2, -1, &I_Charging_lightning_9x10);
        canvas_set_color(c, ColorWhite);
        canvas_draw_icon(c, 2, -1, &I_Charging_lightning_mask_9x10);
        canvas_draw_str_aligned(c, 16, 4, AlignCenter, AlignCenter, "42");
        canvas_set_bitmap_mode(c, 0);
    }
    canvas_set_color(c, ColorBlack);
    canvas_set_font(c, FontPrimary);
    int cw = canvas_string_width(c, "17:42") - 1;
    x -= cw + 2; used += cw + 2; slot(c, x, cw);
    canvas_draw_str_aligned(c, 0, 8, AlignLeft, AlignBottom, "17:42");
    group(c, 127 - 3 - used + 2, used + 1);
    x = 2;
    slot(c, x, 11); canvas_draw_icon(c, 0, 0, variant ? &I_SDcardFail_11x8 : &I_SDcardMounted_11x8); x += 13;
    if(variant) { slot(c, x, 16); canvas_draw_icon(c, 0, 0, &I_Bluetooth_Connected_16x8); x += 18; }
    else { slot(c, x, 5); canvas_draw_icon(c, 0, 0, &I_Bluetooth_Idle_5x8); x += 7; }
    slot(c, x, 8); wifi(c, variant); x += 10;
    slot(c, x, 7); canvas_draw_icon(c, 0, 0, &I_Lock_7x8); x += 9;
    slot(c, x, 8); canvas_draw_icon(c, 0, 0, &I_Muted_8x8); x += 10;
    slot(c, x, 7); canvas_draw_icon(c, 0, 0, variant ? &I_Rpc_active_7x8 : &I_BLE_beacon_7x8); x += 9;
    slot(c, x, 9); canvas_draw_icon(c, 0, 0, &I_Hidden_window_9x8); x += 11;
    group(c, 0, x + 1);
    canvas_frame_set(c, 0, 0, 128, 64);
}
