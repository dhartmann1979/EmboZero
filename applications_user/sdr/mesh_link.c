/* Byte link to an external LoRa node (Meshtastic / MeshCore).
 *
 * The T-Embed CC1101 has no LoRa radio: LoRa (chirp spread spectrum) cannot
 * be demodulated by the CC1101 or nRF24. Packets are therefore received by a
 * Meshtastic or MeshCore node and handed over by its client API:
 *
 *   Wi-Fi: TCP to the node (Meshtastic port 4403, MeshCore Wi-Fi companion
 *          port 5000). The T-Embed must already be connected to Wi-Fi.
 *   UART:  GPIO43 (TX) / GPIO44 (RX) header. Only in the external-UART
 *          firmware profile, the pads are the nRF24's CE/CSN otherwise.
 *          The lease chain is the one of the WiFi Marauder companion
 *          (wifi_marauder_uart.c): UART lease, pin lease, driver check,
 *          pad snapshot, light-sleep veto, driver; released in reverse. */
#include "mesh_link.h"

#include <furi.h>
#include <furi_hal_power.h>
#include <driver/gpio.h>
#include <driver/uart.h>
#include <furi_hal_external_uart.h>
#include <furi_hal_shared_pins.h>
#include <furi_hal_uart_shared.h>
#include <wifi/wlan_hal.h>
#include <lwip/sockets.h>
#include <lwip/netdb.h>
#include <errno.h>
#include <string.h>
#include <stdlib.h>

#define UART_RX_BUFFER   4096
#define UART_LEASE_MS    1000
#define UART_PINS_TRIES  40
#define UART_PINS_TRY_MS 5
#define CONNECT_TIMEOUT_MS 8000

static const char pins_owner[] = "SDR Mesh";

struct MeshLinkConn {
    MeshLink type;
    int sock;
    /* UART ownership, see the lease chain above */
    bool uart_leased, pins_leased, pins_saved, sleep_inhibited, driver;
    int uart_num, tx_pin, rx_pin;
};

/* ------------------------------------------------------------------ UART */

