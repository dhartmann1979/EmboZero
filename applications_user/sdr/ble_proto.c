/* BLE advertising decoder, see ble_proto.h. Values are formatted with integer arithmetic only (no %f in apps). */
#include "ble_proto.h"

#include <stdio.h>
#include <string.h>

static uint16_t le16(const uint8_t* p) {
    return (uint16_t)(p[0] | (p[1] << 8));
}

static uint16_t be16(const uint8_t* p) {
    return (uint16_t)((p[0] << 8) | p[1]);
}

const char* ble_company_name(uint16_t id) {
    switch(id) {
    case 0x004C:
        return "Apple";
    case 0x0006:
        return "Microsoft";
    case 0x0075:
        return "Samsung";
    case 0x00E0:
        return "Google";
    case 0x0059:
        return "Nordic";
    case 0x0157:
        return "Huami";
    case 0x038F:
        return "Xiaomi";
    case 0x0499:
        return "Ruuvi";
    case 0xEC88:
        return "Govee";
    case 0x0087:
        return "Garmin";
    case 0x0171:
        return "Amazon";
    case 0x02E5:
        return "Espressif";
    case 0x000F:
        return "Broadcom";
    case 0x0131:
        return "Cypress";
    case 0x01DA:
        return "Logitech";
    case 0x0310:
        return "SGL Italia";
    case 0x00D2:
        return "Bose";
    case 0x009E:
        return "Bose";
    case 0x012D:
        return "Sony";
    case 0x0002:
        return "Intel";
    case 0x01AB:
        return "Meta";
    case 0x0822:
        return "adidas";
    case 0x058E:
        return "Meta";
    case 0x0D90:
        return "Nothing";
    default:
        return NULL;
    }
}

/* "-12.34" from a value in hundredths */
static void fmt_centi(char* out, size_t len, int32_t v) {
    const char* sign = v < 0 ? "-" : "";
    if(v < 0) v = -v;
    snprintf(out, len, "%s%ld.%02ld", sign, (long)(v / 100), (long)(v % 100));
}


static void append(BleInfo* info, const char* text) {
    const size_t n = strlen(info->detail);
    if(n && n + 1 < sizeof(info->detail)) {
        info->detail[n] = ' ';
        info->detail[n + 1] = '\0';
    }
    const size_t m = strlen(info->detail);
    snprintf(info->detail + m, sizeof(info->detail) - m, "%s", text);
}

static void set_kind(BleInfo* info, BleClass cls, const char* kind) {
    info->cls = cls;
    snprintf(info->kind, sizeof(info->kind), "%s", kind);
}

static void temp_hum(BleInfo* info, int32_t centi_c, int32_t centi_rh, int32_t mv, int32_t batt) {
    char t[16], part[40];
    if(centi_c != INT32_MIN) {
        fmt_centi(t, sizeof(t), centi_c);
        snprintf(part, sizeof(part), "%s C", t);
        append(info, part);
    }
    if(centi_rh >= 0) {
        fmt_centi(t, sizeof(t), centi_rh);
        snprintf(part, sizeof(part), "%s%%", t);
        append(info, part);
    }
    if(mv >= 0) {
        snprintf(part, sizeof(part), "%ld.%02ld V", (long)(mv / 1000), (long)((mv % 1000) / 10));
        append(info, part);
    }
    if(batt >= 0) {
        snprintf(part, sizeof(part), "Akku %ld%%", (long)batt);
        append(info, part);
    }
}

/* ------------------------------------------------------------- manufacturer */

