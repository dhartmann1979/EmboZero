/**
 * @file embo_calendar.c
 * See embo_calendar.h.
 */
#include "embo_calendar.h"
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <ctype.h>
#include <time.h>

/* ------------------------------------------------------------------ */
/* date arithmetic                                                     */

/* Days since 1970-01-01 (proleptic Gregorian), Howard Hinnant's algorithm. */
static int32_t days_from_civil(int y, int m, int d) {
    y -= m <= 2;
    const int era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = (unsigned)(y - era * 400);
    const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + (int32_t)doe - 719468;
}

/* 0 = Monday ... 6 = Sunday */
static int weekday_of(int32_t days) {
    return (int)((days % 7 + 7 + 3) % 7);
}

/* Easter Sunday (anonymous Gregorian algorithm). */
static int32_t easter_days(int y) {
    const int a = y % 19, b = y / 100, c = y % 100, d = b / 4, e = b % 4;
    const int f = (b + 8) / 25, g = (b - f + 1) / 3, h = (19 * a + b - d - g + 15) % 30;
    const int i = c / 4, k = c % 4, l = (32 + 2 * e + 2 * i - h - k) % 7;
    const int m = (a + 11 * h + 22 * l) / 451;
    const int month = (h + l - 7 * m + 114) / 31, day = ((h + l - 7 * m + 114) % 31) + 1;
    return days_from_civil(y, month, day);
}

static bool state_in(const char* state, const char* list) {
    if(!state || !state[0]) return false;
    const size_t n = strlen(state);
    for(const char* p = list; *p;) {
        if(strncmp(p, state, n) == 0 && (p[n] == ',' || p[n] == '\0')) return true;
        p = strchr(p, ',');
        if(!p) break;
        p++;
    }
    return false;
}

/* German public holidays: nationwide ones always, regional ones when `state`
 * (ISO 3166-2 suffix like "NW") lists them. Returns the name or NULL. */
static const char* german_holiday(int y, int32_t today, const char* state) {
    const int32_t e = easter_days(y);
    struct {
        int32_t day;
        const char* name;
        const char* states; /* NULL = nationwide */
    } list[] = {
        {days_from_civil(y, 1, 1), "Neujahr", NULL},
        {days_from_civil(y, 1, 6), "Heilige Drei Könige", "BW,BY,ST"},
        {days_from_civil(y, 3, 8), "Frauentag", "BE,MV"},
        {e - 2, "Karfreitag", NULL},
        {e, "Ostersonntag", "BB"},
        {e + 1, "Ostermontag", NULL},
        {days_from_civil(y, 5, 1), "Tag der Arbeit", NULL},
        {e + 39, "Christi Himmelfahrt", NULL},
        {e + 49, "Pfingstsonntag", "BB"},
        {e + 50, "Pfingstmontag", NULL},
        {e + 60, "Fronleichnam", "BW,BY,HE,NW,RP,SL"},
        {days_from_civil(y, 8, 15), "Mariä Himmelfahrt", "SL"},
        {days_from_civil(y, 9, 20), "Weltkindertag", "TH"},
        {days_from_civil(y, 10, 3), "Tag der Deutschen Einheit", NULL},
        {days_from_civil(y, 10, 31), "Reformationstag", "BB,HB,HH,MV,NI,SH,SN,ST,TH"},
        {days_from_civil(y, 11, 1), "Allerheiligen", "BW,BY,NW,RP,SL"},
        {0, "Buß- und Bettag", "SN"}, /* filled below */
        {days_from_civil(y, 12, 25), "1. Weihnachtstag", NULL},
        {days_from_civil(y, 12, 26), "2. Weihnachtstag", NULL},
    };
    /* Wednesday before 23 November */
    const int32_t nov23 = days_from_civil(y, 11, 23);
    int32_t bb = nov23 - 1;
    while(weekday_of(bb) != 2) bb--;
    list[16].day = bb;
    for(size_t i = 0; i < sizeof(list) / sizeof(list[0]); i++) {
        if(list[i].day != today) continue;
        if(!list[i].states || state_in(state, list[i].states)) return list[i].name;
    }
    return NULL;
}

