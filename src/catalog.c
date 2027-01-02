#include "asset_file.h"
#include "host.h"
#include "wardrobe_part.h"
#include "face.h"
#include "model_export.h"
#include <stdarg.h>
typedef struct {
    const char *key;
    LcEntry entry;
    bool studio;
    LcNetworkEncoder network_encode;
} Built;
#include "catalog.inc"
void report(App *a, Item *i, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    char message[220];
    vsnprintf(message, sizeof message, fmt, ap);
    va_end(ap);
    if (i) {
        SET(i->error, "%s", message);
    }
    SET(a->notice, "%s%s%.190s", i ? i->id : "", i ? "  " : "", message);
    a->notice_count++;
    fprintf(stderr, "%s\n", a->notice);
}
static bool file_ok(const char *path) {
    FILE *f = fopen(LC_FILE(path), "rb");
    if (!f) {
        return false;
    }
    bool ok = fgetc(f) != EOF;
    fclose(f);
    return ok;
}
static bool available(const char *id, const char *type) {
    if (type && !strcmp(type, "face")) {
        return id && *id >= 'a' && *id <= 'z' && face_available(id);
    }
    if (!id || !*id || strlen(id) > 40 || !type ||
        strspn(id, "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz_0123456789") != strlen(id)) {
        return false;
    }
    char path[512];
    if (!strcmp(type, "model")) {
        SET(path, "assets/characters/%.96s.glb", id);
    } else if (!strcmp(type, "animation")) {
#ifndef LC_RELEASE
        SET(path, "assets/animations/%.96s.clip", id);
        if (file_ok(path)) {
            return true;
        }
#endif
        return humanoid_clip(id) != NULL;
    } else if (!strcmp(type, "sound")) {
        SET(path, "assets/audio/%.96s.wav", id);
    } else {
        return false;
    }
    return file_ok(path);
}
// Release builds keep only the validated tutorial sheet and original
// dimensions. Loose games and shared collection artwork still use PNGs.
static bool image_size(const Item *item, const Asset *ref, const char *path, float *aspect) {
    if (ref->local) {
        char index[768];
        SET(index, "%s/assets/tutorial.sizes", item->dir);
        FILE *f = fopen(LC_FILE(index), "rb");
        if (f) {
            char name[32], line[96];
            bool valid = false;
            if (fgets(line, sizeof line, f) && !strncmp(line, "lc-images-1", 11)) {
                while (fgets(line, sizeof line, f)) {
                    unsigned w, h;
                    if (sscanf(line, "%31s %5u %5u", name, &w, &h) == 3 && !strcmp(name, ref->name)
                        && w && h && w <= 4096 && h <= 4096) {
                        *aspect = (float)w / h;
                        valid = true;
                        break;
                    }
                }
            }
            fclose(f);
            SET(index, "%s/assets/tutorial.png", item->dir);
            return valid && file_ok(index);
        }
    }
    SDL_Surface *image = SDL_LoadPNG(LC_FILE(path));
    bool valid = image && image->w > 0 && image->h > 0 && image->w <= 4096 && image->h <= 4096;
    if (valid) *aspect = (float)image->w / image->h;
    SDL_DestroySurface(image);
    return valid;
}

