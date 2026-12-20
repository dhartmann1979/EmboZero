/* FRN for Embo Zero: sockets (lwip on the device, POSIX in the PC tests). All sockets are non-blocking. */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/** TCP connect with timeout; *run = false aborts. Returns the socket or -1 (err filled). */
int frn_net_connect(const char* host, uint16_t port, uint32_t timeout_ms, volatile bool* run, char* err, size_t len);
/** >0 bytes read, 0 nothing waiting, -1 closed or failed. */
int frn_net_recv(int fd, uint8_t* buf, size_t cap);
/** Send everything (waits up to 3 s for buffer space). */
bool frn_net_send(int fd, const void* data, size_t len);
void frn_net_close(int fd);

/** Listening TCP socket; any = all interfaces, else loopback only. */
int frn_net_listen(uint16_t port, bool any);
/** Accepted socket or -1 when nobody is waiting; peer_ip in network byte order. */
int frn_net_accept(int fd, uint32_t* peer_ip);
int frn_net_udp(uint16_t port);
int frn_net_udp_recv(int fd, uint8_t* buf, size_t cap, uint32_t* ip, uint16_t* port);
bool frn_net_udp_send(int fd, const void* data, size_t len, uint32_t ip, uint16_t port);
/** Own IPv4 (network byte order), 0 when not connected. */
uint32_t frn_net_own_ip(void);
bool frn_net_wifi_up(void);
