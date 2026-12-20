/* Host test: CPS service with stub callbacks; tests/cps_client.py plays the N8-Client. */
#include "../frn_cps.h"
#include "../frn_port.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
static char pin_file[] = "/tmp/frn_cps_pin";
static char stored[4096] = "{\"n8codeplug\":1,\"settings\":{\"account\":{\"callsign\":\"DO1ADN\"}}}";
static bool confirm(void* c, const char* who, bool remote) { (void)c; printf("  confirm '%s' remote=%d -> yes\n", who, remote); return true; }
static void show_pin(void* c, const char* pin) { (void)c; FILE* f = fopen(pin_file, "w"); fputs(pin, f); fclose(f); }
static char* rd(void* c, bool pw) { (void)c; (void)pw; return strdup(stored); }
static bool wr(void* c, const char* j, bool remote, bool* pw, char* e, size_t n) { (void)c; (void)remote; (void)e; (void)n; snprintf(stored, sizeof(stored), "%s", j); *pw = false; return true; }
static bool undo(void* c) { (void)c; return false; }
static char* info(void* c) { (void)c; return strdup("{\"app\":\"Embo Zero FRN\",\"n8cps\":1,\"version\":\"1.0.0\",\"vendor\":\"LilyGo\",\"model\":\"T-Embed CC1101\",\"mini\":true,\"wlan\":true}"); }
static char* wifi(void* c, bool scan) { (void)c; return strdup(scan ? "{\"state\":{\"connected\":true},\"nets\":[]}" : "{\"state\":{\"connected\":true}}"); }
int main(int argc, char** argv) {
    FrnCpsCallbacks cb = {confirm, show_pin, rd, wr, undo, info, wifi, NULL, NULL};
    FrnCps* s = frn_cps_start(&cb);
    if(!s) { puts("cps: port busy"); return 1; }
    char cmd[256]; snprintf(cmd, sizeof(cmd), "python3 %s/cps_client.py %s", argv[1], pin_file);
    int r = system(cmd);
    frn_cps_stop(s);
    int ok = r == 0 && strstr(stored, "DL9NEU") != NULL;
    printf(ok ? "cps: ok\n" : "cps: FAILED\n");
    return !ok;
}
