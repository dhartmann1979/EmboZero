/* Embo colour pictures for the HD canvas.
 *
 * Screens that show a dolphin or Flipper picture get Embo instead: the mono
 * icon still goes into the 128x64 frame (classic modes, screenshots), the HD
 * frame shows a colour sprite from the SD card (/ext/embo/ui/<icon>.hds,
 * made by tools/embo/sprites.py). Without the file the smoothed mono icon is
 * shown as before.
 *
 * .hds: "HDS1", u16 w, u16 h (little endian), w*h byte-swapped RGB565,
 * w*h alpha. */
#include "hdc.h"
#include <furi.h>
#include <storage/storage.h>
#include <assets_icons.h>
#include <string.h>
#include <esp_heap_caps.h>

#define TAG "HdcSprites"
#define HDS_DIR EXT_PATH("embo/ui/")
#define HDS_RETRY_MS 15000

typedef struct {
    const Icon* icon;
    const char* name;
    uint8_t* data; /* rgb then alpha */
    uint16_t w, h;
    uint32_t failed_tick; /* 0: not tried or loaded */
} HdsEntry;

#define E(n) {&I_##n, #n, NULL, 0, 0, 0}
static HdsEntry entries[] = {
    E(DolphinDone_80x58),
    E(DolphinMafia_119x62),
    E(DolphinReadingSuccess_59x63),
    E(DolphinSaved_92x58),
    E(DolphinSuccess_91x55),
    E(DolphinWait_59x54),
    E(WarningDolphinFlip_45x42),
    E(WarningDolphin_45x42),
    E(NFC_dolphin_emulation_51x64),
    E(NFC_manual_60x50),
    E(RFIDDolphinReceive_97x61),
    E(RFIDDolphinSend_97x61),
    E(Scanning_123x52),
    E(iButtonDolphinVerySuccess_92x55),
    E(dolph_cry_49x54),
    E(Move_flipper_26x39),
    E(passport_happy1_46x49),
    E(passport_happy2_46x49),
    E(passport_happy3_46x49),
    E(passport_okay1_46x49),
    E(passport_okay2_46x49),
    E(passport_okay3_46x49),
    E(passport_bad1_46x49),
    E(passport_bad2_46x49),
    E(passport_bad3_46x49),
};
#undef E
#define N_ENTRIES (sizeof(entries) / sizeof(entries[0]))

/* pictures registered by services (e.g. the Embo pet screen) */
#define N_EXTRA 16
static HdsEntry extra[N_EXTRA];
static size_t extra_n = 0;

void hdc_sprites_register(const void* icon, const char* name) {
    for(size_t i = 0; i < extra_n; i++)
        if(extra[i].icon == icon) return;
    if(extra_n >= N_EXTRA) return;
    extra[extra_n++] = (HdsEntry){(const Icon*)icon, name, NULL, 0, 0, 0};
}

static bool hds_load(HdsEntry* e) {
    if(!furi_record_exists(RECORD_STORAGE)) return false;
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* f = storage_file_alloc(storage);
    char path[64];
    snprintf(path, sizeof(path), "%s%s.hds", HDS_DIR, e->name);
    bool ok = false;
    do {
        if(!storage_file_open(f, path, FSAM_READ, FSOM_OPEN_EXISTING)) break;
        uint8_t hdr[8];
        if(storage_file_read(f, hdr, 8) != 8 || memcmp(hdr, "HDS1", 4) != 0) break;
        const uint16_t w = hdr[4] | (hdr[5] << 8), h = hdr[6] | (hdr[7] << 8);
        if(!w || !h || w > HDC_W || h > HDC_H) break;
        const size_t size = (size_t)w * h * 3;
        uint8_t* d = heap_caps_malloc(size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if(!d) break;
        if(storage_file_read(f, d, size) != size) {
            heap_caps_free(d);
            break;
        }
        e->data = d;
        e->w = w;
        e->h = h;
        ok = true;
    } while(false);
    storage_file_close(f);
    storage_file_free(f);
    furi_record_close(RECORD_STORAGE);
    return ok;
}

static HdsEntry* hds_find(const void* icon) {
    for(size_t i = 0; i < N_ENTRIES; i++)
        if(entries[i].icon == icon) return &entries[i];
    for(size_t i = 0; i < extra_n; i++)
        if(extra[i].icon == icon) return &extra[i];
    return NULL;
}

/* Loaded entry for icon, or NULL (no picture / load failed recently). */
static HdsEntry* hds_ready(const void* icon) {
    HdsEntry* e = hds_find(icon);
    if(!e) return NULL;
    if(!e->data) {
        if(e->failed_tick && furi_get_tick() - e->failed_tick < furi_ms_to_ticks(HDS_RETRY_MS))
            return NULL;
        if(!hds_load(e)) {
            e->failed_tick = furi_get_tick() | 1;
            return NULL;
        }
        e->failed_tick = 0;
    }
    return e;
}

static bool hds_hook(const void* icon, int x, int y) {
    HdsEntry* e = hds_ready(icon);
    if(!e) return false;
    const size_t px = (size_t)e->w * e->h;
    return hdc_place_sprite((const uint16_t*)e->data, e->data + px * 2, e->w, e->h, x, y);
}

bool hdc_sprites_get(
    const void* icon,
    const uint16_t** rgb,
    const uint8_t** alpha,
    uint16_t* w,
    uint16_t* h) {
    HdsEntry* e = hds_ready(icon);
    if(!e) return false;
    const size_t px = (size_t)e->w * e->h;
    *rgb = (const uint16_t*)e->data;
    *alpha = e->data + px * 2;
    *w = e->w;
    *h = e->h;
    return true;
}

void hdc_sprites_init(void) {
    hdc_set_sprite_hook(hds_hook);
}
