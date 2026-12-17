#include "color_animation.h"

#include <furi.h>
#include <furi_hal_display.h>
#include <esp_heap_caps.h>
#include <string.h>

#define TAG "ColorAnim"

#define TCA_HEADER_SIZE  20
#define TCA_ENTRY_SIZE   16
#define TCA_AREA_SIZE    12
#define TCA_MAX_AREAS    32
#define TCA_MAX_FILESIZE (4u * 1024u * 1024u)
#define TCA_READ_CHUNK   (16u * 1024u)

static uint32_t color_animation_next_id = 1;
static uint32_t shown_id = 0;
static int shown_frame = -1;
static uint16_t* base_buf = NULL;

typedef struct {
    uint16_t x, y, w, h;
    uint32_t offset, size;
} TcaRect;

static inline uint16_t rd16(const uint8_t* p) {
    return (uint16_t)(p[0] | (p[1] << 8));
}
static inline uint32_t rd32(const uint8_t* p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}

static bool tca_header(const ColorAnimation* a, uint16_t* w, uint16_t* h, uint16_t* frames) {
    if(!a || !a->data || a->size < TCA_HEADER_SIZE) return false;
    if(memcmp(a->data, "TCA2", 4) != 0) return false;
    *w = rd16(a->data + 4);
    *h = rd16(a->data + 6);
    *frames = rd16(a->data + 8);
    if((size_t)TCA_HEADER_SIZE + (size_t)*frames * TCA_ENTRY_SIZE > a->size) return false;
    return *w == furi_hal_display_get_h_res() && *h == furi_hal_display_get_v_res();
}

static bool tca_rect_ok(const ColorAnimation* a, const TcaRect* r, uint16_t w, uint16_t h) {
    return (uint32_t)r->x + r->w <= w && (uint32_t)r->y + r->h <= h &&
           r->offset <= a->size && r->size <= a->size - r->offset;
}

typedef struct {
    uint16_t count;
    TcaRect area[TCA_MAX_AREAS];
} TcaFrame;

/* Parse frame index into its changed areas (offsets made absolute). */
static bool tca_frame(const ColorAnimation* a, uint16_t index, uint16_t w, uint16_t h, TcaFrame* f) {
    const uint8_t* e = a->data + TCA_HEADER_SIZE + (size_t)index * TCA_ENTRY_SIZE;
    const uint32_t off = rd32(e), size = rd32(e + 4);
    f->count = 0;
    if(off > a->size || size > a->size - off || size < 2) return false;
    const uint16_t count = rd16(a->data + off);
    if(count > TCA_MAX_AREAS || 2u + (uint32_t)count * TCA_AREA_SIZE > size) return false;
    uint32_t data = off + 2u + (uint32_t)count * TCA_AREA_SIZE;
    for(uint16_t i = 0; i < count; i++) {
        const uint8_t* p = a->data + off + 2 + (size_t)i * TCA_AREA_SIZE;
        TcaRect* r = &f->area[i];
        r->x = rd16(p);
        r->y = rd16(p + 2);
        r->w = rd16(p + 4);
        r->h = rd16(p + 6);
        r->offset = data;
        r->size = rd32(p + 8);
        if(!tca_rect_ok(a, r, w, h) || r->offset + r->size > off + size) return false;
        data += r->size;
    }
    f->count = count;
    return true;
}

/* Decode an RLE stream into the rectangle r of dst (stride = panel width). */
static bool tca_decode(const ColorAnimation* a, const TcaRect* r, uint16_t* dst, uint16_t stride) {
    const uint8_t* p = a->data + r->offset;
    const uint8_t* end = p + r->size;
    const uint32_t total = (uint32_t)r->w * r->h;
    uint32_t n = 0;
    uint16_t col = 0;
    uint16_t* row = dst + (size_t)r->y * stride + r->x;
    while(n < total) {
        if(p >= end) return false;
        const uint8_t c = *p++;
        uint32_t count;
        bool run = c >= 0x80;
        count = run ? (uint32_t)(c - 0x80) + 3 : (uint32_t)c + 1;
        if(n + count > total) return false;
        uint16_t v = 0;
        if(run) {
            if(p + 2 > end) return false;
            v = rd16(p);
            p += 2;
        } else if(p + count * 2 > end) {
            return false;
        }
        for(uint32_t i = 0; i < count; i++) {
            if(!run) {
                v = rd16(p);
                p += 2;
            }
            row[col] = v;
            if(++col == r->w) {
                col = 0;
                row += stride;
            }
        }
        n += count;
    }
    return true;
}

static void tca_restore(const TcaRect* r, uint16_t* dst, uint16_t stride) {
    for(uint16_t y = 0; y < r->h; y++) {
        const size_t o = (size_t)(r->y + y) * stride + r->x;
        memcpy(dst + o, base_buf + o, (size_t)r->w * sizeof(uint16_t));
    }
}

