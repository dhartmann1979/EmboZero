/* FRN for Embo Zero: frn_net.h on the device (lwip, exported to apps as lwip_*). */
#include "frn_net.h"

#include <furi.h>
#include <wifi/wlan_hal.h>
#include <lwip/sockets.h>
#include <lwip/netdb.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>

static uint16_t sw16(uint16_t v) {
    return (uint16_t)((v >> 8) | (v << 8));
}

static void nonblock(int fd) {
    int on = 1;
    lwip_ioctl(fd, FIONBIO, &on);
}

int frn_net_connect(const char* host, uint16_t port, uint32_t timeout_ms, volatile bool* run, char* err, size_t len) {
    struct hostent* he = lwip_gethostbyname(host);
    if(!he || !he->h_addr_list || !he->h_addr_list[0]) {
        snprintf(err, len, "Adresse unbekannt: %s", host);
        return -1;
    }
    struct sockaddr_in a;
    memset(&a, 0, sizeof(a));
    a.sin_family = AF_INET;
    a.sin_port = sw16(port);
    memcpy(&a.sin_addr, he->h_addr_list[0], sizeof(a.sin_addr));
    const int fd = lwip_socket(AF_INET, SOCK_STREAM, 0);
    if(fd < 0) {
        snprintf(err, len, "Kein Socket frei");
        return -1;
    }
    nonblock(fd);
    int on = 1;
    lwip_setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &on, sizeof(on));
    lwip_setsockopt(fd, SOL_SOCKET, SO_KEEPALIVE, &on, sizeof(on));
    int r = lwip_connect(fd, (struct sockaddr*)&a, sizeof(a));
    const uint32_t t0 = furi_get_tick();
    while(r != 0) {
        const int e = errno;
        if(e == EISCONN) break;
        if(e != EINPROGRESS && e != EALREADY) {
            snprintf(err, len, "Verbindung abgelehnt (%d)", e);
            lwip_close(fd);
            return -1;
        }
        if(run && !*run) {
            lwip_close(fd);
            snprintf(err, len, "abgebrochen");
            return -1;
        }
        if(furi_get_tick() - t0 > timeout_ms) {
            snprintf(err, len, "keine Antwort");
            lwip_close(fd);
            return -1;
        }
        furi_delay_ms(50);
        r = lwip_connect(fd, (struct sockaddr*)&a, sizeof(a));
    }
    return fd;
}

int frn_net_recv(int fd, uint8_t* buf, size_t cap) {
    const int n = lwip_recv(fd, buf, cap, 0);
    if(n > 0) return n;
    if(n == 0) return -1;
    return (errno == EAGAIN || errno == EWOULDBLOCK) ? 0 : -1;
}

bool frn_net_send(int fd, const void* data, size_t len) {
    const uint8_t* p = data;
    size_t done = 0;
    const uint32_t t0 = furi_get_tick();
    while(done < len) {
        const int n = lwip_send(fd, p + done, len - done, 0);
        if(n > 0) {
            done += (size_t)n;
            continue;
        }
        if(n < 0 && errno != EAGAIN && errno != EWOULDBLOCK) return false;
        if(furi_get_tick() - t0 > 3000) return false;
        furi_delay_ms(5);
    }
    return true;
}

void frn_net_close(int fd) {
    if(fd < 0) return;
    lwip_shutdown(fd, SHUT_RDWR);
    lwip_close(fd);
}

int frn_net_listen(uint16_t port, bool any) {
    const int fd = lwip_socket(AF_INET, SOCK_STREAM, 0);
    if(fd < 0) return -1;
    int on = 1;
    lwip_setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &on, sizeof(on));
    struct sockaddr_in a;
    memset(&a, 0, sizeof(a));
    a.sin_family = AF_INET;
    a.sin_port = sw16(port);
    a.sin_addr.s_addr = any ? 0 : 0x0100007F;
    if(lwip_bind(fd, (struct sockaddr*)&a, sizeof(a)) != 0 || lwip_listen(fd, 2) != 0) {
        lwip_close(fd);
        return -1;
    }
    nonblock(fd);
    return fd;
}

int frn_net_accept(int fd, uint32_t* peer_ip) {
    struct sockaddr_in a;
    socklen_t l = sizeof(a);
    const int c = lwip_accept(fd, (struct sockaddr*)&a, &l);
    if(c < 0) return -1;
    if(peer_ip) *peer_ip = a.sin_addr.s_addr;
    nonblock(c);
    return c;
}

int frn_net_udp(uint16_t port) {
    const int fd = lwip_socket(AF_INET, SOCK_DGRAM, 0);
    if(fd < 0) return -1;
    int on = 1;
    lwip_setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &on, sizeof(on));
    lwip_setsockopt(fd, SOL_SOCKET, SO_BROADCAST, &on, sizeof(on));
    struct sockaddr_in a;
    memset(&a, 0, sizeof(a));
    a.sin_family = AF_INET;
    a.sin_port = sw16(port);
    if(lwip_bind(fd, (struct sockaddr*)&a, sizeof(a)) != 0) {
        lwip_close(fd);
        return -1;
    }
    nonblock(fd);
    return fd;
}

int frn_net_udp_recv(int fd, uint8_t* buf, size_t cap, uint32_t* ip, uint16_t* port) {
    struct sockaddr_in a;
    socklen_t l = sizeof(a);
    const int n = lwip_recvfrom(fd, buf, cap, 0, (struct sockaddr*)&a, &l);
    if(n <= 0) return 0;
    *ip = a.sin_addr.s_addr;
    *port = sw16(a.sin_port);
    return n;
}

bool frn_net_udp_send(int fd, const void* data, size_t len, uint32_t ip, uint16_t port) {
    struct sockaddr_in a;
    memset(&a, 0, sizeof(a));
    a.sin_family = AF_INET;
    a.sin_port = sw16(port);
    a.sin_addr.s_addr = ip;
    return lwip_sendto(fd, data, len, 0, (struct sockaddr*)&a, sizeof(a)) == (int)len;
}

uint32_t frn_net_own_ip(void) {
    return wlan_hal_is_connected() ? wlan_hal_get_own_ip() : 0;
}

bool frn_net_wifi_up(void) {
    return wlan_hal_is_connected();
}
