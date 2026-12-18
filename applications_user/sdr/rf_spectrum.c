/* SDR app, spectrum part: analyzer / waterfall for all radios of the T-Embed.
 *
 *   Sub-GHz (CC1101)      300-348, 387-464, 779-928 MHz, RSSI sweep
 *   2.4 GHz (nRF24)       2400-2525 MHz, RPD occupancy
 *   2.4 GHz (ESP32-SDR)   2400-2484 MHz, FFT of raw I/Q (ESP-SDR capture)
 *   2.4 GHz kombiniert    ESP32-SDR trace + nRF24 occupancy overlay
 *   WLAN-Kanaele          access points per Wi-Fi channel
 *
 * Controls (T-Embed): turn = marker, press+turn = band / fast marker,
 * press = OK menu (all settings), long press = display mode (Live, Peak, Wasserfall, Split), Back = menu. */
#include "rf_spectrum.h"
#include "spectrum_hd.h"

#include <gui/elements.h>
#include <input/input.h>
#include <string.h>

#define TAG "RfSpectrum"

static const SourceDriver* const drivers[SourceCount] = {
    [SourceCc1101] = &source_cc1101,
    [SourceNrf24] = &source_nrf24,
    [SourceEspSdr] = &source_espsdr,
    [SourceCombined24] = &source_combined24,
    [SourceWifi] = &source_wifi,
};

static const char* const mode_names[DisplayCount] = {"Live", "Peak", "Wasserf.", "Split"};

/* 4x4 Bayer matrix for a grey-scale waterfall on the monochrome screen. */
static const uint8_t bayer4[4][4] = {
    {0, 8, 2, 10},
    {12, 4, 14, 6},
    {3, 11, 1, 9},
    {15, 7, 13, 5},
};

/* ---------------------------------------------------------------- drawing */

static int level_to_y(const SpecWindow* win, float level, int y0, int y1) {
    float t = (level - win->db_min) / (win->db_max - win->db_min);
    if(t < 0.0f) t = 0.0f;
    if(t > 1.0f) t = 1.0f;
    return y1 - (int)(t * (float)(y1 - y0) + 0.5f);
}

#define MONO_K (SPEC_W / 128)

static float col_max(const float* v, int x) {
    float r = SPEC_NONE;
    for(int j = 0; j < MONO_K; j++)
        if(v[x * MONO_K + j] > r) r = v[x * MONO_K + j];
    return r;
}

static void draw_trace(Canvas* canvas, const SpecModel* m, int y0, int y1, bool peak) {
    for(int x = 0; x < 128; x++) {
        const float lv = col_max(m->level, x);
        if(lv <= SPEC_NONE) continue;
        const int y = level_to_y(&m->win, lv, y0, y1);
        if(y < y1) canvas_draw_line(canvas, x, y, x, y1);
        const float pk = col_max(m->peak, x);
        if(peak && pk > SPEC_NONE) {
            canvas_draw_dot(canvas, x, level_to_y(&m->win, pk, y0, y1));
        }
    }
    canvas_draw_line(canvas, 0, y1, 127, y1);
}

static void draw_waterfall(Canvas* canvas, const SpecModel* m, int y0, int rows) {
    if(rows > (int)m->wf_count) rows = m->wf_count;
    for(int r = 0; r < rows; r++) {
        const uint8_t* row = m->wf[(m->wf_head + WF_ROWS - r) % WF_ROWS];
        const int y = y0 + r;
        for(int x = 0; x < 128; x++) {
            if(row[x * MONO_K] > bayer4[y & 3][x & 3] * 16 + 8) canvas_draw_dot(canvas, x, y);
        }
    }
}

static void draw_overlay(Canvas* canvas, const SpecModel* m, int y0) {
    /* nRF24 occupancy hangs from the top edge, max 8 px */
    for(int x = 0; x < 128; x++) {
        const int h = (m->overlay[x * MONO_K] * 8 + 50) / 100;
        if(h > 0) canvas_draw_line(canvas, x, y0, x, y0 + h - 1);
    }
}