void embo_calendar_rules(EmboCalendarNow* now, const char* state) {
    now->tags = 0;
    now->advent = 0;
    now->holiday[0] = '\0';
    const int h = now->hour;
    if(h >= 6 && h < 10)
        now->tags |= EmboTagMorning;
    else if(h >= 10 && h < 17)
        now->tags |= EmboTagDay;
    else if(h >= 17 && h < 22)
        now->tags |= EmboTagEvening;
    else
        now->tags |= EmboTagNight;
    if(!now->time_valid) return; /* without a date only the hour counts (it may be 00:xx after boot) */

    const int y = now->year, m = now->month, d = now->day;
    if(m >= 3 && m <= 5)
        now->tags |= EmboTagSpring;
    else if(m >= 6 && m <= 8)
        now->tags |= EmboTagSummer;
    else if(m >= 9 && m <= 11)
        now->tags |= EmboTagAutumn;
    else
        now->tags |= EmboTagWinter;

    const int32_t today = days_from_civil(y, m, d);
    const int wd = weekday_of(today);
    if(wd >= 5) now->tags |= EmboTagWeekend;

    /* Advent: the 4th Advent is the last Sunday before 25 December. */
    const int32_t xmas = days_from_civil(y, 12, 25);
    int32_t adv4 = xmas - 1;
    while(weekday_of(adv4) != 6) adv4--;
    const int32_t adv1 = adv4 - 21;
    if(today >= adv1 && today < days_from_civil(y, 12, 24)) {
        now->tags |= EmboTagAdvent;
        now->advent = (uint8_t)((today - adv1) / 7 + 1);
        if(now->advent > 4) now->advent = 4;
        now->tags |= (uint32_t)EmboTagAdvent1 << (now->advent - 1);
    }
    if(m == 12 && d == 6) now->tags |= EmboTagNikolaus;
    if(m == 12 && d >= 24 && d <= 26) now->tags |= EmboTagChristmas;
    if(m == 12 && d == 31) now->tags |= EmboTagSilvester;
    if(m == 1 && d == 1) now->tags |= EmboTagNewYear;
    if(m == 2 && d == 14) now->tags |= EmboTagValentine;
    if(m == 10 && d == 31) now->tags |= EmboTagHalloween;
    const int32_t e = easter_days(y);
    if(today >= e - 52 && today <= e - 47) now->tags |= EmboTagCarnival; /* Weiberfastnacht .. Fastnacht */
    if(today >= e - 2 && today <= e + 1) now->tags |= EmboTagEaster; /* Karfreitag .. Ostermontag */

    const char* hol = german_holiday(y, today, state);
    if(hol) {
        now->tags |= EmboTagHoliday;
        strncpy(now->holiday, hol, sizeof(now->holiday) - 1);
        now->holiday[sizeof(now->holiday) - 1] = '\0';
    }
}

/* ------------------------------------------------------------------ */

static const struct {
    const char* name;
    uint32_t bit;
} tag_names[] = {
    {"morning", EmboTagMorning},     {"morgen", EmboTagMorning},       {"day", EmboTagDay},
    {"tag", EmboTagDay},             {"evening", EmboTagEvening},      {"abend", EmboTagEvening},
    {"night", EmboTagNight},         {"nacht", EmboTagNight},          {"spring", EmboTagSpring},
    {"fruehling", EmboTagSpring},    {"summer", EmboTagSummer},        {"sommer", EmboTagSummer},
    {"autumn", EmboTagAutumn},       {"herbst", EmboTagAutumn},        {"winter", EmboTagWinter},
    {"weekend", EmboTagWeekend},     {"wochenende", EmboTagWeekend},   {"advent", EmboTagAdvent},
    {"nikolaus", EmboTagNikolaus},   {"christmas", EmboTagChristmas},  {"weihnachten", EmboTagChristmas},
    {"silvester", EmboTagSilvester}, {"newyear", EmboTagNewYear},      {"neujahr", EmboTagNewYear},
    {"valentine", EmboTagValentine}, {"valentinstag", EmboTagValentine}, {"carnival", EmboTagCarnival},
    {"karneval", EmboTagCarnival},   {"fasching", EmboTagCarnival},    {"easter", EmboTagEaster},
    {"ostern", EmboTagEaster},       {"halloween", EmboTagHalloween},  {"holiday", EmboTagHoliday},
    {"feiertag", EmboTagHoliday},    {"urlaub", EmboTagHoliday},       {"ferien", EmboTagHoliday},
    {"vacation", EmboTagHoliday},    {"birthday", EmboTagBirthday},    {"geburtstag", EmboTagBirthday},
    {"advent1", EmboTagAdvent1},     {"advent2", EmboTagAdvent2},      {"advent3", EmboTagAdvent3},
    {"advent4", EmboTagAdvent4},
    {"happy", EmboTagHappy},         {"froh", EmboTagHappy},           {"gluecklich", EmboTagHappy},
    {"hungry", EmboTagHungry},       {"hungrig", EmboTagHungry},       {"hunger", EmboTagHungry},
    {"tired", EmboTagTired},         {"muede", EmboTagTired},          {"sad", EmboTagSad},
    {"traurig", EmboTagSad},         {"beleidigt", EmboTagSad},
};