static void apple(const uint8_t* d, size_t n, BleInfo* info) {
    if(n < 2) {
        set_kind(info, BleClassPhone, "Apple-Geraet");
        return;
    }
    const uint8_t type = d[0];
    switch(type) {
    case 0x02:
        if(n >= 23 && d[1] == 0x15) {
            set_kind(info, BleClassBeacon, "iBeacon");
            char part[64];
            snprintf(
                part,
                sizeof(part),
                "%02X%02X%02X%02X-..-%02X%02X Major %u Minor %u",
                d[2],
                d[3],
                d[4],
                d[5],
                d[16],
                d[17],
                be16(&d[18]),
                be16(&d[20]));
            append(info, part);
            info->tx_power = (int8_t)d[22];
        }
        break;
    case 0x12: {
        /* offline finding: AirTag, AirPods, iPhone in "lost" mode ... */
        set_kind(info, BleClassTracker, n >= 25 ? "AirTag / Find My" : "Find My (nah)");
        if(n >= 3) {
            static const char* const batt[4] = {"voll", "mittel", "niedrig", "kritisch"};
            char part[32];
            snprintf(part, sizeof(part), "Akku %s", batt[(d[2] >> 6) & 3]);
            append(info, part);
            if(d[2] & 0x04) append(info, "(getrennt vom Besitzer)");
        }
        break;
    }
    case 0x07: {
        set_kind(info, BleClassAudio, "AirPods / Beats");
        if(n >= 5) {
            const uint16_t model = be16(&d[3]);
            const char* name = NULL;
            switch(model) {
            case 0x0220:
                name = "AirPods";
                break;
            case 0x0F20:
                name = "AirPods 2";
                break;
            case 0x1320:
                name = "AirPods 3";
                break;
            case 0x0E20:
                name = "AirPods Pro";
                break;
            case 0x1420:
            case 0x2420:
                name = "AirPods Pro 2";
                break;
            case 0x0A20:
                name = "AirPods Max";
                break;
            case 0x0620:
                name = "Beats Solo 3";
                break;
            case 0x0B20:
                name = "Powerbeats Pro";
                break;
            case 0x1120:
                name = "Beats Studio Buds";
                break;
            default:
                break;
            }
            if(name) append(info, name);
        }
        if(n >= 7) {
            char part[40];
            const uint8_t l = d[6] & 0x0F, r = (d[6] >> 4) & 0x0F;
            if(l <= 10 && r <= 10) {
                snprintf(part, sizeof(part), "L %u%% R %u%%", l * 10, r * 10);
                append(info, part);
            }
        }
        break;
    }
    case 0x10:
        set_kind(info, BleClassPhone, "Apple Nearby");
        break;
    case 0x0F:
        set_kind(info, BleClassPhone, "Apple Nearby Action");
        break;
    case 0x0C:
        set_kind(info, BleClassPhone, "Apple Handoff");
        break;
    case 0x09:
        set_kind(info, BleClassPhone, "Apple AirPlay");
        break;
    case 0x05:
        set_kind(info, BleClassPhone, "Apple AirDrop");
        break;
    default:
        set_kind(info, BleClassPhone, "Apple-Geraet");
        break;
    }
}

static void govee(const uint8_t* d, size_t n, BleInfo* info) {
    /* H5075 / H5072 / H5101 ...: 00 TT TT TT BB (24-bit packed temperature and humidity) */
    set_kind(info, BleClassSensor, "Govee-Thermometer");
    if(n >= 5) {
        uint32_t v = ((uint32_t)d[1] << 16) | ((uint32_t)d[2] << 8) | d[3];
        const bool neg = (v & 0x800000u) != 0;
        v &= 0x7FFFFFu;
        int32_t t = (int32_t)(v / 1000); /* tenths of a degree */
        if(neg) t = -t;
        const int32_t h = (int32_t)(v % 1000); /* tenths of a percent */
        temp_hum(info, t * 10, h * 10, -1, d[4] <= 100 ? d[4] : -1);
    }
}

static void ruuvi(const uint8_t* d, size_t n, BleInfo* info) {
    set_kind(info, BleClassSensor, "RuuviTag");
    if(n >= 15 && d[0] == 5) {
        const int16_t t = (int16_t)be16(&d[1]); /* 0.005 C */
        const uint16_t h = be16(&d[3]); /* 0.0025 % */
        const uint32_t p = (uint32_t)be16(&d[5]) + 50000u; /* Pa */
        const uint16_t pw = be16(&d[13]);
        const int32_t mv = (int32_t)(pw >> 5) + 1600;
        temp_hum(info, (int32_t)t / 2, (int32_t)h / 4, mv, -1);
        char part[24];
        snprintf(part, sizeof(part), "%lu hPa", (unsigned long)(p / 100u));
        append(info, part);
    }
}