static void draw_marker(Canvas* canvas, int x, int y0, int y1) {
    canvas_set_color(canvas, ColorXOR);
    for(int y = y0; y <= y1; y += 2) canvas_draw_dot(canvas, x, y);
    canvas_set_color(canvas, ColorBlack);
}

void spectrum_format_freq(char* out, size_t len, const SpecWindow* win, uint8_t x) {
    const uint64_t hz = (uint64_t)win->f_start_khz * 1000u + (uint64_t)win->f_step_hz * x +
                        win->f_step_hz / 2;
    if(win->f_step_hz >= 1000000u) {
        snprintf(out, len, "%lu MHz", (unsigned long)(hz / 1000000u));
    } else {
        const uint32_t khz = (uint32_t)(hz / 1000u);
        snprintf(out, len, "%lu.%03lu", (unsigned long)(khz / 1000u), (unsigned long)(khz % 1000u));
    }
}

static void spectrum_draw(Canvas* canvas, void* model) {
    SpecModel* m = model;
    canvas_clear(canvas);
    if(spectrum_draw_hd(m, drivers[m->source]->name, mode_names[m->mode])) return;
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontSecondary);

    canvas_draw_str(canvas, 0, 7, m->win.title[0] ? m->win.title : drivers[m->source]->name);
    char info[16];
    if(m->source == SourceCombined24 && !m->status[0] && m->sweeps) {
        snprintf(info, sizeof(info), "nRF %u%%", m->overlay[m->marker]);
    } else {
        snprintf(info, sizeof(info), "%s", m->info);
    }
    if(info[0]) canvas_draw_str_aligned(canvas, 127, 0, AlignRight, AlignTop, info);

    if(m->status[0]) {
        elements_multiline_text_aligned(canvas, 64, 32, AlignCenter, AlignCenter, m->status);
        canvas_draw_str_aligned(canvas, 64, 63, AlignCenter, AlignBottom, "Zurueck: Menue");
        return;
    }
    if(m->sweeps == 0) {
        canvas_draw_str_aligned(canvas, 64, 32, AlignCenter, AlignCenter, "Messe ...");
        return;
    }

    switch(m->mode) {
    case DisplaySpectrum:
    case DisplayPeak:
        if(m->has_overlay) draw_overlay(canvas, m, 10);
        draw_trace(canvas, m, m->has_overlay ? 19 : 10, 53, m->mode == DisplayPeak);
        draw_marker(canvas, m->marker / MONO_K, 10, 53);
        break;
    case DisplayWaterfall:
        draw_waterfall(canvas, m, 10, WF_ROWS);
        draw_marker(canvas, m->marker / MONO_K, 10, 53);
        break;
    case DisplaySplit:
    default:
        if(m->has_overlay) draw_overlay(canvas, m, 10);
        draw_trace(canvas, m, m->has_overlay ? 15 : 10, 30, false);
        draw_waterfall(canvas, m, 31, 23);
        draw_marker(canvas, m->marker / MONO_K, 10, 53);
        break;
    }

    /* footer: marker frequency and level, display mode */
    char freq[16], line[40];
    spectrum_format_freq(freq, sizeof(freq), &m->win, m->marker);
    const float lv = m->level[m->marker];
    if(lv <= SPEC_NONE) {
        snprintf(line, sizeof(line), "%s  --", freq);
    } else if(m->win.db_min >= 0.0f) {
        snprintf(line, sizeof(line), "%s %d%s", freq, (int)lv, m->win.unit);
    } else {
        snprintf(line, sizeof(line), "%s %d %s", freq, (int)(lv - 0.5f), m->win.unit);
    }
    canvas_draw_str(canvas, 0, 63, line);
    canvas_draw_str_aligned(canvas, 127, 63, AlignRight, AlignBottom, mode_names[m->mode]);
}

/* ----------------------------------------------------------------- worker */

