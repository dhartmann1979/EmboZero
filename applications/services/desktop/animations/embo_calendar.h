/**
 * @file embo_calendar.h
 * What day is it for Embo: time of day, season, holidays and personal
 * occasions. The idle animation manager uses it to prefer the animations that
 * fit (see /ext/embo/schedule.txt and docs/EMBO.md).
 *
 * Sources, in this order:
 *  1. Rules built into the firmware (fixed dates, Easter-based dates, German
 *     public holidays per state) - always available, no network needed.
 *  2. /ext/embo/calendar/holidays.txt - public holidays fetched over WLAN
 *     (date.nager.at), refreshed once a day by the WLAN service.
 *  3. /ext/embo/calendar/events.txt - events from the user's own calendar
 *     (ICS link in /ext/embo/calendar.txt), e.g. birthdays.
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define EMBO_CALENDAR_CONFIG   "/ext/embo/calendar.txt"
#define EMBO_CALENDAR_HOLIDAYS "/ext/embo/calendar/holidays.txt"
#define EMBO_CALENDAR_EVENTS   "/ext/embo/calendar/events.txt"
#define EMBO_SCHEDULE_FILE     "/ext/embo/schedule.txt"
#define EMBO_DEFAULT_TZ        "CET-1CEST,M3.5.0,M10.5.0/3"

/* Tags. Bits 0..15 describe the time (part of day, season, weekend), bits
 * 16.. are occasions. An animation tagged with an active occasion is strongly
 * preferred while it lasts. */
typedef enum {
    EmboTagMorning = 1u << 0, /* 06-10 */
    EmboTagDay = 1u << 1, /* 10-17 */
    EmboTagEvening = 1u << 2, /* 17-22 */
    EmboTagNight = 1u << 3, /* 22-06 */
    EmboTagSpring = 1u << 4, /* Mar-May */
    EmboTagSummer = 1u << 5, /* Jun-Aug */
    EmboTagAutumn = 1u << 6, /* Sep-Nov */
    EmboTagWinter = 1u << 7, /* Dec-Feb */
    EmboTagWeekend = 1u << 8,
    /* Embo's needs (embo_pet.c) */
    EmboTagHappy = 1u << 9,
    EmboTagHungry = 1u << 10,
    EmboTagTired = 1u << 11,
    EmboTagSad = 1u << 12,
    EmboTagAdvent = 1u << 16,
    EmboTagNikolaus = 1u << 17,
    EmboTagChristmas = 1u << 18,
    EmboTagSilvester = 1u << 19,
    EmboTagNewYear = 1u << 20,
    EmboTagValentine = 1u << 21,
    EmboTagCarnival = 1u << 22,
    EmboTagEaster = 1u << 23,
    EmboTagHalloween = 1u << 24,
    EmboTagHoliday = 1u << 25, /* public holiday or vacation from the calendar */
    EmboTagBirthday = 1u << 26,
    EmboTagAdvent1 = 1u << 27, /* the week from the n-th Advent Sunday */
    EmboTagAdvent2 = 1u << 28,
    EmboTagAdvent3 = 1u << 29,
    EmboTagAdvent4 = 1u << 30,
} EmboTag;

#define EMBO_TAG_OCCASIONS 0xFFFF0000u
/* needs that should show strongly (hungry, tired, sulking) */
#define EMBO_TAG_NEEDS (EmboTagHungry | EmboTagTired | EmboTagSad)

typedef struct {
    bool time_valid; /* RTC holds a plausible date (set or synced) */
    uint16_t year;
    uint8_t month, day, hour, minute, weekday; /* weekday 1 = Monday */
    uint32_t tags;
    uint8_t advent; /* 1..4 while EmboTagAdvent */
    char holiday[40]; /* name of today's public holiday */
    char person[24]; /* whose birthday it is, if known */
} EmboCalendarNow;

/** Evaluate today. Reads the config and cache files on the SD card. */
void embo_calendar_get(EmboCalendarNow* now);

/** Pure rule part (no files), exposed for tests: fills tags/advent/holiday
 *  for the given date and German state code ("NW", "BY", ... or "" for
 *  nationwide only). */
void embo_calendar_rules(EmboCalendarNow* now, const char* state);

/** Parse "morning, winter christmas" into tag bits; unknown words are ignored. */
uint32_t embo_calendar_parse_tags(const char* list);

/** Effective weight of an idle animation: `tags` are its schedule tags (0 if
 *  it has none). Untagged animations keep their weight, tagged ones only play
 *  while one of their tags is active and are preferred then. */
uint32_t embo_calendar_weight(uint32_t base, uint32_t tags, const EmboCalendarNow* now);

/** Apply the time zone from the config (default Europe/Berlin). */
void embo_calendar_apply_timezone(void);

#ifdef __cplusplus
}
#endif
