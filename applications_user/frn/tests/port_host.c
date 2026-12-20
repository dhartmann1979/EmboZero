/* frn_port.h + frn_net.h on the PC (POSIX), for the host tests. */
#include "../frn_port.h"
#include "../frn_net.h"
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

uint32_t frn_ms(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint32_t)(t.tv_sec * 1000 + t.tv_nsec / 1000000);
}
void frn_sleep(uint32_t ms) { usleep(ms * 1000); }
struct FrnLock { pthread_mutex_t m; };
FrnLock* frn_lock_new(void) {
    FrnLock* l = malloc(sizeof(*l));
    pthread_mutexattr_t a; pthread_mutexattr_init(&a); pthread_mutexattr_settype(&a, PTHREAD_MUTEX_RECURSIVE);
    pthread_mutex_init(&l->m, &a);
    return l;
}
void frn_lock(FrnLock* l) { pthread_mutex_lock(&l->m); }
void frn_unlock(FrnLock* l) { pthread_mutex_unlock(&l->m); }
void frn_lock_free(FrnLock* l) { if(l) { pthread_mutex_destroy(&l->m); free(l); } }
const char* host_root = "/tmp/frn_host";
static void map(const char* p, char* out, size_t n) { snprintf(out, n, "%s%s", host_root, p); }
char* frn_file_read(const char* path, size_t max) {
    char p[256]; map(path, p, sizeof(p));
    FILE* f = fopen(p, "rb"); if(!f) return NULL;
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    if(n < 0 || (size_t)n > max) { fclose(f); return NULL; }
    char* b = malloc(n + 1); size_t g = fread(b, 1, n, f); b[g] = 0; fclose(f); return b;
}
bool frn_file_write(const char* path, const char* d, size_t len) {
    char p[256]; map(path, p, sizeof(p));
    FILE* f = fopen(p, "wb"); if(!f) return false;
    bool ok = fwrite(d, 1, len, f) == len; fclose(f); return ok;
}
void frn_dir_make(const char* path) {
    char p[256]; map(path, p, sizeof(p));
    char tmp[256]; snprintf(tmp, sizeof(tmp), "mkdir -p '%s'", p); if(system(tmp)) {}
}
int frn_log_quiet;
void frn_log(const char* fmt, ...) {
    if(frn_log_quiet) return;
    va_list ap; va_start(ap, fmt); printf("  [frn] "); vprintf(fmt, ap); printf("\n"); va_end(ap);
}
struct FrnThread { pthread_t t; FrnThreadFn fn; void* ctx; };
static void* trampoline(void* a) { struct FrnThread* t = a; t->fn(t->ctx); return NULL; }
FrnThread* frn_thread_start(const char* name, uint32_t stack, FrnThreadFn fn, void* ctx) {
    (void)name; (void)stack;
    struct FrnThread* t = malloc(sizeof(*t)); t->fn = fn; t->ctx = ctx;
    pthread_create(&t->t, NULL, trampoline, t); return t;
}
void frn_thread_join(FrnThread* t) { if(t) { pthread_join(t->t, NULL); free(t); } }

static void nb(int fd) { fcntl(fd, F_SETFL, fcntl(fd, F_GETFL) | O_NONBLOCK); }
int frn_net_connect(const char* host, uint16_t port, uint32_t timeout_ms, volatile bool* run, char* err, size_t len) {
    (void)timeout_ms; (void)run;
    struct hostent* he = gethostbyname(host);
    if(!he) { snprintf(err, len, "unknown host"); return -1; }
    struct sockaddr_in a = {0}; a.sin_family = AF_INET; a.sin_port = htons(port);
    memcpy(&a.sin_addr, he->h_addr_list[0], 4);
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if(connect(fd, (void*)&a, sizeof(a))) { snprintf(err, len, "refused"); close(fd); return -1; }
    int on = 1; setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &on, sizeof(on));
    nb(fd); return fd;
}
int frn_net_recv(int fd, uint8_t* buf, size_t cap) {
    int n = recv(fd, buf, cap, 0);
    if(n > 0) return n; if(n == 0) return -1;
    return (errno == EAGAIN || errno == EWOULDBLOCK) ? 0 : -1;
}
bool frn_net_send(int fd, const void* d, size_t len) {
    const uint8_t* p = d; size_t done = 0;
    while(done < len) { int n = send(fd, p + done, len - done, MSG_NOSIGNAL); if(n > 0) done += n; else if(errno != EAGAIN) return false; else usleep(1000); }
    return true;
}
void frn_net_close(int fd) { if(fd >= 0) { shutdown(fd, SHUT_RDWR); close(fd); } }
int frn_net_listen(uint16_t port, bool any) {
    int fd = socket(AF_INET, SOCK_STREAM, 0); int on = 1; setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &on, sizeof(on));
    struct sockaddr_in a = {0}; a.sin_family = AF_INET; a.sin_port = htons(port); a.sin_addr.s_addr = any ? 0 : htonl(0x7f000001);
    if(bind(fd, (void*)&a, sizeof(a)) || listen(fd, 2)) { close(fd); return -1; }
    nb(fd); return fd;
}
int frn_net_accept(int fd, uint32_t* ip) {
    struct sockaddr_in a; socklen_t l = sizeof(a); int c = accept(fd, (void*)&a, &l);
    if(c < 0) return -1; if(ip) *ip = a.sin_addr.s_addr; nb(c); return c;
}
int frn_net_udp(uint16_t port) {
    int fd = socket(AF_INET, SOCK_DGRAM, 0); int on = 1; setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &on, sizeof(on));
    struct sockaddr_in a = {0}; a.sin_family = AF_INET; a.sin_port = htons(port);
    if(bind(fd, (void*)&a, sizeof(a))) { close(fd); return -1; } nb(fd); return fd;
}
int frn_net_udp_recv(int fd, uint8_t* buf, size_t cap, uint32_t* ip, uint16_t* port) {
    struct sockaddr_in a; socklen_t l = sizeof(a); int n = recvfrom(fd, buf, cap, 0, (void*)&a, &l);
    if(n <= 0) return 0; *ip = a.sin_addr.s_addr; *port = ntohs(a.sin_port); return n;
}
bool frn_net_udp_send(int fd, const void* d, size_t len, uint32_t ip, uint16_t port) {
    struct sockaddr_in a = {0}; a.sin_family = AF_INET; a.sin_port = htons(port); a.sin_addr.s_addr = ip;
    return sendto(fd, d, len, 0, (void*)&a, sizeof(a)) == (ssize_t)len;
}
uint32_t frn_net_own_ip(void) { return htonl(0x7f000001); }
bool frn_net_wifi_up(void) { return true; }
uint32_t frn_random(void) { static int s; if(!s) { srand((unsigned)time(NULL)); s = 1; } return ((uint32_t)rand() << 16) ^ (uint32_t)rand(); }