static void model_reset(SpecModel* m, SourceId source, DisplayMode mode) {
    const uint8_t marker = m->marker;
    memset(m, 0, sizeof(SpecModel));
    m->source = source;
    m->mode = mode;
    m->marker = marker;
    for(int x = 0; x < SPEC_W; x++) {
        m->level[x] = SPEC_NONE;
        m->peak[x] = SPEC_NONE;
    }
}

static void model_push(
    SpecModel* m,
    const SpecWindow* win,
    const float* level,
    const uint8_t* overlay,
    bool has_overlay,
    const char* info,
    const SdrSettings* st) {
    const bool new_window = m->win.f_start_khz != win->f_start_khz ||
                            m->win.f_step_hz != win->f_step_hz ||
                            strcmp(m->win.title, win->title) != 0;
    if(new_window) {
        for(int x = 0; x < SPEC_W; x++) m->peak[x] = SPEC_NONE;
        m->wf_count = 0;
    }
    m->win = *win;
    m->has_overlay = has_overlay;
    memcpy(m->overlay, overlay, SPEC_W);
    snprintf(m->info, sizeof(m->info), "%s", info);

    /* Waterfall contrast follows the noise floor: black starts a few dB
     * above the 25th percentile of this sweep. */
    float wf_lo = win->db_min, wf_hi = win->db_max;
    if(win->db_min < 0.0f) {
        float sorted[SPEC_W];
        int n = 0;
        for(int x = 0; x < SPEC_W; x++) {
            if(level[x] <= SPEC_NONE) continue;
            int i = n++;
            while(i > 0 && sorted[i - 1] > level[x]) {
                sorted[i] = sorted[i - 1];
                i--;
            }
            sorted[i] = level[x];
        }
        if(n > 0) {
            wf_lo = sorted[n / 4] + 3.0f;
            wf_hi = wf_lo + 35.0f;
        }
    } else {
        wf_lo = 5.0f;
    }

    /* waterfall speed: a row every 1st, 2nd or 4th sweep */
    const uint32_t every = 1u << (st->spec_wf_speed > 2 ? 2 : st->spec_wf_speed);
    const bool wf_row = (m->sweeps % every) == 0;
    static const float decay[3] = {0.0f, 0.5f, 2.0f};
    const float dk = decay[st->spec_peak > 2 ? 0 : st->spec_peak];
    for(int x = 0; x < SPEC_W; x++) {
        m->level[x] = level[x];
        if(dk > 0.0f && m->peak[x] > SPEC_NONE) {
            m->peak[x] -= dk;
            if(m->peak[x] < win->db_min) m->peak[x] = SPEC_NONE;
        }
        if(level[x] > m->peak[x]) m->peak[x] = level[x];
    }
    if(!wf_row) {
        m->sweeps++;
        m->status[0] = '\0';
        return;
    }
    m->wf_head = (m->wf_head + 1) % WF_ROWS;
    uint8_t* row = m->wf[m->wf_head];
    for(int x = 0; x < SPEC_W; x++) {
        if(level[x] <= SPEC_NONE) {
            row[x] = 0;
        } else {
            float t = (level[x] - wf_lo) / (wf_hi - wf_lo);
            if(t < 0.0f) t = 0.0f;
            if(t > 1.0f) t = 1.0f;
            row[x] = (uint8_t)(t * 255.0f);
        }
    }
    if(m->wf_count < WF_ROWS) m->wf_count++;
    m->sweeps++;
    m->status[0] = '\0';
}

/* Sources other than the CC1101 deliver SPEC_SRC_W columns: spread them over
 * SPEC_W (linear between neighbours, so the HD curve stays smooth). */
