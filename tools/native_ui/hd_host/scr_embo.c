/* Embo pet screen (applications/services/desktop/views/desktop_view_embo.c). */
#define EMBO_PET_HOST
#define EMBO_CALENDAR_HOST
#include "../../../applications/services/desktop/animations/embo_calendar.c"
#include "../../../applications/services/desktop/embo_pet.c"
#include "../../../applications/services/desktop/embo_pet_icons.c"
#include "../../../applications/services/desktop/views/desktop_view_embo.c"

void scr_embo(Canvas* c, int variant) {
    static bool reg = false;
    if(!reg) { desktop_embo_view_register_sprites(); reg = true; }
    EmboViewModel m = {0};
    embo_pet_reset(&m.pet, 1000);
    switch(variant) {
    case 0: m.pet.satiety = 82; m.pet.mood = 88; m.pet.energy = 70; m.sel = 0; break;
    case 1: m.pet.satiety = 18; m.pet.mood = 40; m.pet.energy = 60; m.sel = 0; break;
    case 2: m.pet.satiety = 60; m.pet.mood = 70; m.pet.energy = 30; m.sel = 1;
            m.msg = "Schnurr ..."; m.reaction = &I_EmboPetLove_56x56; break;
    case 3: m.pet.satiety = 55; m.pet.mood = 50; m.pet.energy = 40; m.pet.sleeping = true; m.sel = 3; break;
    }
    embo_view_draw(c, &m);
}
