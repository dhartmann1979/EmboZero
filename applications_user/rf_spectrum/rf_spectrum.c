/* RF Spektrum: spectrum analyzer / waterfall for all radios of the T-Embed.
 *
 *   Sub-GHz (CC1101)      300-348, 387-464, 779-928 MHz, RSSI sweep
 *   2.4 GHz (nRF24)       2400-2525 MHz, RPD occupancy
 *   2.4 GHz (ESP32-SDR)   2400-2484 MHz, FFT of raw I/Q (ESP-SDR capture)
 *   2.4 GHz kombiniert    ESP32-SDR trace + nRF24 occupancy overlay
 *   WLAN-Kanaele          access points per Wi-Fi channel
 *
 * Controls (T-Embed): turn = marker, press+turn = band / fast marker,
 * press = display mode (Live, Peak, Wasserfall, Split), Back = menu. */
#include "rf_spectrum.h"

#include <gui/elements.h>
#include <input/input.h>
#include <esp_sdr/esp_sdr.h>
#include <power/power_service/power.h>
#include <string.h>

#define TAG "RfSpectrum"

typedef enum {
    ViewMenu,
    ViewSpectrum,
    ViewDialog,
} ViewId;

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

static void draw_trace(Canvas* canvas, const SpecModel* m, int y0, int y1, bool peak) {
    for(int x = 0; x < SPEC_W; x++) {
        if(m->level[x] <= SPEC_NONE) continue;
        const int y = level_to_y(&m->win, m->level[x], y0, y1);
        if(y < y1) canvas_draw_line(canvas, x, y, x, y1);
        if(peak && m->peak[x] > SPEC_NONE) {
            canvas_draw_dot(canvas, x, level_to_y(&m->win, m->peak[x], y0, y1));
        }
    }
    canvas_draw_line(canvas, 0, y1, SPEC_W - 1, y1);
}

static void draw_waterfall(Canvas* canvas, const SpecModel* m, int y0, int rows) {
    if(rows > (int)m->wf_count) rows = m->wf_count;
    for(int r = 0; r < rows; r++) {
        const uint8_t* row = m->wf[(m->wf_head + WF_ROWS - r) % WF_ROWS];
        const int y = y0 + r;
        for(int x = 0; x < SPEC_W; x++) {
            if(row[x] > bayer4[y & 3][x & 3] * 16 + 8) canvas_draw_dot(canvas, x, y);
        }
    }
}

static void draw_overlay(Canvas* canvas, const SpecModel* m, int y0) {
    /* nRF24 occupancy hangs from the top edge, max 8 px */
    for(int x = 0; x < SPEC_W; x++) {
        const int h = (m->overlay[x] * 8 + 50) / 100;
        if(h > 0) canvas_draw_line(canvas, x, y0, x, y0 + h - 1);
    }
}

static void draw_marker(Canvas* canvas, int x, int y0, int y1) {
    canvas_set_color(canvas, ColorXOR);
    for(int y = y0; y <= y1; y += 2) canvas_draw_dot(canvas, x, y);
    canvas_set_color(canvas, ColorBlack);
}

static void format_freq(char* out, size_t len, const SpecWindow* win, uint8_t x) {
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
        draw_marker(canvas, m->marker, 10, 53);
        break;
    case DisplayWaterfall:
        draw_waterfall(canvas, m, 10, WF_ROWS);
        draw_marker(canvas, m->marker, 10, 53);
        break;
    case DisplaySplit:
    default:
        if(m->has_overlay) draw_overlay(canvas, m, 10);
        draw_trace(canvas, m, m->has_overlay ? 15 : 10, 30, false);
        draw_waterfall(canvas, m, 31, 23);
        draw_marker(canvas, m->marker, 10, 53);
        break;
    }

    /* footer: marker frequency and level, display mode */
    char freq[16], line[40];
    format_freq(freq, sizeof(freq), &m->win, m->marker);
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

