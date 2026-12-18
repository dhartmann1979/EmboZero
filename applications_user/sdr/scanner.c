/* SDR app: Sub-GHz protocol scanner.
 *
 * Hops the CC1101 over 433.92 / 868.35 / 315 / 915 MHz (OOK 650 kHz) and
 * 433.92 / 868.35 MHz (2-FSK 2.38 kHz), stays on a band while something
 * transmits, and runs every decoder of the firmware's Sub-GHz protocol
 * registry on what it hears (the same decoders as Sub-GHz > Read). Known
 * protocols are listed with how sure the match is (how often the same frame
 * came in), bursts no decoder knows are listed as "Unbekannt" with their
 * pulse timing. OK opens the OK menu, long OK shows the details and the pulses, long OK in the details
 * saves a known signal as .sub file (subghz/Scan_*.sub).
 *
 * Controls: turn = select, press = details, press+turn = band (Auto / fixed),
 * key button = back. */
#include "rf_spectrum.h"
#include "spectrum_hd.h"
#include "scanner.h"

#include <gui/elements.h>
#include <lib/subghz/devices/devices.h>
#include <lib/subghz/devices/cc1101_int/cc1101_int_interconnect.h>
#include <lib/subghz/receiver.h>
#include <lib/subghz/subghz_worker.h>
#include <lib/subghz/protocols/base.h>
#include <lib/subghz/subghz_protocol_registry.h>
#include <lib/subghz/environment.h>
#include <flipper_format/flipper_format.h>
#include <flipper_format/flipper_format_i.h>
#include <storage/storage.h>
#include <furi_hal_power.h>
#include <string.h>

#define TAG "SdrScan"

#define UNKNOWN_MAX 4
#define ACTIVE_DBM (-74.0f)

typedef struct {
    RfSpectrumApp* app;
    FuriThread* thread;
    volatile bool run;
    volatile int8_t fixed_request; /* -2 = none */
    const SubGhzDevice* dev;
    SubGhzEnvironment* env;
    SubGhzReceiver* receiver;
    SubGhzWorker* worker;
    uint8_t hop;
    float rssi;
    /* burst analyser (SubGhzWorker thread) */
    uint16_t burst[PULSE_N];
    uint8_t burst_n;
    bool burst_level;
    uint16_t burst_total;
    bool burst_decoded;
} ScanCtx;

/* ------------------------------------------------------------- entries */

const Hop scan_hops[] = {
    {433920000, FuriHalSubGhzPresetOok650Async, "FuriHalSubGhzPresetOok650Async", "OOK", 1},
    {868350000, FuriHalSubGhzPresetOok650Async, "FuriHalSubGhzPresetOok650Async", "OOK", 2},
    {315000000, FuriHalSubGhzPresetOok650Async, "FuriHalSubGhzPresetOok650Async", "OOK", 0},
    {433920000, FuriHalSubGhzPreset2FSKDev238Async, "FuriHalSubGhzPreset2FSKDev238Async", "FSK", 1},
    {868350000, FuriHalSubGhzPreset2FSKDev238Async, "FuriHalSubGhzPreset2FSKDev238Async", "FSK", 2},
    {915000000, FuriHalSubGhzPresetOok650Async, "FuriHalSubGhzPresetOok650Async", "OOK", 3},
};
const char* const scan_band_names[4] = {"315", "433", "868", "915"};

uint8_t scan_confidence(const ScanEntry* e) {
    if(e->kind == KindUnknown) return 0;
    if(e->count >= 3) return 98;
    if(e->count == 2) return 86;
    return 62;
}



static uint32_t fnv(const char* s) {
    uint32_t h = 2166136261u;
    while(*s) {
        h ^= (uint8_t)*s++;
        h *= 16777619u;
    }
    return h;
}

/* Slot for a new entry: a free one, else the oldest (unknown first). */
static ScanEntry* entry_new(ScanModel* m) {
    ScanEntry* e;
    if(m->n < SCAN_MAX) {
        e = &m->e[m->n++];
    } else {
        e = &m->e[0];
        for(uint8_t i = 1; i < m->n; i++) {
            const ScanEntry* c = &m->e[i];
            if((c->kind == KindUnknown) > (e->kind == KindUnknown) ||
               ((c->kind == KindUnknown) == (e->kind == KindUnknown) && c->last < e->last))
                e = &m->e[i];
        }
        if(e->sub) furi_string_free(e->sub);
    }
    memset(e, 0, sizeof(*e));
    return e;
}