static void manufacturer(const uint8_t* d, size_t n, BleInfo* info) {
    if(n < 2) return;
    const uint16_t id = le16(d);
    info->company = id;
    const uint8_t* p = d + 2;
    const size_t m = n - 2;
    switch(id) {
    case 0x004C:
        apple(p, m, info);
        break;
    case 0x0006:
        if(m >= 1 && p[0] == 0x03) {
            set_kind(info, BleClassAudio, "MS Swift Pair");
        } else {
            set_kind(info, BleClassPhone, "Windows-Geraet");
        }
        break;
    case 0x0075:
        if(info->cls == BleClassOther) set_kind(info, BleClassPhone, "Samsung-Geraet");
        break;
    case 0xEC88:
        govee(p, m, info);
        break;
    case 0x0499:
        ruuvi(p, m, info);
        break;
    default:
        break;
    }
}

/* ------------------------------------------------------------- service data */

static void eddystone(const uint8_t* d, size_t n, BleInfo* info) {
    if(n < 1) return;
    char part[64];
    switch(d[0]) {
    case 0x00:
        set_kind(info, BleClassBeacon, "Eddystone-UID");
        if(n >= 18) {
            snprintf(part, sizeof(part), "NS %02X%02X..%02X ID %02X%02X%02X%02X%02X%02X", d[2], d[3], d[11], d[12], d[13],
                     d[14], d[15], d[16], d[17]);
            append(info, part);
        }
        break;
    case 0x10: {
        set_kind(info, BleClassBeacon, "Eddystone-URL");
        static const char* const schemes[4] = {"http://www.", "https://www.", "http://", "https://"};
        static const char* const ends[14] = {".com/", ".org/", ".edu/", ".net/", ".info/", ".biz/", ".gov/",
                                             ".com", ".org", ".edu", ".net", ".info", ".biz", ".gov"};
        if(n >= 3) {
            char url[64];
            snprintf(url, sizeof(url), "%s", d[2] < 4 ? schemes[d[2]] : "");
            for(size_t i = 3; i < n; i++) {
                const size_t l = strlen(url);
                if(l + 8 >= sizeof(url)) break;
                if(d[i] < 14) {
                    snprintf(url + l, sizeof(url) - l, "%s", ends[d[i]]);
                } else if(d[i] > 0x20 && d[i] < 0x7F) {
                    url[l] = (char)d[i];
                    url[l + 1] = '\0';
                }
            }
            append(info, url);
        }
        break;
    }
    case 0x20:
        set_kind(info, BleClassBeacon, "Eddystone-TLM");
        if(n >= 6 && d[1] == 0) {
            const int16_t t = (int16_t)be16(&d[4]); /* 8.8 fixed point */
            temp_hum(info, t == (int16_t)0x8000 ? INT32_MIN : ((int32_t)t * 100) / 256, -1, be16(&d[2]), -1);
        }
        break;
    case 0x40:
    case 0x41:
        set_kind(info, BleClassTracker, "Google Find My");
        break;
    default:
        set_kind(info, BleClassBeacon, "Eddystone");
        break;
    }
}

