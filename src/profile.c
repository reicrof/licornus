#include "host.h"
#include <fieldwork/paths.h>
_Static_assert(sizeof(Profile) == 123080,
               "LIC01 requires an explicit migration if its saved layout changes");
enum { METAL_BASE = 11, METAL_TRIM = 1 };
void round_metals(App *a, unsigned out[2]) {
    const Item *item = current(a);
    for (unsigned i = 0; i < 2; ++i) {
        int index = a->profile.value[METAL1 + i];
        bool standard = index == (i ? METAL_TRIM : METAL_BASE);
        out[i] = item && item->ion && standard ? 0x2e3540 : palette[index];
    }
}
void load(App *a) {
    Profile *p = &a->profile;
    *p = (Profile){.signature = "LIC01",
                   .name = "Player",
                   .music = 5,
                   .effects = 7,
                   .value = {[HAIR] = 21,
                             [SKIN] = 1,
                             [EYES] = 14,
                             [HAIR_COLOR] = 13,
                             [METAL1] = METAL_BASE,
                             [METAL2] = METAL_TRIM,
                             [FABRIC1] = 10,
                             [FABRIC2] = 2,
                             [LEATHER1] = 13,
                             [LEATHER2] = 9,
                             [MISC] = 7,
                             [LOGO_SIZE] = 2,
                             [LOGO_COLOR] = 1}};
    for (int k = 0; k < LC_KEYS; k++) {
        p->keys[k] = controls[k].key;
    }
    const char *custom = getenv("LICORNUS_PROFILE");
    if (custom) {
        SET(a->save, "%s", custom);
    } else if (!a->testing) {
        if (!fw_game_preferences_path("licornus", "licornus", "profile.sav", a->save, sizeof a->save)) {
            a->save[0] = 0;
        }
    }
    if (!*a->save) {
        return;
    }
    size_t n;
    Profile *q = lc_read(a->save, &n);
    if (q && n == sizeof *q && !memcmp(q->signature, p->signature, 8) && q->theme >= 0 && q->theme < 8 &&
        q->unlocked >= 0 && (unsigned)q->unlocked <= ARRAY(q->award) && q->music >= 0 && q->music <= 10 &&
        q->effects >= 0 && q->effects <= 10) {
        q->name[47] = 0;
        for (int i = 0; i < FIELDS; i++) {
            if (q->value[i] < 0 || q->value[i] >= limits[i]) {
                q->value[i] = p->value[i];
            }
        }
        for (int i = 0; i < q->unlocked; i++) {
            q->award[i].id[47] = 0;
            q->award[i].title[63] = 0;
            q->award[i].description[127] = 0;
        }
        *p = *q;
    }
    free(q);
}
void save(App *a) {
    if (!*a->save) {
        return;
    }
    char tmp[800];
    SET(tmp, "%s.tmp", a->save);
    FILE *f = fopen(tmp, "wb");
    if (f) {
        bool ok = fwrite(&a->profile, sizeof a->profile, 1, f) == 1;
        if (!fclose(f) && ok && SDL_RenamePath(tmp, a->save)) {
            return;
        }
    }
    report(a, NULL, "Could not save the player profile");
}
