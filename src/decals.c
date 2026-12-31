#include "asset_file.h"
#include "decals.h"
#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const Decals default_decals = {.layer = {
                                   [DECAL_FACE] = {{0, 1.499f, .123f, .335056f, .35088f, .21f, 0, 1}},
                                   [DECAL_LOGO] = {{0, 1.115f, .155f, .16f, .16f, .18f, 0, 1}},
                               }};
const float decal_low[] = {-.8f, 0, -.6f, .01f, .01f, .005f, -180, 0};
const float decal_high[] = {.8f, 2, .6f, 1, 1, 1, 180, 1};
const float decal_step[] = {.001f, .001f, .001f, .002f, .002f, .005f, 1, .01f};
static const char *keys[] = {"face", "logo"};
#define DECAL_FILE "assets/characters/decals.cfg"

const char *decal_path(void) {
    const char *override = getenv("LICORNUS_DECALS");
    if (override && *override) {
        return override;
    }
    if (SDL_GetPathInfo("../.licornus-build", NULL) &&
        SDL_GetPathInfo("../../../include/licornus/game.h", NULL)) {
        return "../../../" DECAL_FILE;
    }
    if (SDL_GetPathInfo("assets.zip", NULL)) {
        static char user[4096];
        return fw_game_preferences_path("licornus", "licornus", "decals.cfg", user, sizeof user) ? user : "";
    }
    return DECAL_FILE;
}

static bool valid(const Decals *d) {
    for (int i = 0; i < DECAL_LAYERS; i++) {
        for (int j = 0; j < DECAL_FIELDS; j++) {
            float v = d->layer[i].v[j];
            if (!(v >= decal_low[j] && v <= decal_high[j])) {
                return false;
            }
        }
    }
    return true;
}
bool decals_read(Decals *out, const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) {
        return false;
    }
    Decals d = {0};
    char key[32];
    int version;
    bool ok = fscanf(f, "%31s %d", key, &version) == 2 && !strcmp(key, "licornus-decals") && version == 1;
    for (int i = 0; ok && i < DECAL_LAYERS; i++) {
        ok = fscanf(f, "%31s", key) == 1 && !strcmp(key, keys[i]);
        for (int j = 0; ok && j < DECAL_FIELDS; j++) {
            ok = fscanf(f, "%f", &d.layer[i].v[j]) == 1;
        }
    }
    ok = ok && fscanf(f, "%1s", key) == EOF && !ferror(f) && valid(&d);
    fclose(f);
    if (ok) {
        *out = d;
    }
    return ok;
}
void decals_load(Decals *out) {
    *out = default_decals;
    if (!decals_read(out, decal_path()) &&
        !(SDL_GetPathInfo("assets.zip", NULL) && decals_read(out, LC_FILE(DECAL_FILE)))) {
        fprintf(stderr, "Using default decals, missing or invalid %s\n", decal_path());
    }
}
// Preserve the exact float while avoiding churn in unrelated fields when
// reviewing a single placement adjustment in source control.
static void write_number(FILE *f, float value) {
    char text[32];
    for (int digits = 1; digits <= 9; digits++) {
        snprintf(text, sizeof text, "%.*g", digits, value);
        if (strtof(text, NULL) == value) {
            break;
        }
    }
    fprintf(f, " %s", text);
}
bool decals_save(const Decals *d) {
    const char *path = decal_path();
    char tmp[1024];
    int n = snprintf(tmp, sizeof tmp, "%s.tmp", path);
    if (n <= 0 || (size_t)n >= sizeof tmp || !valid(d)) {
        return false;
    }
    FILE *f = fopen(tmp, "wb");
    if (!f) {
        return false;
    }
    fputs("licornus-decals 1\n", f);
    for (int i = 0; i < DECAL_LAYERS; i++) {
        fputs(keys[i], f);
        for (int j = 0; j < DECAL_FIELDS; j++) {
            write_number(f, d->layer[i].v[j]);
        }
        fputc('\n', f);
    }
    bool ok = !ferror(f);
    ok = fclose(f) == 0 && ok;
    Decals check;
    if (ok && decals_read(&check, tmp) && !memcmp(&check, d, sizeof check) && SDL_RenamePath(tmp, path)) {
        return true;
    }
    SDL_RemovePath(tmp);
    return false;
}

bool lc_decal_project(fw_overlay_t *layer, Placement placement, float right) {
    const float *v = placement.v;
    layer->opacity = v[ALPHA];
    fw_overlay_projector_t p = {.center = {v[DX], v[DY], v[DZ]},
                                .right = {right, 0, 0},
                                .up = {0, 1, 0},
                                .width = v[DW],
                                .height = v[DH],
                                .depth = v[DEPTH],
                                .rotation = v[ANGLE] * (3.14159265f / 180)};
    return fw_overlay_project(&layer->projection, p, NULL, NULL);
}
