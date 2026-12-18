/* Meshtastic / MeshCore receiver: talks to an external LoRa node over Wi-Fi
 * (TCP) or the UART header and shows what the node hears.
 *
 * Meshtastic: want_config on connect (node DB, own node), then every
 *             received packet; heartbeat every 60 s keeps the API open.
 * MeshCore:   device query + app start, contact list, then message sync
 *             whenever the node signals waiting messages; raw packet log
 *             (PUSH_CODE_LOG_RX_DATA) for everything on the air.
 * Left/Right: reconnect. */
#include "rf_spectrum.h"
#include "decoder_view.h"
#include "mesh_link.h"
#include "mesh_proto.h"

#include <furi_hal_random.h>
#include <string.h>

#define MT_PORT 4403
#define MC_PORT 5000
#define HEARTBEAT_MS 60000
#define SYNC_POLL_MS 15000
#define RETRY_MS 5000

static const uint32_t baud_table[] = {115200, 57600, 38400, 19200, 9600};

uint32_t sdr_mesh_baud(uint8_t index) {
    return baud_table[index < COUNT_OF(baud_table) ? index : 0];
}

uint8_t sdr_mesh_baud_count(void) {
    return COUNT_OF(baud_table);
}

typedef struct {
    RfSpectrumApp* app;
    bool meshcore;
    bool reconnect_now;
    union {
        MtState mt;
        McState mc;
    } st;
} MeshCtx;

static void on_emit(void* context, const char* meta, const char* text, int rssi) {
    MeshCtx* c = context;
    RfSpectrumApp* app = c->app;
    decoder_view_add(app->decoder_view, meta, text);
    if(app->settings.beep) sdr_audio_beep(c->meshcore ? 1600 : 1200, 50);
    if(rssi != MESH_NO_RSSI) {
        /* -130..-40 dBm on the level strip */
        int lv = (rssi + 130) * 100 / 90;
        if(lv < 0) lv = 0;
        decoder_view_push_level(app->decoder_view, (uint8_t)lv);
    }
    if(app->settings.log_to_sd) {
        char line[MESH_META_LEN + MESH_TEXT_LEN + 16];
        snprintf(line, sizeof(line), "%d;%s;%s", rssi == MESH_NO_RSSI ? 0 : rssi, meta, text);
        sdr_log(app, c->meshcore ? "meshcore.csv" : "meshtastic.csv", line);
    }
}

static void on_info(void* context, const char* info) {
    MeshCtx* c = context;
    decoder_view_set_info(c->app->decoder_view, info);
}

static void set_clock(MeshCtx* c) {
    char* clock = c->meshcore ? c->st.mc.clock : c->st.mt.clock;
    sdr_clock(clock, 8);
}

static bool send(MeshLinkConn* link, const uint8_t* data, size_t len) {
    return mesh_link_write(link, data, len);
}

/* One session: connect, handshake, receive until the link drops, Back or a
 * reconnect request. Returns false when the worker should stop. */
static bool session(MeshCtx* c) {
    RfSpectrumApp* app = c->app;
    const SdrSettings* s = &app->settings;
    const MeshLink type = (MeshLink)s->mesh_link;
    const char* host = c->meshcore ? s->meshcore_host : s->meshtastic_host;

    char err[64];
    char status[80];
    if(type == MeshLinkWifi) {
        snprintf(status, sizeof(status), "Verbinde mit\n%s ...", host[0] ? host : "(keine Adresse)");
    } else {
        snprintf(status, sizeof(status), "Oeffne UART\n%lu Baud ...", (unsigned long)sdr_mesh_baud(s->mesh_baud));
    }
    decoder_view_set_status(app->decoder_view, status);

    MeshLinkConn* link = mesh_link_open(
        type,
        host,
        c->meshcore ? MC_PORT : MT_PORT,
        sdr_mesh_baud(s->mesh_baud),
        &app->dec_run,
        err,
        sizeof(err));
    if(!link) {
        decoder_view_set_status(app->decoder_view, err);
        /* configuration problems need the user: no retry loop */
        return false;
    }
    decoder_view_set_status(app->decoder_view, "");
    decoder_view_set_info(app->decoder_view, type == MeshLinkWifi ? "WLAN" : "UART");

    uint8_t buf[256];
    size_t n;
    if(c->meshcore) {
        mc_init(&c->st.mc, on_emit, on_info, c);
        set_clock(c);
        n = mc_build_device_query(buf);
        send(link, buf, n);
        furi_delay_ms(100);
        n = mc_build_app_start(buf, "T-Embed SDR");
        send(link, buf, n);
        furi_delay_ms(100);
        n = mc_build_get_contacts(buf);
        send(link, buf, n);
        c->st.mc.want_sync = true;
    } else {
        mt_init(&c->st.mt, on_emit, on_info, c);
        set_clock(c);
        n = mt_build_want_config(buf, furi_hal_random_get() | 1u);
        send(link, buf, n);
    }

    uint32_t last_tx = furi_get_tick(), last_sync = 0;
    bool ok = true;
    while(app->dec_run) {
        if(app->dec_key) {
            app->dec_key = 0;
            c->reconnect_now = true;
            decoder_view_set_status(app->decoder_view, "Neu verbinden ...");
            break;
        }
        const int r = mesh_link_read(link, buf, sizeof(buf), 50);
        if(r < 0) {
            decoder_view_set_status(app->decoder_view, "Verbindung getrennt.\nNeuer Versuch ...");
            break;
        }
        const uint32_t now = furi_get_tick();
        if(r > 0) {
            set_clock(c);
            if(c->meshcore) {
                mc_feed(&c->st.mc, buf, (size_t)r);
            } else {
                mt_feed(&c->st.mt, buf, (size_t)r);
            }
        }
        if(c->meshcore) {
            McState* mc = &c->st.mc;
            /* fetch waiting messages one by one; poll now and then as well */
            if((mc->want_sync && now - last_sync >= 200) || now - last_sync >= SYNC_POLL_MS) {
                last_sync = now;
                n = mc_build_sync_next(buf);
                ok = send(link, buf, n);
                last_tx = now;
            }
        } else if(now - last_tx >= HEARTBEAT_MS) {
            n = mt_build_heartbeat(buf);
            ok = send(link, buf, n);
            last_tx = now;
        }
        if(!ok) {
            decoder_view_set_status(app->decoder_view, "Senden fehlgeschlagen.\nNeuer Versuch ...");
            break;
        }
    }
    mesh_link_close(link);
    return true;
}

int32_t mesh_worker(void* context) {
    RfSpectrumApp* app = context;
    MeshCtx* c = calloc(1, sizeof(MeshCtx));
    if(!c) {
        decoder_view_set_status(app->decoder_view, "Kein Speicher");
        return 0;
    }
    c->app = app;
    c->meshcore = app->decoder == DecoderMeshcore;

    while(app->dec_run) {
        if(!session(c)) {
            /* wait for Back, or Left/Right for another attempt */
            while(app->dec_run && !app->dec_key) furi_delay_ms(50);
            app->dec_key = 0;
            continue;
        }
        if(c->reconnect_now) {
            c->reconnect_now = false;
            continue;
        }
        for(uint32_t t = 0; t < RETRY_MS && app->dec_run && !app->dec_key; t += 50) {
            furi_delay_ms(50);
        }
        app->dec_key = 0;
    }
    free(c);
    return 0;
}
