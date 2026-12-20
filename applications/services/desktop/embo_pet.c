#include "embo_pet.h"
#include "animations/embo_calendar.h"
#include <string.h>

/* Rates per hour. */
#define SATIETY_DROP     4.2f /* full -> hungry in about a day */
#define SATIETY_DROP_ZZZ 2.5f
#define ENERGY_DROP      6.0f /* awake and switched on */
#define ENERGY_REST      14.0f /* night or switched off */
#define ENERGY_SLEEP     25.0f /* put to sleep */
#define MOOD_DROP        2.5f
#define MOOD_DROP_HUNGRY 3.0f
#define MOOD_DROP_TIRED  2.0f

#define STEP_S        (15u * 60u)
#define OFF_GAP_S     (45u * 60u) /* longer without an update: device was off */
#define MAX_GAP_S     (14u * 24u * 3600u)
#define DEED_PAUSE_S  120u
#define PET_PAUSE_S   300u

static float clamp100(float v) {
    return v < 0 ? 0 : (v > 100 ? 100 : v);
}

void embo_pet_reset(EmboPet* p, uint32_t now) {
    memset(p, 0, sizeof(*p));
    p->satiety = 80;
    p->energy = 80;
    p->mood = 75;
    p->last_ts = now;
    p->born_ts = now;
}

static bool is_night(int hour) {
    return hour >= 0 && (hour >= 22 || hour < 6);
}

static void step(EmboPet* p, float h, int hour, bool off) {
    p->satiety -= (p->sleeping ? SATIETY_DROP_ZZZ : SATIETY_DROP) * h;
    if(p->sleeping) {
        p->energy += ENERGY_SLEEP * h;
    } else if(off || is_night(hour)) {
        p->energy += ENERGY_REST * h;
    } else {
        p->energy -= ENERGY_DROP * h;
    }
    float md = MOOD_DROP;
    if(p->satiety < 25) md += MOOD_DROP_HUNGRY;
    if(p->energy < 20) md += MOOD_DROP_TIRED;
    if(p->sleeping || is_night(hour)) {
        md *= 0.3f; /* sleeping through the night does not make Embo sad */
    } else if(off) {
        md *= 0.4f;
    }
    p->mood -= md * h;
    p->satiety = clamp100(p->satiety);
    p->energy = clamp100(p->energy);
    p->mood = clamp100(p->mood);
    /* wakes up by itself when rested and it is day */
    if(p->sleeping && p->energy >= 98 && hour >= 6 && hour < 22) p->sleeping = false;
}

void embo_pet_advance(EmboPet* p, uint32_t now, int hour) {
    if(p->last_ts == 0 || now < p->last_ts) {
        /* clock unknown or set back: start counting from here */
        p->last_ts = now;
        return;
    }
    uint32_t gap = now - p->last_ts;
    if(gap < 60) return;
    const bool off = gap > OFF_GAP_S;
    if(gap > MAX_GAP_S) gap = MAX_GAP_S;
    /* walk forward in 15 min steps; the hour of each step is derived from now */
    uint32_t left = gap;
    while(left > 0) {
        const uint32_t s = left > STEP_S ? STEP_S : left;
        int h = -1;
        if(hour >= 0) {
            const int back_h = (int)((left - s / 2) / 3600u);
            h = ((hour - back_h) % 24 + 24) % 24;
        }
        step(p, (float)s / 3600.0f, h, off);
        left -= s;
    }
    p->last_ts = now;
}

void embo_pet_apply_deed(EmboPet* p, uint32_t now) {
    if(now - p->last_deed_ts < DEED_PAUSE_S && now >= p->last_deed_ts) return;
    p->last_deed_ts = now;
    p->mood = clamp100(p->mood + 3);
    p->energy = clamp100(p->energy - 1.5f);
    p->satiety = clamp100(p->satiety - 0.5f);
}

EmboPetResult embo_pet_apply(EmboPet* p, EmboPetAction action, uint32_t now) {
    if(action == EmboPetSleep) {
        p->sleeping = !p->sleeping;
        return p->sleeping ? EmboPetResultFellAsleep : EmboPetResultWokeUp;
    }
    bool woke = false;
    if(p->sleeping) {
        /* feeding or playing wakes Embo up, he is a bit grumpy about it */
        p->sleeping = false;
        p->mood = clamp100(p->mood - 3);
        woke = true;
    }
    EmboPetResult r = EmboPetResultOk;
    switch(action) {
    case EmboPetFeed:
        if(p->satiety > 90) {
            p->mood = clamp100(p->mood - 2);
            r = EmboPetResultFull;
        } else {
            p->satiety = clamp100(p->satiety + 35);
            p->mood = clamp100(p->mood + 4);
        }
        break;
    case EmboPetPet:
        if(p->last_pet_ts && now >= p->last_pet_ts && now - p->last_pet_ts < PET_PAUSE_S) {
            p->mood = clamp100(p->mood + 2);
            r = EmboPetResultLittle;
        } else {
            p->mood = clamp100(p->mood + 8);
        }
        p->last_pet_ts = now;
        break;
    case EmboPetPlay:
        if(p->energy < 15) {
            r = EmboPetResultTooTired;
        } else {
            p->mood = clamp100(p->mood + 15);
            p->energy = clamp100(p->energy - 10);
            p->satiety = clamp100(p->satiety - 5);
        }
        break;
    default:
        break;
    }
    (void)woke;
    return r;
}