/* BTHome v2 (0xFCD2): object id -> payload length. Only unencrypted data. */
static int bthome_len(uint8_t id) {
    switch(id) {
    case 0x00: /* packet id */
    case 0x01: /* battery % */
    case 0x09: /* count u8 */
    case 0x0F: /* generic boolean */
    case 0x10: /* power on */
    case 0x11: /* opening */
    case 0x15: /* battery low */
    case 0x1A: /* door */
    case 0x20: /* moisture */
    case 0x21: /* motion */
    case 0x2D: /* window */
    case 0x2E: /* humidity u8 */
    case 0x2F: /* moisture u8 */
    case 0x3A: /* button */
        return 1;
    case 0x02: /* temperature s16 0.01 */
    case 0x03: /* humidity u16 0.01 */
    case 0x08: /* dewpoint */
    case 0x0C: /* voltage mV */
    case 0x12: /* CO2 */
    case 0x13: /* TVOC */
    case 0x14: /* moisture */
    case 0x3D: /* count u16 */
    case 0x3F: /* rotation */
    case 0x40: /* distance mm */
    case 0x43: /* current */
    case 0x45: /* temperature s16 0.1 */
    case 0x46: /* UV */
        return 2;
    case 0x04: /* pressure u24 0.01 hPa */
    case 0x05: /* illuminance u24 0.01 lx */
    case 0x0A: /* energy */
    case 0x0B: /* power */
        return 3;
    case 0x3E: /* count u32 */
        return 4;
    default:
        return -1;
    }
}

static void bthome(const uint8_t* d, size_t n, BleInfo* info) {
    set_kind(info, BleClassSensor, "BTHome-Sensor");
    if(n < 1) return;
    if(d[0] & 0x01) {
        append(info, "(verschluesselt)");
        return;
    }
    int32_t temp = INT32_MIN, hum = -1, mv = -1, batt = -1;
    char part[32];
    size_t i = 1;
    while(i < n) {
        const uint8_t id = d[i++];
        const int l = bthome_len(id);
        if(l < 0 || i + (size_t)l > n) break;
        const uint8_t* v = &d[i];
        switch(id) {
        case 0x01:
            batt = v[0];
            break;
        case 0x02:
            temp = (int16_t)le16(v);
            break;
        case 0x45:
            temp = (int32_t)(int16_t)le16(v) * 10;
            break;
        case 0x03:
            hum = le16(v);
            break;
        case 0x2E:
            hum = (int32_t)v[0] * 100;
            break;
        case 0x0C:
            mv = le16(v);
            break;
        case 0x04: {
            const uint32_t pa = (uint32_t)v[0] | ((uint32_t)v[1] << 8) | ((uint32_t)v[2] << 16);
            snprintf(part, sizeof(part), "%lu hPa", (unsigned long)(pa / 100u));
            append(info, part);
            break;
        }
        case 0x05: {
            const uint32_t lx = (uint32_t)v[0] | ((uint32_t)v[1] << 8) | ((uint32_t)v[2] << 16);
            snprintf(part, sizeof(part), "%lu lx", (unsigned long)(lx / 100u));
            append(info, part);
            break;
        }
        case 0x12:
            snprintf(part, sizeof(part), "CO2 %u ppm", le16(v));
            append(info, part);
            break;
        case 0x21:
            append(info, v[0] ? "Bewegung" : "keine Bewegung");
            break;
        case 0x1A:
        case 0x2D:
        case 0x11:
            append(info, v[0] ? "offen" : "zu");
            break;
        case 0x3A:
            if(v[0]) append(info, "Taste");
            break;
        default:
            break;
        }
        i += (size_t)l;
    }
    temp_hum(info, temp, hum, mv, batt);
}

static void env_181a(const uint8_t* d, size_t n, BleInfo* info) {
    set_kind(info, BleClassSensor, "Thermometer (ATC/pvvx)");
    if(n == 13) {
        /* ATC1441: MAC(6) temp s16 BE 0.1, hum %, batt %, mV BE, counter */
        const int16_t t = (int16_t)be16(&d[6]);
        temp_hum(info, (int32_t)t * 10, (int32_t)d[8] * 100, be16(&d[10]), d[9]);
    } else if(n >= 15) {
        /* pvvx: MAC(6 LE) temp s16 LE 0.01, hum u16 LE 0.01, mV LE, batt %, counter, flags */
        const int16_t t = (int16_t)le16(&d[6]);
        temp_hum(info, t, le16(&d[8]), le16(&d[10]), d[12]);
    }
}

