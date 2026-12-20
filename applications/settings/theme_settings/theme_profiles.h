/**
 * @file theme_profiles.h
 * Colour profiles of Settings > Theme. Entry 0 "Classic" is the stock Flipper
 * black-on-orange (palette Orange/Black); entry n >= 1 is profile n-1 of
 * ui_profile_value[] in notification.c (stored as UI_COLOR_PROFILE_BASE + 2n).
 */
#pragma once
#include <notification/notification_app.h>

#define THEME_PROFILE_COUNT (UI_COLOR_PROFILE_COUNT + 1)

typedef struct {
    const char* name;
    const char* about; /* one short line for the gallery */
} ThemeProfileInfo;

static const ThemeProfileInfo theme_profiles[THEME_PROFILE_COUNT] = {
    {"Classic", "Black on Flipper orange"},
    {"T-Embed", "Amber on deep black"},
    {"N8 Night", "Night sky, ice blue (default)"},
    {"Ocean", "Deep sea, cyan"},
    {"Aurora", "Northern lights, mint"},
    {"Ember", "Glowing coal, orange"},
    {"Violet", "Midnight, lavender"},
    {"Graphite", "Dark steel, silver"},
    {"Daylight", "Light paper, navy ink"},
    {"Terminal", "Phosphor green on black"},
    {"Retro LCD", "Handheld green"},
    {"Contrast", "White on black"},
};

static inline void theme_profile_indices(uint8_t profile, uint8_t* field, uint8_t* ink) {
    if(profile == 0 || profile >= THEME_PROFILE_COUNT) {
        *field = 1; /* Orange */
        *ink = 0; /* Black */
    } else {
        *field = UI_COLOR_PROFILE_BASE + 2 * (profile - 1);
        *ink = *field + 1;
    }
}

/** Profile entry of the stored colours, or -1 for a hand-picked pair. */
static inline int theme_profile_current(const NotificationSettings* s) {
    if(s->ui_color_index == 1 && s->ui_fg_color_index == 0) return 0;
    if(s->ui_color_index >= UI_COLOR_PROFILE_BASE &&
       s->ui_color_index < UI_COLOR_PROFILE_BASE + 2 * UI_COLOR_PROFILE_COUNT &&
       ((s->ui_color_index - UI_COLOR_PROFILE_BASE) & 1) == 0 &&
       s->ui_fg_color_index == s->ui_color_index + 1) {
        return 1 + (s->ui_color_index - UI_COLOR_PROFILE_BASE) / 2;
    }
    return -1;
}