static void model_reset(SpecModel* m, SourceId source) {
    const DisplayMode mode = m->mode;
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
    const char* info) {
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

    m->wf_head = (m->wf_head + 1) % WF_ROWS;
    uint8_t* row = m->wf[m->wf_head];
    for(int x = 0; x < SPEC_W; x++) {
        m->level[x] = level[x];
        if(level[x] > m->peak[x]) m->peak[x] = level[x];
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

    while(app->worker_run) {
        memset(overlay, 0, sizeof(overlay));
        memset(&win, 0, sizeof(win));
        info[0] = '\0';
        if(!drv->sweep(app, level, overlay, &win, info)) {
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
        const bool has_overlay = app->source == SourceCombined24;
        with_view_model(
            app->view,
            SpecModel * m,
            { model_push(m, &win, level, overlay, has_overlay, info); },
            true);
        furi_delay_ms(5);
    }
    drv->stop(app);
    return 0;
}

static void spectrum_enter(void* context) {
    RfSpectrumApp* app = context;
    with_view_model(app->view, SpecModel * m, { model_reset(m, app->source); }, true);
    app->worker_run = true;
    app->worker = furi_thread_alloc_ex("RfSpectrum", 6 * 1024, worker_thread, app);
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
    if(event->type != InputTypeShort && event->type != InputTypeRepeat) return false;

    bool handled = true;
    switch(event->key) {
    case InputKeyUp:
    case InputKeyDown: {
        const int step = event->key == InputKeyDown ? 1 : -1;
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
        if(app->source == SourceCc1101) {
            const int n = cc1101_preset_count();
            app->cc1101_preset = (uint8_t)((app->cc1101_preset + n + dir) % n);
        } else {
            with_view_model(
                app->view,
                SpecModel * m,
                { m->marker = (uint8_t)((m->marker + SPEC_W + dir * 8) % SPEC_W); },
                true);
        }
        break;
    }
    case InputKeyOk:
        if(event->type != InputTypeShort) break;
        with_view_model(
            app->view, SpecModel * m, { m->mode = (DisplayMode)((m->mode + 1) % DisplayCount); }, true);
        break;
    default:
        handled = false;
        break;
    }
    return handled;
}

static uint32_t spectrum_previous(void* context) {
    UNUSED(context);
    return ViewMenu;
}

/* ------------------------------------------------------------------- menu */

static void dialog_result(DialogExResult result, void* context) {
    RfSpectrumApp* app = context;
    if(result == DialogExResultRight) {
        esp_sdr_arm_for_next_boot();
        Power* power = furi_record_open(RECORD_POWER);
        power_reboot(power, PowerBootModeNormal);
        furi_record_close(RECORD_POWER);
    } else {
        view_dispatcher_switch_to_view(app->view_dispatcher, ViewMenu);
    }
}

static void menu_callback(void* context, uint32_t index) {
    RfSpectrumApp* app = context;
    if(index >= SourceCount) return;
    app->source = (SourceId)index;
    if((index == SourceEspSdr || index == SourceCombined24) &&
       esp_sdr_get_state() == EspSdrStateNeedsReboot) {
        dialog_ex_reset(app->dialog);
        dialog_ex_set_header(app->dialog, "ESP32-SDR", 64, 2, AlignCenter, AlignTop);
        dialog_ex_set_text(
            app->dialog,
            "Braucht 64 KB RAM bis\nzum naechsten Neustart.\nJetzt neu starten?",
            64,
            34,
            AlignCenter,
            AlignCenter);
        dialog_ex_set_left_button_text(app->dialog, "Zurueck");
        dialog_ex_set_right_button_text(app->dialog, "Neustart");
        dialog_ex_set_result_callback(app->dialog, dialog_result);
        dialog_ex_set_context(app->dialog, app);
        view_dispatcher_switch_to_view(app->view_dispatcher, ViewDialog);
        return;
    }
    view_dispatcher_switch_to_view(app->view_dispatcher, ViewSpectrum);
}

static uint32_t exit_previous(void* context) {
    UNUSED(context);
    return VIEW_NONE;
}

static uint32_t dialog_previous(void* context) {
    UNUSED(context);
    return ViewMenu;
}

int32_t rf_spectrum_app(void* p) {
    UNUSED(p);
    RfSpectrumApp* app = calloc(1, sizeof(RfSpectrumApp));
    app->sdr_rate = EspSdrRate40M;

    app->gui = furi_record_open(RECORD_GUI);
    app->view_dispatcher = view_dispatcher_alloc();
    view_dispatcher_attach_to_gui(app->view_dispatcher, app->gui, ViewDispatcherTypeFullscreen);

    app->menu = submenu_alloc();
    submenu_set_header(app->menu, "RF Spektrum");
    for(uint32_t i = 0; i < SourceCount; i++) {
        submenu_add_item(app->menu, drivers[i]->name, i, menu_callback, app);
    }
    view_set_previous_callback(submenu_get_view(app->menu), exit_previous);
    view_dispatcher_add_view(app->view_dispatcher, ViewMenu, submenu_get_view(app->menu));

    app->view = view_alloc();
    view_allocate_model(app->view, ViewModelTypeLocking, sizeof(SpecModel));
    view_set_context(app->view, app);
    view_set_draw_callback(app->view, spectrum_draw);
    view_set_input_callback(app->view, spectrum_input);
    view_set_enter_callback(app->view, spectrum_enter);
    view_set_exit_callback(app->view, spectrum_exit);
    view_set_previous_callback(app->view, spectrum_previous);
    with_view_model(
        app->view,
        SpecModel * m,
        {
            m->mode = DisplaySplit;
            m->marker = 64;
        },
        false);
    view_dispatcher_add_view(app->view_dispatcher, ViewSpectrum, app->view);

    app->dialog = dialog_ex_alloc();
    view_set_previous_callback(dialog_ex_get_view(app->dialog), dialog_previous);
    view_dispatcher_add_view(app->view_dispatcher, ViewDialog, dialog_ex_get_view(app->dialog));

    view_dispatcher_switch_to_view(app->view_dispatcher, ViewMenu);
    view_dispatcher_run(app->view_dispatcher);

    /* the exit callback has stopped the worker when leaving the view */
    view_dispatcher_remove_view(app->view_dispatcher, ViewMenu);
    view_dispatcher_remove_view(app->view_dispatcher, ViewSpectrum);
    view_dispatcher_remove_view(app->view_dispatcher, ViewDialog);
    submenu_free(app->menu);
    view_free(app->view);
    dialog_ex_free(app->dialog);
    view_dispatcher_free(app->view_dispatcher);
    furi_record_close(RECORD_GUI);
    free(app);
    return 0;
}