/* Newest activity first, so a fresh signal is always on top. */
static void entries_sort(ScanModel* m, ScanEntry* moved) {
    ScanEntry tmp = *moved;
    size_t idx = moved - m->e;
    while(idx > 0) {
        m->e[idx] = m->e[idx - 1];
        idx--;
    }
    m->e[0] = tmp;
}

static void copy_pulses(ScanEntry* e, const ScanCtx* c) {
    memcpy(e->pulses, c->burst, sizeof(e->pulses));
    e->pulse_n = c->burst_n;
    e->pulse_level = c->burst_level;
}

/* --------------------------------------------------------------- radio */

static void rx_callback(SubGhzReceiver* receiver, SubGhzProtocolDecoderBase* d, void* context) {
    ScanCtx* c = context;
    c->burst_decoded = true;
    const Hop* hop = &scan_hops[c->hop];

    FuriString* text = furi_string_alloc();
    subghz_protocol_decoder_base_get_string(d, text);
    furi_string_replace_all(text, "\r", "");
    const uint32_t key = fnv(furi_string_get_cstr(text)) ^ hop->hz;

    FuriString* sub = NULL;
    FlipperFormat* ff = flipper_format_string_alloc();
    SubGhzRadioPreset preset = {
        .name = furi_string_alloc_set(hop->preset_name),
        .frequency = hop->hz,
        .data = NULL,
        .data_size = 0,
    };
    if(subghz_protocol_decoder_base_serialize(d, ff, &preset) == SubGhzProtocolStatusOk) {
        Stream* st = flipper_format_get_raw_stream(ff);
        sub = furi_string_alloc();
        stream_rewind(st);
        char buf[64];
        size_t got;
        while((got = stream_read(st, (uint8_t*)buf, sizeof(buf))) > 0) {
            furi_string_cat_printf(sub, "%.*s", (int)got, buf);
        }
    }
    furi_string_free(preset.name);
    flipper_format_free(ff);

    const SubGhzProtocol* proto = d->protocol;
    const int8_t rssi = (int8_t)c->rssi;
    if(c->app->settings.beep) sdr_audio_beep(1760, 50);
    with_view_model(
        c->app->scanner_view,
        ScanModel * m,
        {
            ScanEntry* e = NULL;
            for(uint8_t i = 0; i < m->n; i++)
                if(m->e[i].key == key && m->e[i].kind != KindUnknown) e = &m->e[i];
            if(!e) {
                e = entry_new(m);
                e->key = key;
                snprintf(e->name, sizeof(e->name), "%s", proto->name);
                e->kind = proto->type == SubGhzProtocolTypeStatic  ? KindStatic :
                          proto->type == SubGhzProtocolTypeDynamic ? KindDynamic :
                                                                     KindOther;
                /* detail = decoder text; info = its 2nd line (key / data) */
                snprintf(e->detail, sizeof(e->detail), "%s", furi_string_get_cstr(text));
                const char* nl = strchr(e->detail, '\n');
                const char* l2 = nl ? nl + 1 : e->detail;
                size_t len = strcspn(l2, "\n");
                if(len >= sizeof(e->info)) len = sizeof(e->info) - 1;
                memcpy(e->info, l2, len);
                e->info[len] = 0;
                e->sub = sub;
                sub = NULL;
            } else if(sub && !e->sub) {
                e->sub = sub;
                sub = NULL;
            }
            e->hz = hop->hz;
            e->hop = c->hop;
            e->count++;
            if(e->count == 1 || rssi > e->rssi) e->rssi = rssi;
            e->last = furi_get_tick();
            copy_pulses(e, c);
            entries_sort(m, e);
        },
        true);
    if(sub) furi_string_free(sub);
    furi_string_free(text);
    subghz_receiver_reset(receiver);
}

/* A burst nobody decoded: keep it if its timing looks like a real code
 * (two clear pulse widths), not like noise. */