static void service_data(const uint8_t* d, size_t n, BleInfo* info) {
    if(n < 2) return;
    const uint16_t uuid = le16(d);
    const uint8_t* p = d + 2;
    const size_t m = n - 2;
    switch(uuid) {
    case 0xFEAA:
        eddystone(p, m, info);
        break;
    case 0xFCD2:
        bthome(p, m, info);
        break;
    case 0x181A:
        env_181a(p, m, info);
        break;
    case 0xFE95:
        set_kind(info, BleClassSensor, "Xiaomi MiBeacon");
        break;
    case 0xFD5A:
        set_kind(info, BleClassTracker, "Samsung SmartTag");
        break;
    case 0xFEED:
    case 0xFEEC:
        set_kind(info, BleClassTracker, "Tile-Tracker");
        break;
    case 0xFE2C:
        if(info->cls != BleClassTracker) {
            set_kind(info, BleClassAudio, "Google Fast Pair");
            if(m >= 3) {
                char part[24];
                snprintf(part, sizeof(part), "Modell %02X%02X%02X", p[0], p[1], p[2]);
                append(info, part);
            }
        }
        break;
    case 0xFD6F:
        set_kind(info, BleClassPhone, "Corona-Warn (ENS)");
        break;
    case 0xFCB2:
        set_kind(info, BleClassTracker, "Tracker (DULT)");
        break;
    default:
        break;
    }
}

static void uuid16_list(const uint8_t* d, size_t n, BleInfo* info) {
    for(size_t i = 0; i + 1 < n; i += 2) {
        const uint16_t uuid = le16(&d[i]);
        if(uuid == 0xFEED || uuid == 0xFEEC) set_kind(info, BleClassTracker, "Tile-Tracker");
        if(uuid == 0xFD5A) set_kind(info, BleClassTracker, "Samsung SmartTag");
        if(uuid == 0x180D && info->cls == BleClassOther) set_kind(info, BleClassSensor, "Herzfrequenz-Sensor");
        if(uuid == 0x1812 && info->cls == BleClassOther) set_kind(info, BleClassOther, "Tastatur/Maus (HID)");
        if(uuid == 0x181A && info->cls == BleClassOther) set_kind(info, BleClassSensor, "Umweltsensor");
    }
}

void ble_describe(const uint8_t* adv, size_t len, BleInfo* info) {
    memset(info, 0, sizeof(*info));
    info->company = 0xFFFF;
    info->tx_power = -128;
    snprintf(info->kind, sizeof(info->kind), "BLE-Geraet");
    bool named_kind = false;

    size_t i = 0;
    while(i < len) {
        const uint8_t l = adv[i];
        if(l == 0 || i + 1 + l > len) break;
        const uint8_t type = adv[i + 1];
        const uint8_t* d = &adv[i + 2];
        const size_t n = (size_t)l - 1;
        switch(type) {
        case 0x08:
        case 0x09: {
            size_t k = n < sizeof(info->name) - 1 ? n : sizeof(info->name) - 1;
            memcpy(info->name, d, k);
            info->name[k] = '\0';
            for(size_t j = 0; j < k; j++)
                if((uint8_t)info->name[j] < 0x20) info->name[j] = '?';
            break;
        }
        case 0x0A:
            if(n >= 1) info->tx_power = (int8_t)d[0];
            break;
        case 0x02:
        case 0x03:
            uuid16_list(d, n, info);
            break;
        case 0x16:
            service_data(d, n, info);
            break;
        case 0xFF:
            manufacturer(d, n, info);
            break;
        default:
            break;
        }
        i += 1u + l;
    }
    named_kind = strcmp(info->kind, "BLE-Geraet") != 0;
    if(!named_kind && info->company != 0xFFFF) {
        const char* c = ble_company_name(info->company);
        if(c) {
            snprintf(info->kind, sizeof(info->kind), "%s-Geraet", c);
        } else {
            snprintf(info->kind, sizeof(info->kind), "Hersteller 0x%04X", info->company);
        }
    }
}
