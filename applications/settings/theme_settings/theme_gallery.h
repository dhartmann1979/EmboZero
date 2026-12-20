/**
 * @file theme_gallery.h
 * HD profile gallery of Settings > Theme: turning the wheel applies each
 * profile live to the whole screen, OK keeps it, Back restores the old one.
 */
#pragma once
#include <gui/view.h>
#include <stdint.h>

typedef struct ThemeGallery ThemeGallery;

/** preview: the hovered profile changed (apply it live).
 *  done: confirmed = OK (keep `profile`), !confirmed = Back (restore). */
typedef void (*ThemeGalleryPreviewCallback)(void* context, uint8_t profile);
typedef void (*ThemeGalleryDoneCallback)(void* context, uint8_t profile, bool confirmed);

ThemeGallery* theme_gallery_alloc(void);
void theme_gallery_free(ThemeGallery* g);
View* theme_gallery_get_view(ThemeGallery* g);
void theme_gallery_set_callbacks(
    ThemeGallery* g,
    ThemeGalleryPreviewCallback preview,
    ThemeGalleryDoneCallback done,
    void* context);
/** Select `profile` before showing the view (no preview callback). */
void theme_gallery_set_profile(ThemeGallery* g, uint8_t profile);