static void burst_unknown(ScanCtx* c) {
    if(c->rssi < ACTIVE_DBM || c->burst_n < 24) return;
    uint16_t s[PULSE_N];
    memcpy(s, c->burst, c->burst_n * sizeof(uint16_t));
    for(int i = 1; i < c->burst_n; i++) { /* insertion sort */
        const uint16_t v = s[i];
        int j = i - 1;
        while(j >= 0 && s[j] > v) {
            s[j + 1] = s[j];
            j--;
        }
        s[j + 1] = v;
    }
    const uint16_t te = s[c->burst_n / 5], tl = s[c->burst_n * 4 / 5];
    if(te < 80) return;
    int fit = 0;
    for(int i = 0; i < c->burst_n; i++) {
        const int v = c->burst[i];
        if(abs(v - te) * 100 < te * 40 || abs(v - tl) * 100 < tl * 40) fit++;
    }
    if(fit * 100 < c->burst_n * 75) return; /* noise */

    const Hop* hop = &scan_hops[c->hop];
    const uint32_t key = 0x55000000u ^ hop->hz ^ ((uint32_t)(te / 50) << 12) ^ (tl / 50);
    const int8_t rssi = (int8_t)c->rssi;
    const bool pwm = tl * 10 > te * 16;
    with_view_model(
        c->app->scanner_view,
        ScanModel * m,
        {
            ScanEntry* e = NULL;
            uint8_t unknown = 0;
            for(uint8_t i = 0; i < m->n; i++) {
                if(m->e[i].kind != KindUnknown) continue;
                unknown++;
                if(m->e[i].key == key) e = &m->e[i];
            }
            if(!e && unknown >= UNKNOWN_MAX) {
                /* reuse the oldest unknown */
                for(uint8_t i = 0; i < m->n; i++)
                    if(m->e[i].kind == KindUnknown && (!e || m->e[i].last < e->last))
                        e = &m->e[i];
                memset(e, 0, sizeof(*e));
            }
            if(!e) e = entry_new(m);
            if(!e->count) {
                e->key = key;
                e->kind = KindUnknown;
                snprintf(e->name, sizeof(e->name), "Unbekannt");
                if(pwm)
                    snprintf(e->info, sizeof(e->info), "PWM %u/%u us", te, tl);
                else
                    snprintf(e->info, sizeof(e->info), "Puls %u us", te);
            }
            e->hz = hop->hz;
            e->hop = c->hop;
            e->count++;
            snprintf(
                e->detail,
                sizeof(e->detail),
                "Kein bekanntes Protokoll\nKurz %u us, lang %u us\n%u Flanken im Burst\n%ux gesehen",
                te,
                tl,
                c->burst_total,
                e->count);
            if(e->count == 1 || rssi > e->rssi) e->rssi = rssi;
            e->last = furi_get_tick();
            copy_pulses(e, c);
            entries_sort(m, e);
        },
        true);
}

static void pair_callback(void* context, bool level, uint32_t duration) {
    ScanCtx* c = context;
    subghz_receiver_decode(c->receiver, level, duration);
    if(duration > 6000) { /* gap: burst over */
        if(c->burst_total >= 24 && !c->burst_decoded) burst_unknown(c);
        c->burst_n = 0;
        c->burst_total = 0;
        c->burst_decoded = false;
        return;
    }
    if(c->burst_n == 0) c->burst_level = level;
    if(c->burst_n < PULSE_N) c->burst[c->burst_n++] = (uint16_t)duration;
    if(c->burst_total < 0xFFFF) c->burst_total++;
}

static void rx_start(ScanCtx* c, uint8_t hop) {
    c->hop = hop;
    c->burst_n = 0;
    c->burst_total = 0;
    c->burst_decoded = false;
    subghz_devices_idle(c->dev);
    subghz_devices_load_preset(c->dev, scan_hops[hop].preset, NULL);
    subghz_devices_set_frequency(c->dev, scan_hops[hop].hz);
    subghz_devices_flush_rx(c->dev);
    subghz_devices_set_rx(c->dev);
    subghz_receiver_reset(c->receiver);
    subghz_devices_start_async_rx(c->dev, subghz_worker_rx_callback, c->worker);
    subghz_worker_start(c->worker);
}

static void rx_stop(ScanCtx* c) {
    if(subghz_worker_is_running(c->worker)) subghz_worker_stop(c->worker);
    subghz_devices_stop_async_rx(c->dev);
    subghz_devices_idle(c->dev);
}

