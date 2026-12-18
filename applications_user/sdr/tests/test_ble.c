/* Host test of the BLE advertising decoder. */
#include "../ble_proto.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static void check(const char* what, const uint8_t* adv, size_t len, const char* kind, const char* detail) {
    BleInfo info;
    ble_describe(adv, len, &info);
    printf("  %-10s %-24s | %-20s | %s\n", what, info.kind, info.name, info.detail);
    assert(strcmp(info.kind, kind) == 0);
    if(detail && !strstr(info.detail, detail)) { printf("want: %s\n", detail); assert(0); }
}

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    /* Govee H5075: 20.3 C, 59.9 %, battery 100 % */
    const uint8_t govee[] = {0x09, 0xFF, 0x88, 0xEC, 0x00, 0x03, 0x1B, 0x4F, 0x64, 0x00};
    check("Govee", govee, sizeof(govee), "Govee-Thermometer", "20.30 C 59.90% Akku 100%");

    /* BTHome v2: temp 25.06 C, humidity 50.55 %, battery 93 % */
    const uint8_t bthome[] = {0x0C, 0x16, 0xD2, 0xFC, 0x40, 0x02, 0xCA, 0x09, 0x03, 0xBF, 0x13, 0x01, 0x5D};
    check("BTHome", bthome, sizeof(bthome), "BTHome-Sensor", "25.06 C 50.55% Akku 93%");

    /* AirTag (offline finding, 25 bytes) */
    uint8_t airtag[31] = {0x1E, 0xFF, 0x4C, 0x00, 0x12, 0x19, 0x10};
    check("AirTag", airtag, sizeof(airtag), "AirTag / Find My", "Akku voll");

    /* iBeacon */
    const uint8_t ibeacon[] = {0x1A, 0xFF, 0x4C, 0x00, 0x02, 0x15, 0xE2, 0xC5, 0x6D, 0xB5, 0xDF, 0xFB, 0x48, 0xD2,
                               0xB0, 0x60, 0xD0, 0xF5, 0xA7, 0x10, 0x96, 0xE0, 0x00, 0x01, 0x00, 0x02, 0xC5};
    check("iBeacon", ibeacon, sizeof(ibeacon), "iBeacon", "Major 1 Minor 2");

    /* Eddystone-URL https://www.example.com */
    const uint8_t url[] = {0x0E, 0x16, 0xAA, 0xFE, 0x10, 0xEB, 0x01, 'e', 'x', 'a', 'm', 'p', 'l', 'e', 0x07};
    check("Eddy-URL", url, sizeof(url), "Eddystone-URL", "https://www.example.com");

    /* ATC1441 thermometer 21.5 C 48 % 87 % 2950 mV with a name */
    const uint8_t atc[] = {0x10, 0x16, 0x1A, 0x18, 0xA4, 0xC1, 0x38, 0x00, 0x00, 0x01, 0x00, 0xD7, 0x30,
                           0x57, 0x0B, 0x86, 0x01, 0x0B, 0x09, 'A', 'T', 'C', '_', '0', '0', '0', '0', '0', '1'};
    check("ATC", atc, sizeof(atc), "Thermometer (ATC/pvvx)", "21.50 C 48.00% 2.95 V Akku 87%");

    /* unknown manufacturer, truncated record must not crash */
    const uint8_t junk[] = {0x05, 0xFF, 0x34, 0x12, 0x01, 0x02, 0x09, 0x09, 'x'};
    check("junk", junk, sizeof(junk), "Hersteller 0x1234", NULL);
    printf("ble: ok\n");
    return 0;
}