uint32_t embo_calendar_parse_tags(const char* list) {
    uint32_t tags = 0;
    char word[24];
    while(list && *list) {
        while(*list && !isalnum((unsigned char)*list)) list++;
        size_t n = 0;
        while(*list && isalnum((unsigned char)*list)) {
            if(n < sizeof(word) - 1) word[n++] = (char)tolower((unsigned char)*list);
            list++;
        }
        word[n] = '\0';
        if(!n) break;
        for(size_t i = 0; i < sizeof(tag_names) / sizeof(tag_names[0]); i++) {
            if(strcmp(word, tag_names[i].name) == 0) tags |= tag_names[i].bit;
        }
    }
    return tags;
}

uint32_t embo_calendar_weight(uint32_t base, uint32_t tags, const EmboCalendarNow* now) {
    if(!tags) return base;
    const uint32_t hit = tags & now->tags;
    if(!hit) return 0;
    /* An occasion (Christmas, a birthday ...) should dominate the day; a
     * matching time of day or season just shows up more often. */
    if(hit & (EMBO_TAG_OCCASIONS | EMBO_TAG_NEEDS)) return base * 12;
    return base * 3;
}

/* ------------------------------------------------------------------ */
/* files (firmware only)                                               */
#ifndef EMBO_CALENDAR_HOST
#include <furi.h>
#include <furi_hal_rtc.h>
#include <storage/storage.h>

typedef struct {
    char state[8];
    char tz[48];
    char birthday[8]; /* MM-DD of the owner, optional */
} EmboCalendarConfig;

/* Read one line (without \r\n) from a file; false at EOF. */
static bool read_line(File* f, char* buf, size_t size) {
    size_t n = 0;
    char c;
    bool any = false;
    while(storage_file_read(f, &c, 1) == 1) {
        any = true;
        if(c == '\n') break;
        if(c == '\r') continue;
        if(n < size - 1) buf[n++] = c;
    }
    buf[n] = '\0';
    return any;
}

static void trim(char* s) {
    size_t n = strlen(s);
    while(n && isspace((unsigned char)s[n - 1])) s[--n] = '\0';
    size_t i = 0;
    while(s[i] && isspace((unsigned char)s[i])) i++;
    if(i) memmove(s, s + i, strlen(s + i) + 1);
}

static void config_load(Storage* storage, EmboCalendarConfig* cfg) {
    memset(cfg, 0, sizeof(*cfg));
    strcpy(cfg->tz, EMBO_DEFAULT_TZ);
    File* f = storage_file_alloc(storage);
    if(storage_file_open(f, EMBO_CALENDAR_CONFIG, FSAM_READ, FSOM_OPEN_EXISTING)) {
        char line[160];
        while(read_line(f, line, sizeof(line))) {
            char* colon = strchr(line, ':');
            if(line[0] == '#' || !colon) continue;
            *colon = '\0';
            char* key = line;
            char* val = colon + 1;
            trim(key);
            trim(val);
            if(strcasecmp(key, "State") == 0) {
                strncpy(cfg->state, val, sizeof(cfg->state) - 1);
                for(char* p = cfg->state; *p; p++) *p = (char)toupper((unsigned char)*p);
            } else if(strcasecmp(key, "Timezone") == 0 && val[0]) {
                strncpy(cfg->tz, val, sizeof(cfg->tz) - 1);
            } else if(strcasecmp(key, "Birthday") == 0) {
                strncpy(cfg->birthday, val, sizeof(cfg->birthday) - 1);
            }
        }
    }
    storage_file_close(f);
    storage_file_free(f);
}

