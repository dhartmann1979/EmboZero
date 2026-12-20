/**
 * @file theme_color_picker.h
 * @brief RGB colour picker for Settings > Theme > Custom Color.
 *
 * Three channels (R/G/B), each 0-255, and a Save button. While open it pushes
 * the colour straight to the display field colour, so the whole screen is a
 * live preview. On colour panels it draws natively in HD (gradient sliders,
 * swatch), elsewhere the classic 128x64 layout. The result comes back via a
 * callback: confirmed = Save, !confirmed = Back.
 */
#pragma once

#include <stdint.h>
#include <stdbool.h>
#include <gui/view.h>

typedef struct ThemeColorPicker ThemeColorPicker;

/** @param rgb 0x00RRGGBB (valid when confirmed) */
typedef void (*ThemeColorPickerCallback)(void* context, uint32_t rgb, bool confirmed);

ThemeColorPicker* theme_color_picker_alloc(void);
void theme_color_picker_free(ThemeColorPicker* picker);
View* theme_color_picker_get_view(ThemeColorPicker* picker);
void theme_color_picker_set_callback(
    ThemeColorPicker* picker,
    ThemeColorPickerCallback callback,
    void* context);
/** Start colour (0x00RRGGBB); also pushes it to the live preview. */
void theme_color_picker_set_color(ThemeColorPicker* picker, uint32_t rgb);
