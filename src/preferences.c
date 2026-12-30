#include "host.h"

/* A separate bounded store keeps existing appearance/profile saves intact. */
typedef struct {
    char signature[8];
    unsigned count;
} PreferenceFile;
LcPreparation game_preferences(const App *a, const char *id) {
    for (unsigned k = 0; k < a->preferenceCount; ++k) {
        if (!strcmp(a->preferences[k].id, id)) {
            return a->preferences[k].values;
        }
    }
    return (LcPreparation){0};
}
void load_preferences(App *a) {
    a->preferenceCount = 0;
    if (!*a->save) {
        return;
    }
    char path[800];
    SET(path, "%s.games", a->save);
    size_t size = 0;
    PreferenceFile *file = lc_read(path, &size);
    if (!file) {
        return;
    }
    if (size >= sizeof *file && !memcmp(file->signature, "LCPREF01", 8) && file->count <= CAP &&
        size == sizeof *file + file->count * sizeof(GamePreferences)) {
        const GamePreferences *entries = (const void *)(file + 1);
        bool valid = true;
        for (unsigned k = 0; k < file->count && valid; ++k) {
            const GamePreferences *p = entries + k;
            valid = p->id[0] && memchr(p->id, 0, sizeof p->id) && p->values.revision &&
                    prep_settings_valid(&(LcSettings){.local = p->values});
            for (unsigned j = 0; j < k && valid; ++j) {
                valid = strcmp(p->id, entries[j].id) != 0;
            }
        }
        if (valid) {
            memcpy(a->preferences, entries, file->count * sizeof *entries);
            a->preferenceCount = file->count;
        }
    }
    free(file);
}
bool store_preferences(App *a, const char *id, const LcPreparation *values) {
    unsigned k = 0;
    for (; k < a->preferenceCount && strcmp(a->preferences[k].id, id); ++k) {
    }
    if (k == CAP) {
        report(a, NULL, "Game preference store is full");
        return false;
    }
    if (k == a->preferenceCount) {
        ++a->preferenceCount;
        SET(a->preferences[k].id, "%s", id);
    }
    a->preferences[k].values = *values;
    if (!*a->save) {
        return true;
    }
    char path[800], temporary[820];
    SET(path, "%s.games", a->save);
    SET(temporary, "%s.tmp", path);
    FILE *f = fopen(temporary, "wb");
    if (f) {
        PreferenceFile header = {.count = a->preferenceCount};
        memcpy(header.signature, "LCPREF01", sizeof header.signature);
        bool ok = fwrite(&header, sizeof header, 1, f) == 1 &&
                  fwrite(a->preferences, sizeof *a->preferences, header.count, f) == header.count;
        if (!fclose(f) && ok && SDL_RenamePath(temporary, path)) {
            return true;
        }
    }
    report(a, NULL, "Could not save game preferences");
    return false;
}
