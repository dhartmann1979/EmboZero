/* copy of the colour lookup logic from notification.c */
#include <furi.h>
#include <notification/notification_app.h>
void furi_hal_display_set_fg_color(uint16_t c); void furi_hal_display_set_bg_color(uint16_t c);
#define UI_RGB_(r,g,b) ((uint16_t)(((r)&0xF8)<<8 | ((g)&0xFC)<<3 | (b)>>3))
#define UI_RGB(r,g,b) ((uint16_t)((UI_RGB_(r,g,b) << 8) | (UI_RGB_(r,g,b) >> 8)))
#define UI_COLOR_SPECTRUM_INDEX 10
#define UI_COLOR_PALETTE_COUNT  10
static const uint16_t ui_color_value[UI_COLOR_PALETTE_COUNT] = {
    UI_RGB(0x00, 0x00, 0x00), /* Black */
    UI_RGB(0xFF, 0xA5, 0x00), /* Orange — default for Background */
    UI_RGB(0xFF, 0x00, 0x00), /* Red */
    UI_RGB(0x00, 0xFF, 0x00), /* Green */
    UI_RGB(0x00, 0x00, 0xFF), /* Blue */
    UI_RGB(0x00, 0xFF, 0xFF), /* Cyan */
    UI_RGB(0xFF, 0x1D, 0xCE), /* Magenta — matches LED preset */
    UI_RGB(0xFF, 0xFF, 0x00), /* Yellow */
    UI_RGB(0xFF, 0xFF, 0xFF), /* White */
    UI_RGB(0x8F, 0x00, 0xFF), /* Purple — matches LED preset */
};

/* {field, drawn elements} per profile; order matches ui_profile_text[] in
 * notification_settings_app.c (after the leading "Classic"/"Custom" entries). */
static const uint16_t ui_profile_value[UI_COLOR_PROFILE_COUNT][2] = {
    {UI_RGB(0x0B, 0x07, 0x04), UI_RGB(0xFF, 0x8A, 0x1F)}, /* T-Embed (amber on black) */
    {UI_RGB(0x07, 0x0B, 0x17), UI_RGB(0x5A, 0xC8, 0xFA)}, /* N8 Night */
    {UI_RGB(0x04, 0x12, 0x1C), UI_RGB(0x22, 0xD3, 0xEE)}, /* Ocean */
    {UI_RGB(0x04, 0x13, 0x0E), UI_RGB(0x34, 0xD3, 0x99)}, /* Aurora */
    {UI_RGB(0x14, 0x09, 0x06), UI_RGB(0xFB, 0x92, 0x3C)}, /* Ember */
    {UI_RGB(0x0D, 0x09, 0x18), UI_RGB(0xC0, 0x84, 0xFC)}, /* Violet */
    {UI_RGB(0x0B, 0x0C, 0x0F), UI_RGB(0xA3, 0xB1, 0xC6)}, /* Graphite */
    {UI_RGB(0xEE, 0xF3, 0xF9), UI_RGB(0x15, 0x22, 0x35)}, /* Daylight */
    {UI_RGB(0x0A, 0x0A, 0x0A), UI_RGB(0x33, 0xFF, 0x66)}, /* Terminal (phosphor green) */
    {UI_RGB(0x9B, 0xBC, 0x0F), UI_RGB(0x0F, 0x38, 0x0F)}, /* Retro LCD (handheld green) */
    {UI_RGB(0x00, 0x00, 0x00), UI_RGB(0xFF, 0xFF, 0xFF)}, /* High contrast */
};

/* Resolve a persisted palette/profile index to a color. Returns false for the
 * Spectrum/Custom sentinels and for unknown values. */
static bool ui_color_lookup(uint8_t idx, uint16_t* out) {
    if(idx < UI_COLOR_PALETTE_COUNT) {
        *out = ui_color_value[idx];
        return true;
    }
    if(idx >= UI_COLOR_PROFILE_BASE && idx < UI_COLOR_PROFILE_BASE + 2 * UI_COLOR_PROFILE_COUNT) {
        const uint8_t rel = idx - UI_COLOR_PROFILE_BASE;
        *out = ui_profile_value[rel >> 1][rel & 1];
        return true;
    }
    return false;
}

/* Inline RGB888→RGB565+byte-swap for the spectrum tick (avoids macro re-eval). */
void real_apply(NotificationApp* app) {
    uint16_t c;
    if(app->settings.ui_color_index == UI_COLOR_CUSTOM_INDEX) furi_hal_display_set_fg_color(app->settings.ui_custom_color);
    else if(ui_color_lookup(app->settings.ui_color_index, &c)) furi_hal_display_set_fg_color(c);
    if(ui_color_lookup(app->settings.ui_fg_color_index, &c)) furi_hal_display_set_bg_color(c);
}
bool notification_ui_color_of(uint8_t index, uint16_t* color) { return ui_color_lookup(index, color); }