static void spread_columns(float* level, uint8_t* overlay, SpecWindow* win) {
    const int k = SPEC_W / SPEC_SRC_W;
    for(int x = SPEC_SRC_W - 1; x >= 0; x--) {
        const float a = level[x];
        const float b = x + 1 < SPEC_SRC_W ? level[x + 1] : a;
        const uint8_t o = overlay[x];
        for(int j = k - 1; j >= 0; j--) {
            float v = a;
            if(a > SPEC_NONE && b > SPEC_NONE) v = a + (b - a) * (float)j / (float)k;
            level[x * k + j] = v;
            overlay[x * k + j] = o;
        }
    }
    win->f_step_hz /= (uint32_t)k;
}

static void set_status(RfSpectrumApp* app, const char* text) {
    with_view_model(
        app->view, SpecModel * m, { snprintf(m->status, sizeof(m->status), "%s", text); }, true);
}

static int32_t worker_thread(void* context) {
    RfSpectrumApp* app = context;
    const SourceDriver* drv = drivers[app->source];
    char err[32] = {0};

    if(!drv->start(app, err, sizeof(err))) {
        set_status(app, err[0] ? err : "Start fehlgeschlagen");
        drv->stop(app);
        return 0;
    }

    float level[SPEC_W];
    uint8_t overlay[SPEC_W];
    SpecWindow win;
    char info[16];
    int failures = 0;
    bool audio_started = false;
    float* avg = malloc(sizeof(float) * SPEC_W);
    bool avg_valid = false;
    uint32_t avg_start = 0, avg_step = 0;
    if(!avg) {
        set_status(app, "Kein Speicher");
        drv->stop(app);
        return 0;
    }

    while(app->worker_run) {
        memset(overlay, 0, sizeof(overlay));
        memset(&win, 0, sizeof(win));
        info[0] = '\0';
        uint8_t marker = 0;
        with_view_model(app->view, SpecModel * m, { marker = m->marker; }, false);
        bool listened = false;
        if(app->source == SourceCc1101 && app->settings.listen != ListenOff) {
            if(!audio_started) audio_started = sdr_audio_start(app);
            sdr_audio_set_volume(app->settings.volume);
            listened = cc1101_listen(app, marker, level, &win, info);
        } else if(app->source == SourceCc1101) {
            cc1101_listen(app, marker, level, &win, info); /* switches listening off */
        }
        if(!listened && !drv->sweep(app, level, overlay, &win, info)) {
            if(!app->worker_run) break;
            /* CC1101 aborts a sweep when the band changes: not an error */
            if(app->source == SourceCc1101) continue;
            if(++failures >= 3) {
                set_status(app, "Messung fehlgeschlagen");
                break;
            }
            furi_delay_ms(300);
            continue;
        }
        failures = 0;
        if(app->source != SourceCc1101) spread_columns(level, overlay, &win);
        const bool has_overlay = app->source == SourceCombined24;

        /* averaging over 2, 4 or 8 sweeps (exponential), reset when the window changes */
        const uint8_t avg_k = app->settings.spec_avg > 3 ? 3 : app->settings.spec_avg;
        if(avg_k && !listened) {
            const bool same = avg_valid && avg_start == win.f_start_khz && avg_step == win.f_step_hz;
            const float a = 1.0f / (float)(1u << avg_k);
            for(int x = 0; x < SPEC_W; x++) {
                if(level[x] <= SPEC_NONE || !same || avg[x] <= SPEC_NONE) {
                    avg[x] = level[x];
                } else {
                    avg[x] += (level[x] - avg[x]) * a;
                }
                level[x] = avg[x];
            }
            avg_valid = true;
            avg_start = win.f_start_khz;
            avg_step = win.f_step_hz;
        } else {
            avg_valid = false;
        }
        /* scale */
        if(win.db_min < 0.0f) {
            static const float lo[4] = {0.0f, -110.0f, -120.0f, -100.0f};
            static const float hi[4] = {0.0f, -30.0f, -20.0f, -60.0f};
            const uint8_t r = app->settings.spec_range > 3 ? 0 : app->settings.spec_range;
            if(r) {
                win.db_min = lo[r];
                win.db_max = hi[r];
            }
        }
        with_view_model(
            app->view,
            SpecModel * m,
            { model_push(m, &win, level, overlay, has_overlay, info, &app->settings); },
            true);
        furi_delay_ms(5);
    }
    drv->stop(app);
    if(audio_started) sdr_audio_stop();
    free(avg);
    return 0;
}