static void uart_park(MeshLinkConn* c) {
    const gpio_config_t cfg = {
        .pin_bit_mask = (1ULL << c->tx_pin) | (1ULL << c->rx_pin),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config(&cfg);
}

static bool uart_release(MeshLinkConn* c) {
    if(c->driver) {
        uart_wait_tx_done((uart_port_t)c->uart_num, pdMS_TO_TICKS(250));
        const esp_err_t err = uart_driver_delete((uart_port_t)c->uart_num);
        if(err != ESP_OK && uart_is_driver_installed((uart_port_t)c->uart_num)) return false;
        c->driver = false;
        uart_park(c);
    }
    if(c->pins_saved) {
        furi_hal_shared_pins_restore(pins_owner);
        if(furi_hal_shared_pins_is_saved(pins_owner)) return false;
        c->pins_saved = false;
    }
    if(c->uart_leased) {
        if(!furi_hal_uart_shared_release()) return false;
        c->uart_leased = false;
    }
    if(c->pins_leased) {
        furi_hal_shared_pins_release(pins_owner);
        c->pins_leased = false;
    }
    if(c->sleep_inhibited) {
        furi_hal_power_light_sleep_inhibit_exit();
        c->sleep_inhibited = false;
    }
    return true;
}

static bool uart_open(MeshLinkConn* c, uint32_t baud, char* err, size_t err_len) {
    if(!furi_hal_usb_uart_bridge_get_pins(&c->uart_num, &c->tx_pin, &c->rx_pin)) {
        snprintf(err, err_len, "Kein UART-Anschluss\nin dieser Firmware.\nWLAN-Verbindung nutzen");
        return false;
    }
    const FuriHalUartSharedAcquireResult lease = furi_hal_uart_shared_acquire(UART_LEASE_MS);
    if(lease != FuriHalUartSharedAcquireAcquired) {
        snprintf(err, err_len, "UART belegt");
        return false;
    }
    c->uart_leased = true;
    for(unsigned i = 0; i < UART_PINS_TRIES && !c->pins_leased; i++) {
        c->pins_leased = furi_hal_shared_pins_acquire(pins_owner);
        if(!c->pins_leased) furi_delay_ms(UART_PINS_TRY_MS);
    }
    if(!c->pins_leased) {
        snprintf(err, err_len, "Pins belegt (nRF24/IR)");
        return false;
    }
    if(uart_is_driver_installed((uart_port_t)c->uart_num) ||
       uart_is_driver_installed(UART_NUM_1) || uart_is_driver_installed(UART_NUM_2)) {
        snprintf(err, err_len, "UART von anderer\nApp belegt");
        return false;
    }
    if(furi_hal_shared_pins_save(pins_owner)) c->pins_saved = true;
    furi_hal_power_light_sleep_inhibit_enter();
    c->sleep_inhibited = true;
    if(uart_driver_install((uart_port_t)c->uart_num, UART_RX_BUFFER, 0, 0, NULL, 0) != ESP_OK) {
        snprintf(err, err_len, "UART-Treiber Fehler");
        return false;
    }
    c->driver = true;
    const uart_config_t config = {
        .baud_rate = (int)baud,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };
    esp_err_t e = uart_param_config((uart_port_t)c->uart_num, &config);
    if(e == ESP_OK) {
        uart_park(c);
        e = uart_set_pin(
            (uart_port_t)c->uart_num, c->tx_pin, c->rx_pin, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE);
    }
    if(e == ESP_OK) e = gpio_set_pull_mode((gpio_num_t)c->rx_pin, GPIO_PULLUP_ONLY);
    if(e == ESP_OK) e = uart_flush_input((uart_port_t)c->uart_num);
    if(e != ESP_OK) {
        snprintf(err, err_len, "UART-Pins Fehler");
        return false;
    }
    return true;
}

/* ------------------------------------------------------------------- TCP */

static bool tcp_open(
    MeshLinkConn* c,
    const char* host_port,
    uint16_t default_port,
    volatile bool* run,
    char* err,
    size_t err_len) {
    if(!wlan_hal_is_connected()) {
        snprintf(err, err_len, "WLAN nicht verbunden.\nErst ueber das WLAN-\nMenue verbinden");
        return false;
    }
    char host[48];
    snprintf(host, sizeof(host), "%s", host_port);
    uint16_t port = default_port;
    char* colon = strchr(host, ':');
    if(colon) {
        *colon = '\0';
        port = (uint16_t)atoi(colon + 1);
    }
    if(!host[0]) {
        snprintf(err, err_len, "Keine Adresse.\nIn Einstellungen\neintragen");
        return false;
    }
    struct hostent* he = lwip_gethostbyname(host);
    if(!he || !he->h_addr_list || !he->h_addr_list[0]) {
        snprintf(err, err_len, "Adresse unbekannt:\n%s", host);
        return false;
    }
    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = (uint16_t)((port >> 8) | (port << 8)); /* htons */
    memcpy(&addr.sin_addr, he->h_addr_list[0], sizeof(addr.sin_addr));

    c->sock = lwip_socket(AF_INET, SOCK_STREAM, 0);
    if(c->sock < 0) {
        snprintf(err, err_len, "Kein Socket frei");
        return false;
    }
    int on = 1;
    lwip_ioctl(c->sock, FIONBIO, &on);
    lwip_setsockopt(c->sock, IPPROTO_TCP, TCP_NODELAY, &on, sizeof(on));

    /* non-blocking connect, so Back stays responsive */
    int r = lwip_connect(c->sock, (struct sockaddr*)&addr, sizeof(addr));
    const uint32_t start = furi_get_tick();
    while(r != 0) {
        const int e = errno;
        if(e == EISCONN) break;
        if(e != EINPROGRESS && e != EALREADY) {
            snprintf(err, err_len, "Verbindung abgelehnt\n%s:%u", host, port);
            return false;
        }
        if(!*run) {
            snprintf(err, err_len, "Abgebrochen");
            return false;
        }
        if(furi_get_tick() - start > CONNECT_TIMEOUT_MS) {
            snprintf(err, err_len, "Keine Antwort von\n%s:%u", host, port);
            return false;
        }
        furi_delay_ms(100);
        r = lwip_connect(c->sock, (struct sockaddr*)&addr, sizeof(addr));
    }
    return true;
}

/* ---------------------------------------------------------------- public */

MeshLinkConn* mesh_link_open(
    MeshLink type,
    const char* host,
    uint16_t default_port,
    uint32_t baud,
    volatile bool* run,
    char* err,
    size_t err_len) {
    MeshLinkConn* c = calloc(1, sizeof(MeshLinkConn));
    if(!c) {
        snprintf(err, err_len, "Kein Speicher");
        return NULL;
    }
    c->type = type;
    c->sock = -1;
    bool ok = type == MeshLinkUart ? uart_open(c, baud, err, err_len) :
                                     tcp_open(c, host, default_port, run, err, err_len);
    if(!ok) {
        mesh_link_close(c);
        return NULL;
    }
    return c;
}

int mesh_link_read(MeshLinkConn* c, uint8_t* buf, size_t cap, uint32_t timeout_ms) {
    if(c->type == MeshLinkUart) {
        const int n =
            uart_read_bytes((uart_port_t)c->uart_num, buf, cap, pdMS_TO_TICKS(timeout_ms));
        return n < 0 ? -1 : n;
    }
    const uint32_t start = furi_get_tick();
    while(true) {
        const int n = lwip_recv(c->sock, buf, cap, 0);
        if(n > 0) return n;
        if(n == 0) return -1; /* closed by the node */
        if(errno != EAGAIN && errno != EWOULDBLOCK) return -1;
        if(furi_get_tick() - start >= timeout_ms) return 0;
        furi_delay_ms(10);
    }
}

bool mesh_link_write(MeshLinkConn* c, const uint8_t* data, size_t len) {
    if(c->type == MeshLinkUart) {
        return uart_write_bytes((uart_port_t)c->uart_num, (const char*)data, len) == (int)len;
    }
    size_t done = 0;
    const uint32_t start = furi_get_tick();
    while(done < len) {
        const int n = lwip_send(c->sock, data + done, len - done, 0);
        if(n > 0) {
            done += (size_t)n;
            continue;
        }
        if(n < 0 && errno != EAGAIN && errno != EWOULDBLOCK) return false;
        if(furi_get_tick() - start > 2000) return false;
        furi_delay_ms(10);
    }
    return true;
}

void mesh_link_close(MeshLinkConn* c) {
    if(!c) return;
    if(c->sock >= 0) {
        lwip_shutdown(c->sock, SHUT_RDWR);
        lwip_close(c->sock);
        c->sock = -1;
    }
    bool released = c->type != MeshLinkUart;
    for(int i = 0; i < 5 && !released; i++) {
        released = uart_release(c);
        if(!released) furi_delay_ms(100);
    }
    if(!released) FURI_LOG_E("SdrMesh", "UART header stays reserved until reboot");
    free(c);
}
