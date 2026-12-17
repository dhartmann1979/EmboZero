#include <furi.h>
#include <canvas_i.h>
#include <elements.h>
#include <assets_icons.h>
#define FRAME_HEIGHT 12
static void frame(Canvas* canvas, uint16_t idx, bool scrollbar) {
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_box(canvas, 0, 0 + idx * FRAME_HEIGHT, scrollbar ? 122 : 127, FRAME_HEIGHT);
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_dot(canvas, 0, 0 + idx * FRAME_HEIGHT);
    canvas_draw_dot(canvas, 1, 0 + idx * FRAME_HEIGHT);
    canvas_draw_dot(canvas, 0, (0 + idx * FRAME_HEIGHT) + 1);
    canvas_draw_dot(canvas, 0, (0 + idx * FRAME_HEIGHT) + 11);
    canvas_draw_dot(canvas, scrollbar ? 121 : 126, 0 + idx * FRAME_HEIGHT);
    canvas_draw_dot(canvas, scrollbar ? 121 : 126, (0 + idx * FRAME_HEIGHT) + 11);
}
void scr_receiver(Canvas* canvas) {
    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontSecondary);
    elements_button_left(canvas, "Config");
    const char* items[] = {"Princeton 24b 5A3C91", "CAME 12bit 0x0A7", "KeeLoq 66b Hormann", "Nice FLO 12bit"};
    const Icon* ic[] = {&I_Static_9x7, &I_Static_9x7, &I_Dynamic_9x7, &I_Static_9x7};
    for(int i = 0; i < 4; i++) {
        if(i == 1) frame(canvas, i, true); else canvas_set_color(canvas, ColorBlack);
        canvas_draw_icon(canvas, 4, 2 + i * FRAME_HEIGHT, ic[i]);
        canvas_draw_str(canvas, 15, 9 + i * FRAME_HEIGHT, items[i]);
    }
    elements_scrollbar_pos(canvas, 128, 0, 49, 1, 7);
    canvas_set_color(canvas, ColorBlack);
    for(uint8_t i = 1; i < 38; i++) if(i % 5) { canvas_draw_dot(canvas, 46 + i, 50); canvas_draw_dot(canvas, 47 + i, 51); canvas_draw_dot(canvas, 46 + i, 52); }
    canvas_draw_str(canvas, 44, 62, "433.92");
    canvas_draw_str(canvas, 79, 62, "AM");
    canvas_draw_str(canvas, 106, 62, "7/50");
}
void scr_scanning(Canvas* canvas) {
    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontSecondary);
    elements_button_left(canvas, "Config");
    canvas_draw_icon(canvas, 0, 0, &I_Scanning_123x52);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 59, 46, "Hopper scan...");
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str(canvas, 44, 62, "433.92");
    canvas_draw_str(canvas, 79, 62, "AM");
    canvas_draw_str(canvas, 106, 62, "0/50");
}