static bool asset(App *a, Item *i, const char *id, bool required) {
    char path[720];
    Asset ref = resolve_asset(id, i->dir, i->collection, required);
    i->humanoid |= !strcmp(id, "characters.humanoid");
    const char *name = ref.name;
    asset_path(path, sizeof path, &ref, i->dir);
    if (ref.kind == IMAGE) {
        unsigned slot = i->imageCount++;
        SET(i->images[slot], "%s", name);
        bool valid = image_size(i, &ref, path, &i->imageAspect[slot]);
        if (required && !valid) {
            report(a, i, "Missing or incompatible image %.180s", path);
            return false;
        }
        // The guide sheet and the size record satisfy the packaged reference.
        // A second generic file check would require the discarded source PNG.
        return true;
    } else if (ref.kind == EFFECT_SHEET) {
        bool blood = !strcmp(ref.name, "blood"), impacts = !strcmp(ref.name, "impacts");
        bool available = a->headless ? valid_effect_sheet(path, name)
                                     : file_ok(path) && (blood     ? a->blood
                                                         : impacts ? a->impactAtlas
                                                                   : a->warningAtlas);
        if (blood) {
            i->blood = available;
        } else if (impacts) {
            i->impacts = available;
        } else {
            i->warning = available;
        }
        if (!available && required) {
            report(a, i, "Unavailable %s at %.128s", id, path);
            return false;
        }
    } else if (ref.kind == FACE) {
        if (file_ok(path)) {
            if (i->faces.count >= (int)ARRAY(i->faces.id) - 1) {
                report(a, i, "Too many face expressions");
                return false;
            }
            SET(i->faces.id[i->faces.count], "%s", name);
            i->faceRequired[i->faces.count] = required;
            i->faces.count++;
        }
    } else if (ref.kind == PROP) {
        if (file_ok(path)) {
            if (i->libraries >= ARRAY(i->props)) {
                report(a, i, "Too many prop libraries");
                return false;
            }
            PropLibrary *lib = &i->props[i->libraries++];
            SET(lib->path, "%s", path);
            lib->optional = !required;
        }
    } else if (ref.kind == SOUND) {
        if (required && file_ok(path) && !valid_audio(path)) {
#ifdef LC_RELEASE
            report(a, i, "Incompatible %s at %.128s", id, path);
            return false;
#else
            fprintf(stderr, "%s: incompatible %s (%s)\n", i->id, id, path);
            return true;
#endif
        }
        if (file_ok(path)) {
            i->effects[i->effectCount++] = ref;
        }
    }
    bool present = ref.kind == CLIP && !ref.local ? available(name, "animation") : file_ok(path);
    if (ref.kind == GARMENT && present) {
        size_t bytes;
        unsigned char *data = lc_read(path, &bytes);
        present = wardrobe_part_valid(data, bytes);
        free(data);
    }
    if (ref.kind == CLIP && present) {
        i->clips[i->clip_count++] = ref;
    }
    if (!present) {
        if (ref.kind == CLIP && !ref.local) {
            SET(path, "%s", HUMANOID_GLB);
        }
#ifndef LC_RELEASE
        if (required && (ref.kind == CLIP || ref.kind == SOUND || ref.kind == GARMENT)) {
            fprintf(stderr, "%s / %s / humanoid: missing %s\n", i->id, id, path);
            return true;
        }
#endif
        if (required) {
            report(a, i, "Missing %s at %.128s", id, path);
            return false;
        }
        fprintf(stderr, "%s: optional %s missing (%s)\n", i->id, id, path);
    }
    return true;
}
int shared_clip(const Item *item, const char *name) {
    for (int k = 0; k < item->clip_count; ++k) {
        const Asset *ref = &item->clips[k];
        if (!ref->local && !strcmp(ref->name, name)) {
            return k;
        }
    }
    return -1;
}
static void read_item(App *a, Item *i, const char *folder) {
    char path[650], error[240];
    SET(path, "%s/game.json", i->dir);
    Manifest m;
    if (!manifest_read(&m, path, folder, i->dynamic ? PLATFORM : NULL, error, sizeof error)) {
        report(a, i, "%s", error);
        return;
    }
    i->tutorial = malloc(sizeof *i->tutorial);
    if (!i->tutorial) {
        report(a, i, "Cannot allocate tutorial");
        return;
    }
    *i->tutorial = m.tutorial;
    i->cinematic = m.cinematic;
    SET(i->collection, "%s", m.collection);
    SET(i->title, "%s", m.title);
    SET(i->version, "%s", m.version);
    SET(i->instructions, "%s", m.instructions);
    SET(i->controls, "%s", m.controls);
    i->min = m.min;
    i->max = m.max;
    i->preview = m.preview;
    i->sprint = m.sprint;
    i->partCount = m.partCount;
    memcpy(i->parts, m.parts, sizeof m.parts);
    i->studioTools = m.studioTools;
    i->skinHits = m.skinHits;
    i->ion = m.ion;
    i->sandEvents = m.sandEvents;
    i->studio = m.studio;
    i->capabilities = m.capabilities;
    i->input = m.input;
    if (i->dynamic) {
        SET(path, "%s/" LIBRARY, i->dir);
        if (!file_ok(path)) {
            report(a, i, "Missing " LIBRARY);
            return;
        }
    }
    for (unsigned k = 0; k < m.assets; k++) {
        if (!asset(a, i, m.ids[k], k < m.required)) {
            return;
        }
    }
    // Keep the declared names separate from optional, host-supplied variants.
    // A local clip with either short name must keep its own identity.
    i->declaredClips = i->clip_count;
    for (int k = 0; k < i->declaredClips; ++k) {
        const Asset *base = &i->clips[k];
        const char *variant = base->local ? NULL : avatar_variant(FIT_FEMALE, base->name);
        if (variant && shared_clip(i, variant) < 0 && i->clip_count < (int)ARRAY(i->clips)) {
            char id[48];
            SET(id, "animations.%s", variant);
            if (!asset(a, i, id, false)) {
                return;
            }
        }
    }
    i->pool = true;
}
static void add(App *a, const char *folder, LcEntry entry, bool studio) {
    if (!manifest_id(folder)) {
        return;
    }
    if (!strcmp(folder, a->items[STUDIO_SLOT].id)) {
        report(a, NULL, "Duplicate game %s", folder);
        return;
    }
    for (int k = 0; k < a->total; k++) {
        if (!strcmp(folder, a->items[k].id)) {
            report(a, NULL, "Duplicate game %s", folder);
            return;
        }
    }
    Item candidate;
    Item *i = &candidate;
    *i = (Item){.entry = entry, .dynamic = !entry};
    for (const Built *b = built; entry && b->key; ++b)
        if (b->entry == entry) i->network_encode = b->network_encode;
    SET(i->id, "%s", folder);
    SET(i->title, "%s", folder);
    SET(i->dir, "%s/%s", entry ? "bundled" : "installed", folder);
    read_item(a, i, folder);
    if (entry && !*i->error && studio != i->studio) {
        report(a, i, "Bundled role changed, rebuild the host");
    }
    if (entry ? studio : i->studio) {
        if (*a->items[STUDIO_SLOT].id) {
            report(a, NULL, "Studio slot occupied by %s, ignoring %s", a->items[STUDIO_SLOT].id, folder);
            free(i->tutorial);
            return;
        }
        i->pool = false;
        a->items[STUDIO_SLOT] = *i;
    } else if (a->total < CAP) {
        a->items[a->total++] = *i;
    } else {
        free(i->tutorial);
    }
}
static SDL_EnumerationResult SDLCALL discover(void *ptr, const char *dir, const char *name) {
    (void)dir;
    char path[640];
    SDL_PathInfo stat;
    SET(path, "installed/%s", name);
    if (SDL_GetPathInfo(LC_FILE(path), &stat) && stat.type == SDL_PATHTYPE_DIRECTORY) {
        add(ptr, name, NULL, false);
    }
    return SDL_ENUM_CONTINUE;
}
void unload_packages(App *a) {
    for (int k = 0; k <= a->total; k++) {
        Item *i = &a->items[k == a->total ? STUDIO_SLOT : k];
        if (!i->so) {
            continue;
        }
        SDL_UnloadObject(i->so);
        i->so = NULL;
        i->entry = NULL;
        i->network_encode = NULL;
        i->game = NULL;
        i->checked = false;
        memset(i->invalid, 0, sizeof i->invalid);
    }
}
void close_catalog(App *a) {
    unload_packages(a);
    humanoid_close();
    for (int k = 0; k < CAP + 1; ++k) {
        free(a->items[k].tutorial);
        a->items[k].tutorial = NULL;
    }
    a->total = 0;
    a->items[STUDIO_SLOT] = (Item){0};
    a->current = -1;
}
void scan(fw_game_t *g) {
    App *a = g->state;
    // The order of installed games can change on rescan. Keep exclusions by ID.
    char excluded[CAP][sizeof a->items[0].id];
    int count = 0;
    for (int i = 0; i < a->total; i++) {
        if (!a->items[i].pool && !a->items[i].error[0]) {
            memcpy(excluded[count++], a->items[i].id, sizeof excluded[0]);
        }
    }
    preparation_close(g);
    clear_fits(g);
    close_catalog(a);
    if (!humanoid_open(HUMANOID_GLB)) {
        fprintf(stderr, "Cannot read %s\n", HUMANOID_GLB);
    }
    face_shutdown();
    a->sheetCount = 0;
    memset(a->covers, 0, sizeof a->covers);
    a->notice_count = 0;
    for (const Built *b = built; b->key; b++) {
        add(a, b->key, b->entry, b->studio);
    }
    SDL_EnumerateDirectory("installed", discover, a);
    a->catalogFocus = lc_clamp(a->catalogFocus, 0, a->total ? a->total - 1 : 0);
    for (int i = 0; i < a->total; i++) {
        for (int j = 0; j < count; j++) {
            if (!strcmp(a->items[i].id, excluded[j])) {
                a->items[i].pool = false;
                break;
            }
        }
    }
    if (!a->notice_count) {
        SET(a->notice, "%d games available", a->total);
    }
}
bool activate(App *a, int n) {
    if (n < 0 || (n >= a->total && !(n == STUDIO_SLOT && *a->items[n].id))) {
        return false;
    }
    Item *i = &a->items[n];
    if (*i->error) {
        return false;
    }
    if (!i->game) {
        if (i->dynamic && !i->so) {
            char path[900];
            SET(path, "%s%s/" LIBRARY, SDL_GetBasePath(), i->dir);
            i->so = SDL_LoadObject(path);
            if (i->so) {
                i->entry = (LcEntry)SDL_LoadFunction(i->so, "licornus_game");
                i->network_encode = (LcNetworkEncoder)SDL_LoadFunction(i->so, "licornus_network_snapshot");
            }
            if (!i->entry) {
                report(a, i, "Loading " LIBRARY " failed: %.140s", SDL_GetError());
                return false;
            }
        }
        static const LcHost host = {LC_API,          sizeof(LcHost),  available,
                                    sizeof(LcScene), sizeof(LcRound), &lc_runtime_v1};
        const LcGame *g = i->entry(&host);
        if (!g || g->api != LC_API || (g->size != offsetof(LcGame, scenery) && g->size != sizeof *g) ||
            !g->id || strcmp(g->id, i->id) || !g->draw || !g->step || g->state_size > 32u * 1024 * 1024 ||
            !g->badge || !g->description) {
            report(a, i, "Incompatible game interface");
            return false;
        }
        char pregameError[160];
        if (!prep_api_valid(g, pregameError, sizeof pregameError) || g->cinematic.policy != i->cinematic) {
            report(a, i, "%s",
                   g->cinematic.policy != i->cinematic ? "Cinematic manifest/API mismatch" : pregameError);
            return false;
        }
        i->game = g;
        if (i->input.look == LOOK_LEGACY) {
            i->input = (InputMap){.look = g->mouse_aim ? LOOK_FREE : LOOK_OFF,
                                  .primary = g->mouse_aim  ? THROW
                                             : i->skinHits ? 0
                                                           : ACTION,
                                  .secondary = g->mouse_aim ? RECALL : 0,
                                  .block = g->mouse_aim ? GUARD : 0,
                                  .middle = g->mouse_aim ? GUARD : 0,
                                  .shift = i->sprint      ? SPRINT
                                           : g->mouse_aim ? BOOST
                                                          : 0};
        }
        SET(i->badge, "%s", g->badge);
        SET(i->description, "%s", g->description);
    }
    a->current = n;
    return true;
}