uint32_t embo_pet_state_tags(const EmboPet* p) {
    uint32_t t = 0;
    if(p->satiety < 30) t |= EmboTagHungry;
    if(p->energy < 25 || p->sleeping) t |= EmboTagTired;
    if(p->mood < 30) t |= EmboTagSad;
    if(p->mood >= 70 && p->satiety >= 40 && p->energy >= 35 && !p->sleeping) t |= EmboTagHappy;
    return t;
}

EmboPetLook embo_pet_look(const EmboPet* p) {
    if(p->sleeping) return EmboPetLookSleeping;
    if(p->satiety < 30) return EmboPetLookHungry;
    if(p->energy < 25) return EmboPetLookTired;
    if(p->mood < 30) return EmboPetLookSad;
    return EmboPetLookHappy;
}

/* ------------------------------------------------------------------ */
#ifndef EMBO_PET_HOST
#include <furi.h>
#include <furi_hal_rtc.h>
#include <storage/storage.h>

#define TAG          "EmboPet"
#define PET_FILE     INT_PATH(".embo_pet.state")
#define PET_MAGIC    0x504D4245u /* "EBMP" */
#define PET_VERSION  1u
#define SAVE_EVERY_S (10u * 60u)

typedef struct {
    uint32_t magic;
    uint32_t version;
    EmboPet pet;
} EmboPetFile;

static FuriMutex* mutex = NULL;
static EmboPet pet;
static bool loaded = false;
static uint32_t saved_ts = 0;

static void now_and_hour(uint32_t* now, int* hour) {
    DateTime dt;
    furi_hal_rtc_get_datetime(&dt);
    *now = furi_hal_rtc_get_timestamp();
    *hour = (dt.year >= 2025 && dt.year < 2100) ? dt.hour : -1;
}

static void pet_load(uint32_t now) {
    embo_pet_reset(&pet, now);
    if(!furi_record_exists(RECORD_STORAGE)) return;
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* f = storage_file_alloc(storage);
    EmboPetFile pf;
    if(storage_file_open(f, PET_FILE, FSAM_READ, FSOM_OPEN_EXISTING) &&
       storage_file_read(f, &pf, sizeof(pf)) == sizeof(pf) && pf.magic == PET_MAGIC &&
       pf.version == PET_VERSION) {
        pet = pf.pet;
    }
    storage_file_close(f);
    storage_file_free(f);
    furi_record_close(RECORD_STORAGE);
    loaded = true;
}

static void pet_save(uint32_t now) {
    if(!furi_record_exists(RECORD_STORAGE)) return;
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* f = storage_file_alloc(storage);
    EmboPetFile pf = {.magic = PET_MAGIC, .version = PET_VERSION, .pet = pet};
    if(storage_file_open(f, PET_FILE, FSAM_WRITE, FSOM_CREATE_ALWAYS)) {
        storage_file_write(f, &pf, sizeof(pf));
        saved_ts = now;
    }
    storage_file_close(f);
    storage_file_free(f);
    furi_record_close(RECORD_STORAGE);
}

/* Lock, bring the state up to now. */
static bool pet_begin(uint32_t* now) {
    if(!mutex) return false;
    furi_mutex_acquire(mutex, FuriWaitForever);
    int hour;
    now_and_hour(now, &hour);
    if(!loaded) pet_load(*now);
    embo_pet_advance(&pet, *now, hour);
    return true;
}

static void pet_end(uint32_t now, bool force_save) {
    if(force_save || now - saved_ts >= SAVE_EVERY_S || now < saved_ts) pet_save(now);
    furi_mutex_release(mutex);
}

void embo_pet_init(void) {
    if(!mutex) mutex = furi_mutex_alloc(FuriMutexTypeNormal);
}

void embo_pet_get(EmboPet* out) {
    uint32_t now;
    if(!pet_begin(&now)) {
        embo_pet_reset(out, 0);
        return;
    }
    *out = pet;
    pet_end(now, false);
}

EmboPetResult embo_pet_do(EmboPetAction action) {
    uint32_t now;
    if(!pet_begin(&now)) return EmboPetResultOk;
    const EmboPetResult r = embo_pet_apply(&pet, action, now);
    FURI_LOG_I(
        TAG,
        "action %d -> %d (food %d energy %d mood %d)",
        action,
        r,
        (int)pet.satiety,
        (int)pet.energy,
        (int)pet.mood);
    pet_end(now, true);
    return r;
}

void embo_pet_on_deed(void) {
    uint32_t now;
    if(!pet_begin(&now)) return;
    embo_pet_apply_deed(&pet, now);
    pet_end(now, false);
}

void embo_pet_add_mood(float delta) {
    uint32_t now;
    if(!pet_begin(&now)) return;
    pet.mood = clamp100(pet.mood + delta);
    pet_end(now, true);
}

uint32_t embo_pet_tags(void) {
    EmboPet p;
    embo_pet_get(&p);
    return embo_pet_state_tags(&p);
}
#endif
