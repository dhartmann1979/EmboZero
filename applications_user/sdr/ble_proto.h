/* BLE advertising decoder: names the device type behind an advertisement and reads sensor values.
 *
 * Trackers (Apple Find My / AirTag, Samsung SmartTag, Tile, Google Find My Device), Apple devices (AirPods
 * proximity pairing, Nearby, Handoff), beacons (iBeacon, Eddystone UID/URL/TLM), Google Fast Pair, Microsoft Swift
 * Pair / Windows, and sensors: BTHome v2, pvvx/ATC thermometers (0x181A), Govee H5075/H5074 style, Ruuvi RAWv2,
 * Xiaomi MiBeacon (type only).
 *
 * Pure C, no Furi dependencies: also built by the host tests. */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define BLE_KIND_LEN   28
#define BLE_NAME_LEN   24
#define BLE_DETAIL_LEN 96

typedef enum {
    BleClassOther,
    BleClassTracker,
    BleClassBeacon,
    BleClassSensor,
    BleClassAudio,
    BleClassPhone,
} BleClass;

typedef struct {
    BleClass cls;
    char kind[BLE_KIND_LEN]; /* "AirTag / Find My", "BTHome-Sensor" ... */
    char name[BLE_NAME_LEN]; /* local name, if advertised */
    char detail[BLE_DETAIL_LEN]; /* values: "21.4 C 45% 3.01 V", beacon IDs, URL ... */
    uint16_t company; /* manufacturer ID, 0xFFFF = none */
    int8_t tx_power; /* -128 = not sent */
} BleInfo;

/* adv: advertising data (and scan response appended, if any). Always fills info (kind "BLE-Geraet" at least). */
void ble_describe(const uint8_t* adv, size_t len, BleInfo* info);
/* Short company name for common manufacturer IDs, NULL if unknown. */
const char* ble_company_name(uint16_t id);