static int32_t scan_thread(void* context) {
    ScanCtx* c = context;
    int8_t fixed = -1;
    uint8_t hop = 0;
    while(c->run) {
        if(c->fixed_request != -2) {
            fixed = c->fixed_request;
            c->fixed_request = -2;
            if(fixed >= 0) hop = (uint8_t)fixed;
        }
        rx_start(c, hop);
        const uint32_t t0 = furi_get_tick();
        uint32_t active = 0;
        while(c->run && c->fixed_request == -2) {
            furi_delay_ms(25);
            c->rssi = subghz_devices_get_rssi(c->dev);
            const uint32_t now = furi_get_tick();
            if(c->rssi > ACTIVE_DBM) active = now;
            with_view_model(
                c->app->scanner_view,
                ScanModel * m,
                {
                    m->hop = hop;
                    m->fixed = fixed;
                    m->rssi = (int8_t)c->rssi;
                },
                true);
            if(fixed >= 0) continue;
            /* dwell 300 ms, stay while active (max 4 s) */
            if(now - t0 > 4000) break;
            if(now - t0 > 300 && (!active || now - active > 700)) break;
        }
        rx_stop(c);
        if(fixed < 0) hop = (uint8_t)((hop + 1) % HOP_N);
    }
    return 0;
}

/* ------------------------------------------------------------- control */

static bool save_entry(const ScanEntry* e, char* name, size_t len) {
    if(!e->sub) return false;
    Storage* storage = furi_record_open(RECORD_STORAGE);
    storage_simply_mkdir(storage, EXT_PATH("subghz"));
    bool ok = false;
    char path[80];
    for(int i = 1; i < 100 && !ok; i++) {
        char clean[16];
        size_t k = 0;
        for(const char* p = e->name; *p && k < sizeof(clean) - 1; p++)
            if((*p >= 'A' && *p <= 'Z') || (*p >= 'a' && *p <= 'z') || (*p >= '0' && *p <= '9'))
                clean[k++] = *p;
        clean[k] = 0;
        snprintf(path, sizeof(path), EXT_PATH("subghz/Scan_%s_%d.sub"), clean, i);
        if(storage_file_exists(storage, path)) continue;
        File* f = storage_file_alloc(storage);
        if(storage_file_open(f, path, FSAM_WRITE, FSOM_CREATE_NEW)) {
            const size_t n = furi_string_size(e->sub);
            ok = storage_file_write(f, furi_string_get_cstr(e->sub), n) == n;
        }
        storage_file_close(f);
        storage_file_free(f);
        if(ok) snprintf(name, len, "Scan_%s_%d.sub", clean, i);
        break;
    }
    furi_record_close(RECORD_STORAGE);
    return ok;
}

static bool scanner_input(InputEvent* event, void* context) {
    RfSpectrumApp* app = context;
    ScanCtx* c = app->scanner;
    bool handled = true;
    if(event->key == InputKeyBack) {
        bool was_detail = false;
        with_view_model(
            app->scanner_view,
            ScanModel * m,
            {
                was_detail = m->detail;
                m->detail = false;
            },
            true);
        return was_detail && event->type == InputTypeShort;
    }
    if(event->type == InputTypeLong && event->key == InputKeyOk) {
        ScanEntry copy;
        bool detail = false;
        bool opened = false;
        with_view_model(
            app->scanner_view,
            ScanModel * m,
            {
                /* list: long press opens the details; details: long press saves */
                if(!m->detail && m->n) {
                    m->detail = true;
                    opened = true;
                }
            },
            true);
        if(opened) return true;
        with_view_model(
            app->scanner_view,
            ScanModel * m,
            {
                detail = m->detail && m->n;
                if(detail) copy = m->e[m->sel];
            },
            false);
        if(!detail) return true;
        /* the FuriString stays owned by the model; it is only read here */
        char name[40];
        const bool ok = save_entry(&copy, name, sizeof(name));
        with_view_model(
            app->scanner_view,
            ScanModel * m,
            {
                snprintf(m->toast, sizeof(m->toast), "%s", ok ? name : "Speichern fehlgeschlagen");
                m->toast_until = furi_get_tick() + 3000;
            },
            true);
        return true;
    }
    if(event->type != InputTypeShort && event->type != InputTypeRepeat) return false;
    switch(event->key) {
    case InputKeyUp:
    case InputKeyDown: {
        const int d = event->key == InputKeyDown ? 1 : -1;
        with_view_model(
            app->scanner_view,
            ScanModel * m,
            {
                if(m->n) {
                    m->sel = (uint8_t)((m->sel + m->n + d) % m->n);
                    if(m->sel < m->top) m->top = m->sel;
                    if(m->sel >= m->top + 5) m->top = m->sel - 4;
                }
            },
            true);
        break;
    }
    case InputKeyLeft:
    case InputKeyRight: {
        int8_t fixed = -1;
        with_view_model(app->scanner_view, ScanModel * m, { fixed = m->fixed; }, false);
        /* Auto -> hop 0 -> ... -> hop N-1 -> Auto */
        int next = fixed + (event->key == InputKeyRight ? 1 : -1);
        if(next < -1) next = HOP_N - 1;
        if(next >= (int)HOP_N) next = -1;
        c->fixed_request = (int8_t)next;
        app->settings.scan_hop = (uint8_t)(next + 1);
        break;
    }
    case InputKeyOk: {
        bool detail = false;
        with_view_model(
            app->scanner_view,
            ScanModel * m,
            {
                detail = m->detail;
                m->detail = false;
            },
            true);
        /* short press: OK menu, or back to the list from the details */
        if(!detail) sdr_open_settings(app, SdrCtxScanner);
        break;
    }
    default:
        handled = false;
        break;
    }
    return handled;
}