ColorAnimation* color_animation_load_file(Storage* storage, const char* path) {
    FileInfo info;
    if(storage_common_stat(storage, path, &info) != FSE_OK) return NULL;
    if(info.size < TCA_HEADER_SIZE || info.size > TCA_MAX_FILESIZE) {
        FURI_LOG_E(TAG, "Bad size %llu: %s", info.size, path);
        return NULL;
    }
    uint8_t* data = heap_caps_malloc((size_t)info.size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if(!data) {
        FURI_LOG_E(TAG, "No PSRAM for %s", path);
        return NULL;
    }
    File* file = storage_file_alloc(storage);
    bool ok = storage_file_open(file, path, FSAM_READ, FSOM_OPEN_EXISTING);
    size_t done = 0;
    while(ok && done < info.size) {
        size_t chunk = info.size - done;
        if(chunk > TCA_READ_CHUNK) chunk = TCA_READ_CHUNK;
        const size_t got = storage_file_read(file, data + done, chunk);
        if(got != chunk) ok = false;
        done += got;
    }
    storage_file_close(file);
    storage_file_free(file);
    if(!ok) {
        FURI_LOG_E(TAG, "Read failed: %s", path);
        heap_caps_free(data);
        return NULL;
    }
    ColorAnimation* a = malloc(sizeof(ColorAnimation));
    a->data = data;
    a->size = (size_t)info.size;
    a->id = 0;
    a->owned = true;
    if(!color_animation_frame_count(a)) {
        FURI_LOG_E(TAG, "Invalid colour animation: %s", path);
        color_animation_free(a);
        return NULL;
    }
    return a;
}

void color_animation_free(ColorAnimation* a) {
    if(!a) return;
    if(a->id && a->id == shown_id) shown_id = 0;
    if(a->owned) {
        heap_caps_free((void*)a->data);
        free(a);
    }
}

uint16_t color_animation_frame_count(ColorAnimation* a) {
    uint16_t w, h, frames;
    if(!tca_header(a, &w, &h, &frames)) return 0;
    return frames;
}

bool color_animation_show(ColorAnimation* a, uint8_t frame) {
    uint16_t w, h, frames;
    if(!tca_header(a, &w, &h, &frames) || frame >= frames) return false;
    uint16_t* buf = furi_hal_display_backdrop_get();
    if(!buf) return false;
    if(!a->id) a->id = color_animation_next_id++;
    /* Native lists paint the same buffer: after them only a full base image
     * is correct, the per-frame diff would leave their pixels behind. */
    if(furi_hal_display_backdrop_claim(0xE3B0A000u)) shown_id = 0;

    if(shown_id != a->id) {
        if(!base_buf) {
            base_buf = heap_caps_malloc(
                (size_t)w * h * sizeof(uint16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
            if(!base_buf) return false;
        }
        TcaRect base = {0, 0, w, h, rd32(a->data + 12), rd32(a->data + 16)};
        if(!tca_rect_ok(a, &base, w, h) || !tca_decode(a, &base, base_buf, w)) {
            FURI_LOG_E(TAG, "Base image corrupt");
            return false;
        }
        memcpy(buf, base_buf, (size_t)w * h * sizeof(uint16_t));
        furi_hal_display_backdrop_mark_dirty(0, 0, w, h);
        shown_id = a->id;
        shown_frame = -1;
    }

    if(shown_frame != frame) {
        /* Static so the 400-byte area list stays off the GUI thread stack;
         * only ever used from the GUI thread. */
        static TcaFrame f;
        if(shown_frame >= 0 && shown_frame < frames && tca_frame(a, (uint16_t)shown_frame, w, h, &f)) {
            for(uint16_t i = 0; i < f.count; i++) {
                const TcaRect* r = &f.area[i];
                tca_restore(r, buf, w);
                furi_hal_display_backdrop_mark_dirty(r->x, r->y, r->x + r->w, r->y + r->h);
            }
        }
        shown_frame = -1;
        if(tca_frame(a, frame, w, h, &f)) {
            bool ok = true;
            for(uint16_t i = 0; i < f.count && ok; i++) {
                const TcaRect* r = &f.area[i];
                ok = tca_decode(a, r, buf, w);
                furi_hal_display_backdrop_mark_dirty(r->x, r->y, r->x + r->w, r->y + r->h);
            }
            if(ok) {
                shown_frame = frame;
            } else {
                /* Corrupt data: show the base image instead of half a frame. */
                for(uint16_t i = 0; i < f.count; i++) tca_restore(&f.area[i], buf, w);
            }
        }
    }

    furi_hal_display_backdrop_request();
    return true;
}
