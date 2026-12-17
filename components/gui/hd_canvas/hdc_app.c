/**
 * @file hdc_app.c
 * App look, see hdc_app.h.
 */
#include "hdc_app.h"
#include "hdc.h"
#include <furi_hal_display.h>
#include "nui_screen.h"
#include "nui.h"
#include <ctype.h>
#include <string.h>

/* Muted, adult accents next to Embo's orange (see docs/APP_LOOK.md). */
static const uint32_t accent_rgb[HdcAppAccentCount] = {
    [HdcAppAccentBrand] = 0xF28C28,
    [HdcAppAccentNfc] = 0x34B8A8,
    [HdcAppAccentRfid] = 0xA080DC,
    [HdcAppAccentInfrared] = 0xE8604C,
    [HdcAppAccentBluetooth] = 0x5492EC,
    [HdcAppAccentWifi] = 0x68BE6E,
    [HdcAppAccentTools] = 0xE0B640,
    [HdcAppAccentGames] = 0xDC6EA0,
};

#define WARM_WHITE 0xF3EDE4
#define WARM_BLACK 0x1E1A17

static volatile bool theme_on = false;
static volatile uint16_t theme_accent = 0;
static volatile uint32_t theme_rgb = 0;

static uint16_t rgb565_sw(uint32_t rgb) {
    const uint16_t c = (uint16_t)(((rgb >> 8) & 0xF800) | ((rgb >> 5) & 0x07E0) | ((rgb >> 3) & 0x001F));
    return (uint16_t)((c << 8) | (c >> 8));
}

uint32_t hdc_app_accent_rgb(HdcAppAccent accent) {
    return accent < HdcAppAccentCount ? accent_rgb[accent] : accent_rgb[HdcAppAccentBrand];
}

/* Lower-case letters and digits only: "Sub-GHz" -> "subghz". */
static void squash(char* out, size_t n, const char* in, size_t len) {
    size_t o = 0;
    for(size_t i = 0; i < len && in[i] && o + 1 < n; i++) {
        const unsigned char c = (unsigned char)in[i];
        if(isalnum(c)) out[o++] = (char)tolower(c);
    }
    out[o] = 0;
}

typedef struct {
    const char* key;
    HdcAppAccent accent;
} AccentKey;

/* Category folders (fap_category) and appid prefixes. */
static const AccentKey keys[] = {
    {"subghz", HdcAppAccentBrand},    {"sdr", HdcAppAccentBrand},
    {"rtl433", HdcAppAccentBrand},    {"weather", HdcAppAccentBrand},
    {"pocsag", HdcAppAccentBrand},    {"protopirate", HdcAppAccentBrand},
    {"nfc", HdcAppAccentNfc},         {"mifare", HdcAppAccentNfc},
    {"rfid", HdcAppAccentRfid},       {"lfrfid", HdcAppAccentRfid},
    {"ibutton", HdcAppAccentRfid},    {"onewire", HdcAppAccentRfid},
    {"infrared", HdcAppAccentInfrared}, {"xremote", HdcAppAccentInfrared},
    {"ir", HdcAppAccentInfrared},     {"bluetooth", HdcAppAccentBluetooth},
    {"ble", HdcAppAccentBluetooth},   {"bt", HdcAppAccentBluetooth},
    {"usb", HdcAppAccentBluetooth},   {"badusb", HdcAppAccentBluetooth},
    {"u2f", HdcAppAccentBluetooth},   {"nrf24", HdcAppAccentBluetooth},
    {"wifi", HdcAppAccentWifi},       {"wlan", HdcAppAccentWifi},
    {"esp", HdcAppAccentWifi},        {"wardriver", HdcAppAccentWifi},
    {"marauder", HdcAppAccentWifi},   {"gpio", HdcAppAccentTools},
    {"tools", HdcAppAccentTools},     {"debug", HdcAppAccentTools},
    {"media", HdcAppAccentTools},     {"misc", HdcAppAccentTools},
    {"archive", HdcAppAccentTools},   {"i2c", HdcAppAccentTools},
    {"games", HdcAppAccentGames},
};

static bool match_exact(const char* s, HdcAppAccent* out) {
    for(size_t i = 0; i < sizeof(keys) / sizeof(keys[0]); i++) {
        if(strcmp(s, keys[i].key) == 0) {
            *out = keys[i].accent;
            return true;
        }
    }
    return false;
}

static bool match_prefix(const char* s, HdcAppAccent* out) {
    size_t best = 0;
    for(size_t i = 0; i < sizeof(keys) / sizeof(keys[0]); i++) {
        const size_t l = strlen(keys[i].key);
        if(l > best && l >= 3 && strncmp(s, keys[i].key, l) == 0) {
            best = l;
            *out = keys[i].accent;
        }
    }
    return best > 0;
}