void embo_calendar_apply_timezone(void) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    EmboCalendarConfig cfg;
    config_load(storage, &cfg);
    furi_record_close(RECORD_STORAGE);
    setenv("TZ", cfg.tz, 1);
    tzset();
}

/* holidays.txt: "YYYY-MM-DD Name" per line (from date.nager.at). */
static void holidays_from_cache(Storage* storage, EmboCalendarNow* now) {
    char key[12];
    snprintf(key, sizeof(key), "%04u-%02u-%02u", (unsigned)(now->year % 10000u), (unsigned)(now->month % 100u), (unsigned)(now->day % 100u));
    File* f = storage_file_alloc(storage);
    if(storage_file_open(f, EMBO_CALENDAR_HOLIDAYS, FSAM_READ, FSOM_OPEN_EXISTING)) {
        char line[96];
        while(read_line(f, line, sizeof(line))) {
            if(strncmp(line, key, 10) == 0) {
                now->tags |= EmboTagHoliday;
                const char* name = line[10] ? line + 11 : "";
                strncpy(now->holiday, name, sizeof(now->holiday) - 1);
                now->holiday[sizeof(now->holiday) - 1] = '\0';
                break;
            }
        }
    }
    storage_file_close(f);
    storage_file_free(f);
}

/* events.txt: "YYYY-MM-DD Y|N summary" (Y = repeats yearly). */
static void events_from_cache(Storage* storage, EmboCalendarNow* now) {
    char key[12];
    snprintf(key, sizeof(key), "%04u-%02u-%02u", (unsigned)(now->year % 10000u), (unsigned)(now->month % 100u), (unsigned)(now->day % 100u));
    File* f = storage_file_alloc(storage);
    if(storage_file_open(f, EMBO_CALENDAR_EVENTS, FSAM_READ, FSOM_OPEN_EXISTING)) {
        char line[128];
        while(read_line(f, line, sizeof(line))) {
            if(strlen(line) < 13) continue;
            const bool yearly = line[11] == 'Y';
            const bool match = yearly ? strncmp(line + 4, key + 4, 6) == 0 : strncmp(line, key, 10) == 0;
            if(!match) continue;
            const char* summary = line + 13;
            const uint32_t t = embo_calendar_parse_tags(summary);
            now->tags |= t;
            if(t & EmboTagBirthday) {
                /* "Geburtstag Mama" / "Mama Geburtstag" -> "Mama" */
                char name[48];
                strncpy(name, summary, sizeof(name) - 1);
                name[sizeof(name) - 1] = '\0';
                const char* words[] = {"Geburtstag", "geburtstag", "Birthday", "birthday", "'s", "von", "Bday"};
                for(size_t w = 0; w < sizeof(words) / sizeof(words[0]); w++) {
                    char* p;
                    while((p = strstr(name, words[w])) != NULL) memmove(p, p + strlen(words[w]), strlen(p + strlen(words[w])) + 1);
                }
                trim(name);
                strncpy(now->person, name, sizeof(now->person) - 1);
                now->person[sizeof(now->person) - 1] = '\0';
            }
        }
    }
    storage_file_close(f);
    storage_file_free(f);
}

void embo_calendar_get(EmboCalendarNow* now) {
    memset(now, 0, sizeof(*now));
    Storage* storage = furi_record_open(RECORD_STORAGE);
    EmboCalendarConfig cfg;
    config_load(storage, &cfg);

    DateTime dt;
    furi_hal_rtc_get_datetime(&dt);
    now->year = dt.year;
    now->month = dt.month;
    now->day = dt.day;
    now->hour = dt.hour;
    now->minute = dt.minute;
    now->weekday = dt.weekday;
    now->time_valid = dt.year >= 2025 && dt.year < 2100;

    embo_calendar_rules(now, cfg.state);
    if(now->time_valid) {
        holidays_from_cache(storage, now);
        events_from_cache(storage, now);
        char md[6];
        snprintf(md, sizeof(md), "%02u-%02u", (unsigned)(now->month % 100u), (unsigned)(now->day % 100u));
        if(cfg.birthday[0] && strncmp(cfg.birthday, md, 5) == 0) now->tags |= EmboTagBirthday;
    }
    furi_record_close(RECORD_STORAGE);
}
#endif