static void spectrum_enter(void* context) {
    RfSpectrumApp* app = context;
    with_view_model(
        app->view,
        SpecModel * m,
        { model_reset(m, app->source, (DisplayMode)(app->settings.spec_mode % DisplayCount)); },
        true);
    app->cc1101_preset = app->settings.cc_preset % cc1101_preset_count();
    app->worker_run = true;
    app->worker = furi_thread_alloc_ex("RfSpectrum", 8 * 1024, worker_thread, app);
    furi_thread_start(app->worker);
}

static void spectrum_exit(void* context) {
    RfSpectrumApp* app = context;
    if(!app->worker) return;
    app->worker_run = false;
    furi_thread_join(app->worker);
    furi_thread_free(app->worker);
    app->worker = NULL;
}

static bool spectrum_input(InputEvent* event, void* context) {
    RfSpectrumApp* app = context;
    if(event->key == InputKeyOk) {
        if(event->type == InputTypeShort) {
            /* OK menu: all settings of the spectrum (the worker stops while it is open) */
            sdr_open_settings(app, SdrCtxSpectrum);
            return true;
        }
        if(event->type == InputTypeLong) {
            uint8_t mode = 0;
            with_view_model(
                app->view,
                SpecModel * m,
                {
                    m->mode = (DisplayMode)((m->mode + 1) % DisplayCount);
                    mode = m->mode;
                },
                true);
            app->settings.spec_mode = mode;
            return true;
        }
        return false;
    }
    if(event->type != InputTypeShort && event->type != InputTypeRepeat) return false;

    bool handled = true;
    const int fine = 1 << (app->settings.marker_step > 3 ? 3 : app->settings.marker_step);
    switch(event->key) {
    case InputKeyUp:
    case InputKeyDown: {
        const int step = event->key == InputKeyDown ? fine : -fine;
        with_view_model(
            app->view,
            SpecModel * m,
            { m->marker = (uint8_t)((m->marker + SPEC_W + step) % SPEC_W); },
            true);
        break;
    }
    case InputKeyLeft:
    case InputKeyRight: {
        const int dir = event->key == InputKeyRight ? 1 : -1;
        if(app->source == SourceCc1101 && app->settings.listen == ListenOff) {
            const int n = cc1101_preset_count();
            app->cc1101_preset = (uint8_t)((app->cc1101_preset + n + dir) % n);
            app->settings.cc_preset = app->cc1101_preset;
        } else {
            /* listening: Left/Right move the marker fast (tune) */
            with_view_model(
                app->view,
                SpecModel * m,
                { m->marker = (uint8_t)((m->marker + SPEC_W + dir * 16) % SPEC_W); },
                true);
        }
        break;
    }
    default:
        handled = false;
        break;
    }
    return handled;
}

static uint32_t spectrum_previous(void* context) {
    UNUSED(context);
    return SdrViewMenu;
}

/* ------------------------------------------------------------------ setup */

View* spectrum_view_alloc(RfSpectrumApp* app) {
    View* view = view_alloc();
    view_allocate_model(view, ViewModelTypeLocking, sizeof(SpecModel));
    view_set_context(view, app);
    view_set_draw_callback(view, spectrum_draw);
    view_set_input_callback(view, spectrum_input);
    view_set_enter_callback(view, spectrum_enter);
    view_set_exit_callback(view, spectrum_exit);
    view_set_previous_callback(view, spectrum_previous);
    with_view_model(
        view,
        SpecModel * m,
        {
            m->mode = DisplaySplit;
            m->marker = SPEC_W / 2;
        },
        false);
    return view;
}

const char* spectrum_source_name(SourceId source) {
    return drivers[source]->name;
}