HdcAppAccent hdc_app_accent_for(const char* appid, const char* path) {
    HdcAppAccent a = HdcAppAccentBrand;
    char buf[32];
    if(path) {
        /* /ext/apps/<Category>/[<Sub>/]name.fap: try each folder after "apps". */
        const char* p = strstr(path, "/apps/");
        if(p) {
            p += 6;
            const char* slash;
            while((slash = strchr(p, '/')) != NULL) {
                squash(buf, sizeof(buf), p, (size_t)(slash - p));
                if(buf[0] && match_exact(buf, &a)) return a;
                p = slash + 1;
            }
        }
    }
    if(appid) {
        squash(buf, sizeof(buf), appid, strlen(appid));
        if(match_exact(buf, &a) || match_prefix(buf, &a)) return a;
    }
    return HdcAppAccentBrand;
}

void hdc_app_theme_begin(const char* appid, const char* path) {
    theme_rgb = hdc_app_accent_rgb(hdc_app_accent_for(appid, path));
    theme_accent = rgb565_sw(theme_rgb);
    theme_on = true;
}

void hdc_app_theme_end(void) {
    theme_on = false;
}

void hdc_app_theme_set_rgb(uint32_t rgb) {
    theme_rgb = rgb;
    theme_accent = rgb565_sw(rgb);
}

uint32_t hdc_app_theme_accent_rgb(void) {
    return theme_on ? theme_rgb : 0;
}

bool hdc_app_theme_active(void) {
    return theme_on && nui_screen_is_enabled();
}

uint16_t hdc_app_theme_accent(void) {
    return theme_accent;
}

uint16_t hdc_app_theme_ink(uint16_t field) {
    const uint16_t f = (uint16_t)((field << 8) | (field >> 8));
    const int lum = ((f >> 11) * 2 * 299 + ((f >> 5) & 0x3F) * 587 + (f & 0x1F) * 2 * 114) / 1000;
    return rgb565_sw(lum > 34 ? WARM_BLACK : WARM_WHITE);
}

void hdc_app_theme_commit(void) {
    const bool on = hdc_app_theme_active();
    furi_hal_display_hd_set_theme(
        on ? hdc_accent_mask() : NULL,
        on,
        on ? hdc_app_theme_ink(furi_hal_display_get_fg_color()) : 0,
        theme_accent);
}

/* ---------------------------------------------------------------- drawing */

extern const NuiFont hdc_app_font_tiny;
extern const NuiFont hdc_app_font_mono;

static const NuiFont* app_font(HdcAppFont f) {
    switch(f) {
    case HdcAppFontTiny:
        return &hdc_app_font_tiny;
    case HdcAppFontMono:
        return &hdc_app_font_mono;
    case HdcAppFontBody:
        return &nui_font_body;
    case HdcAppFontTitle:
        return &nui_font_title;
    case HdcAppFontSmall:
    default:
        return &nui_font_small;
    }
}

static inline NuiSurface* as_nui(HdcAppSurface* s, NuiSurface* tmp) {
    tmp->px = s->px;
    tmp->w = s->w;
    tmp->h = s->h;
    tmp->stride = s->stride;
    return tmp;
}

bool hdc_app_surface_begin(HdcAppSurface* s) {
    NuiTheme t;
    NuiSurface* n = nui_screen_begin(&t);
    if(!n) return false;
    s->px = n->px;
    s->w = n->w;
    s->h = n->h;
    s->stride = n->stride;
    s->bg = t.bg;
    s->bg2 = t.bg2;
    s->panel = t.panel;
    s->text = t.text;
    s->text_dim = t.text_dim;
    s->accent = t.accent;
    s->on_accent = t.on_accent;
    return true;
}

void hdc_app_surface_end(void) {
    nui_screen_end();
}

uint16_t hdc_app_rgb(uint32_t rgb) {
    return rgb565_sw(rgb);
}

uint16_t hdc_app_mix(uint16_t bg, uint16_t fg, uint8_t a) {
    return nui_mix(bg, fg, a);
}

void hdc_app_fill(HdcAppSurface* s, int x, int y, int w, int h, uint16_t c) {
    NuiSurface n;
    nui_fill_rect(as_nui(s, &n), x, y, w, h, c);
}

void hdc_app_fill_round(HdcAppSurface* s, int x, int y, int w, int h, int r, uint16_t c) {
    NuiSurface n;
    nui_fill_round_rect(as_nui(s, &n), x, y, w, h, r, c);
}

void hdc_app_vgrad(HdcAppSurface* s, int x, int y, int w, int h, uint16_t c0, uint16_t c1) {
    NuiSurface n;
    nui_fill_rect_vgrad(as_nui(s, &n), x, y, w, h, c0, c1);
}

int hdc_app_text(HdcAppSurface* s, HdcAppFont f, int x, int y, const char* utf8, uint16_t c, int max_w) {
    NuiSurface n;
    return nui_text(as_nui(s, &n), app_font(f), x, y, utf8, c, max_w);
}

int hdc_app_text_width(HdcAppFont f, const char* utf8) {
    return nui_text_width(app_font(f), utf8);
}

int hdc_app_font_height(HdcAppFont f) {
    return app_font(f)->line_height;
}

int hdc_app_font_ascent(HdcAppFont f) {
    return app_font(f)->ascent;
}