static void scanner_enter(void* context) {
    RfSpectrumApp* app = context;
    ScanCtx* c = app->scanner;
    memset(&c->burst, 0, sizeof(c->burst));
    /* band from the OK menu: 0 = hop, k = hop k - 1 fixed */
    c->fixed_request = app->settings.scan_hop ? (int8_t)(app->settings.scan_hop - 1) : -1;
    if(app->settings.beep) sdr_audio_start(app);
    subghz_devices_init();
    c->dev = subghz_devices_get_by_name(SUBGHZ_DEVICE_CC1101_INT_NAME);
    if(!c->dev || !subghz_devices_begin(c->dev)) {
        FURI_LOG_E(TAG, "no CC1101");
        c->dev = NULL;
        return;
    }
    furi_hal_power_insomnia_enter();
    c->env = subghz_environment_alloc();
    subghz_environment_set_protocol_registry(c->env, (void*)&subghz_protocol_registry);
    subghz_environment_load_keystore(c->env, SUBGHZ_KEYSTORE_DIR_NAME);
    c->receiver = subghz_receiver_alloc_init(c->env);
    subghz_receiver_set_filter(c->receiver, SubGhzProtocolFlag_Decodable);
    subghz_receiver_set_rx_callback(c->receiver, rx_callback, c);
    c->worker = subghz_worker_alloc();
    subghz_worker_set_pair_callback(c->worker, pair_callback);
    subghz_worker_set_context(c->worker, c);
    c->run = true;
    c->thread = furi_thread_alloc_ex("SdrScan", 4 * 1024, scan_thread, c);
    furi_thread_start(c->thread);
}

static void scanner_exit(void* context) {
    RfSpectrumApp* app = context;
    ScanCtx* c = app->scanner;
    sdr_audio_stop();
    if(!c->dev) return;
    c->run = false;
    furi_thread_join(c->thread);
    furi_thread_free(c->thread);
    c->thread = NULL;
    subghz_worker_free(c->worker);
    subghz_receiver_free(c->receiver);
    subghz_environment_free(c->env);
    subghz_devices_sleep(c->dev);
    subghz_devices_end(c->dev);
    subghz_devices_deinit();
    furi_hal_power_insomnia_exit();
    c->dev = NULL;
}

static uint32_t scanner_previous(void* context) {
    UNUSED(context);
    return SdrViewMenu;
}

View* scanner_view_alloc(RfSpectrumApp* app) {
    ScanCtx* c = calloc(1, sizeof(ScanCtx));
    c->app = app;
    app->scanner = c;
    View* view = view_alloc();
    view_allocate_model(view, ViewModelTypeLocking, sizeof(ScanModel));
    view_set_context(view, app);
    view_set_draw_callback(view, scanner_draw);
    view_set_input_callback(view, scanner_input);
    view_set_enter_callback(view, scanner_enter);
    view_set_exit_callback(view, scanner_exit);
    view_set_previous_callback(view, scanner_previous);
    with_view_model(view, ScanModel * m, { m->fixed = -1; }, false);
    return view;
}

void scanner_view_free(RfSpectrumApp* app) {
    with_view_model(
        app->scanner_view,
        ScanModel * m,
        {
            for(uint8_t i = 0; i < m->n; i++)
                if(m->e[i].sub) furi_string_free(m->e[i].sub);
            m->n = 0;
        },
        false);
    view_free(app->scanner_view);
    free(app->scanner);
    app->scanner = NULL;
}
