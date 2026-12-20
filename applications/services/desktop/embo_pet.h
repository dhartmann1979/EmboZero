/* Embo as a small pet (Tamagotchi mechanic).
 *
 * Three needs, 0..100: satiety (falls over about a day, also while the device
 * is off), energy (falls while awake, comes back at night, while switched off
 * or when Embo is put to sleep) and mood (rises when the device is used,
 * falls slowly and faster when Embo is hungry or tired). The owner can feed,
 * pet, play with and put Embo to sleep. The needs pick the idle animations
 * (tags hungry/tired/sad/happy in /ext/embo/schedule.txt). Embo never dies.
 *
 * State: /int/.embo_pet.state, updated lazily from the RTC time. */
#pragma once

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    float satiety; /* 0 hungry .. 100 full */
    float energy; /* 0 exhausted .. 100 rested */
    float mood; /* 0 sulking .. 100 happy */
    bool sleeping; /* put to sleep by the owner */
    uint32_t last_ts; /* RTC timestamp of the last update */
    uint32_t last_pet_ts;
    uint32_t last_deed_ts;
    uint32_t born_ts;
} EmboPet;

typedef enum {
    EmboPetFeed,
    EmboPetPet,
    EmboPetPlay,
    EmboPetSleep, /* toggles: put to sleep / wake up */
} EmboPetAction;

typedef enum {
    EmboPetResultOk,
    EmboPetResultFull, /* fed while full */
    EmboPetResultTooTired, /* play while exhausted */
    EmboPetResultWokeUp,
    EmboPetResultFellAsleep,
    EmboPetResultLittle, /* petted again too soon: only a little happier */
} EmboPetResult;

typedef enum {
    EmboPetLookHappy,
    EmboPetLookHungry,
    EmboPetLookTired,
    EmboPetLookSad,
    EmboPetLookSleeping,
} EmboPetLook;

/* ---- pure logic (also built on the host for tests) ---- */
void embo_pet_reset(EmboPet* p, uint32_t now);
/* Advance the needs to `now`. `hour` is the local hour (0..23) or -1 if the
 * clock is unknown. */
void embo_pet_advance(EmboPet* p, uint32_t now, int hour);
EmboPetResult embo_pet_apply(EmboPet* p, EmboPetAction action, uint32_t now);
void embo_pet_apply_deed(EmboPet* p, uint32_t now);
/* Animation tags for the current needs (EmboTagHungry ... see embo_calendar.h). */
uint32_t embo_pet_state_tags(const EmboPet* p);
EmboPetLook embo_pet_look(const EmboPet* p);

/* ---- firmware ---- */
void embo_pet_init(void);
/* Copy of the current state (advanced to now). */
void embo_pet_get(EmboPet* out);
EmboPetResult embo_pet_do(EmboPetAction action);
/* Any use of the device (dolphin deed): Embo likes being busy. */
void embo_pet_on_deed(void);
uint32_t embo_pet_tags(void);
/* Small joys from elsewhere (a new place found): mood +delta, saved. */
void embo_pet_add_mood(float delta);

#ifdef __cplusplus
}
#endif
