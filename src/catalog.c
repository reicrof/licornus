#include "host.h"
#include "face.h"
#include <stdarg.h>
typedef struct {
    const char *key;
    LcEntry entry;
} Built;
#include "catalog.inc"
#ifdef _WIN32
#define PLATFORM "windows-x64"
#define LIBRARY "game.dll"
#else
#define PLATFORM "linux-x64"
#define LIBRARY "game.so"
#endif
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
static int number(fw_json_view_t *v, int obj, const char *k) {
    int i = fw_json_field(v, obj, k);
    if (i < 0 || v->tokens[i].kind != FW_JSON_LITERAL) {
        return -1;
    }
    char *end;
    long n = strtol(v->text + v->tokens[i].begin, &end, 10);
    return end == v->text + v->tokens[i].end && n >= 0 && n < 65536 ? (int)n : -1;
}
static bool file_ok(const char *path) {
    FILE *f = fopen(path, "rb");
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
        SET(path, "assets/animations/%.96s.clip", id);
    } else if (!strcmp(type, "sound")) {
        SET(path, "assets/audio/%.96s.wav", id);
    } else {
        return false;
    }
    return file_ok(path);
}
static bool feature(const char *name) {
    return !strcmp(name, "humanoid.hands") || !strcmp(name, "race_movement") || !strcmp(name, "trails");
}
static bool asset(App *a, Item *i, const char *id, bool required) {
    char path[720];
    const char *dot = strchr(id, '.');
    if (!dot || dot == id || !dot[1] || strlen(dot + 1) > 31 ||
        strspn(dot + 1, !strncmp(id, "faces.", 6)
                            ? "abcdefghijklmnopqrstuvwxyz_0123456789-"
                            : "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz_0123456789") !=
            strlen(dot + 1)) {
        report(a, i, "Invalid asset ID %.64s", id);
        return false;
    }
    const char *name = dot + 1;
    if (!strncmp(id, "faces.", 6)) {
        SET(path, "assets/characters/faces/%s.png", name);
        if (name[0] < 'a' || name[0] > 'z') {
            report(a, i, "Invalid expression ID");
            return false;
        }
        if (file_ok(path)) {
            if (i->faces.count >= (int)ARRAY(i->faces.id) - 1) {
                report(a, i, "Too many face expressions");
                return false;
            }
            SET(i->faces.id[i->faces.count], "%s", name);
            i->faceRequired[i->faces.count] = required;
            i->faces.count++;
        }
    } else if (!strncmp(id, "characters.", 11)) {
        SET(path, "assets/characters/%s.glb", name);
    } else if (!strncmp(id, "props.", 6) || !strncmp(id, "sharedProps.", 12)) {
        SET(path, "%s/assets/%s.glb", id[0] == 'p' ? i->dir : ".", name);
        if (file_ok(path)) {
            if (i->libraries >= ARRAY(i->props)) {
                report(a, i, "Too many prop libraries");
                return false;
            }
            PropLibrary *lib = &i->props[i->libraries++];
            SET(lib->path, "%s", path);
            lib->optional = !required;
        }
    } else if (!strncmp(id, "sound.", 6)) {
        SET(path, "%s/assets/audio/%s.wav", i->dir, name);
        if (!file_ok(path)) {
            SET(path, "assets/audio/%s.wav", name);
        }
        if (file_ok(path)) {
            if (i->effectCount >= MAX_EFFECTS) {
                report(a, i, "Too many sound effects");
                return false;
            }
            i->requiredEffect[i->effectCount] = required;
            SET(i->effects[i->effectCount], "%s", name);
            i->effectCount++;
        }
    } else if (!strncmp(id, "local.", 6) || !strncmp(id, "animations.", 11)) {
        if (i->clip_count >= MAX_CLIPS) {
            report(a, i, "Too many clips");
            return false;
        }
        bool local = id[0] == 'l';
        SET(path, "%s/assets/animations/%s.clip", local ? i->dir : ".", name);
        if (file_ok(path)) {
            i->optional[i->clip_count] = !required;
            SET(i->clips[i->clip_count], "%s", id);
            i->clip_count++;
            return true;
        }
    } else {
        report(a, i, "Unknown asset type %s", id);
        return false;
    }
    if (!file_ok(path)) {
#ifndef LC_RELEASE
        if (required && (!strncmp(id, "local.", 6) || !strncmp(id, "animations.", 11))) {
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
static void read_item(App *a, Item *i, const char *folder) {
    char path[650], key[48], platform[36];
    SET(path, "%s/game.json", i->dir);
    size_t size;
    char *data = lc_read(path, &size);
    fw_alloc_t *tmp = fw_alloc_create("manifest", 16 << 20, 0);
    fw_json_view_t v;
    if (!data || size > 32768 || !fw_json_view(&v, data, size, tmp) || v.count < 1 ||
        v.tokens[0].kind != FW_JSON_OBJECT) {
        goto bad;
    }
#define GET(field, dst) fw_json_string(&v, fw_json_field(&v, 0, field), dst, sizeof(dst))
    if (!GET("id", key) || strcmp(key, folder) || !GET("title", i->title) ||
        !GET("instructions", i->instructions) || !GET("controls", i->controls) ||
        !GET("version", i->version)) {
        goto bad;
    }
    if (number(&v, 0, "manifestVersion") != 1) {
        report(a, i, "Expected manifest 1, found %d", number(&v, 0, "manifestVersion"));
        goto end;
    }
    i->min = number(&v, 0, "min");
    i->max = number(&v, 0, "max");
    if (i->min < 2 || i->max < i->min || i->max > LC_PLAYERS) {
        goto bad;
    }
    int req = fw_json_field(&v, 0, "requires");
    if (req < 0) {
        goto bad;
    }
    int api = number(&v, req, "licornusApi");
    if (api != LC_API) {
        report(a, i, "%s needs SDK %d, installed %d", i->version, api, LC_API);
        goto end;
    }
    if (i->dynamic) {
        if (!GET("platform", platform)) {
            goto bad;
        }
        if (strcmp(platform, PLATFORM)) {
            report(a, i, "Requires %s, running " PLATFORM, platform);
            goto end;
        }
        SET(path, "%s/" LIBRARY, i->dir);
        if (!file_ok(path)) {
            report(a, i, "Missing " LIBRARY);
            goto end;
        }
    }
    for (int k = 0; k < 3; k++) {
        int arr = fw_json_field(&v, k == 2 ? 0 : req,
                                k == 0   ? "features"
                                : k == 1 ? "assets"
                                         : "optionalAssets");
        if (arr < 0 && k == 2) {
            continue;
        }
        if (arr < 0 || v.tokens[arr].kind != FW_JSON_ARRAY) {
            goto bad;
        }
        for (int j = arr + 1; j < v.tokens[arr].next; j = v.tokens[j].next) {
            char id[48];
            if (!fw_json_string(&v, j, id, sizeof id)) {
                goto bad;
            }
            if (!k) {
                if (!feature(id)) {
                    report(a, i, "Missing SDK feature %s", id);
                    goto end;
                }
            } else if (!asset(a, i, id, k == 1)) {
                goto end;
            }
        }
    }
    int previewToken = fw_json_field(&v, 0, "preview");
    i->preview = previewToken >= 0 && v.tokens[previewToken].kind == FW_JSON_LITERAL &&
                 !strncmp(v.text + v.tokens[previewToken].begin, "true", 4);
    i->pool = true;
    goto end;
bad:
    report(a, i, "Invalid manifest in %s", folder);
end:
    fw_alloc_release(tmp);
    free(data);
}
static void add(App *a, const char *folder, LcEntry entry) {
    if (a->total >= CAP || folder[0] < 'a' || folder[0] > 'z' || strlen(folder) > 43 ||
        strspn(folder, "abcdefghijklmnopqrstuvwxyz0123456789_") != strlen(folder)) {
        return;
    }
    for (int k = 0; k < a->total; k++) {
        if (!strcmp(folder, a->items[k].id)) {
            report(a, NULL, "Duplicate game %s", folder);
            return;
        }
    }
    Item *i = &a->items[a->total++];
    *i = (Item){.entry = entry, .dynamic = !entry};
    SET(i->id, "%s", folder);
    SET(i->title, "%s", folder);
    SET(i->dir, "%s/%s", entry ? "bundled" : "installed", folder);
    read_item(a, i, folder);
}
static SDL_EnumerationResult SDLCALL discover(void *ptr, const char *dir, const char *name) {
    (void)dir;
    char path[640];
    SDL_PathInfo stat;
    SET(path, "installed/%s", name);
    if (SDL_GetPathInfo(path, &stat) && stat.type == SDL_PATHTYPE_DIRECTORY) {
        add(ptr, name, NULL);
    }
    return SDL_ENUM_CONTINUE;
}
void unload_packages(App *a) {
    for (int k = 0; k < a->total; k++) {
        Item *i = a->items + k;
        if (!i->so) {
            continue;
        }
        SDL_UnloadObject(i->so);
        i->so = NULL;
        i->entry = NULL;
        i->game = NULL;
        i->checked = false;
        memset(i->invalid, 0, sizeof i->invalid);
    }
}
void close_catalog(App *a) {
    unload_packages(a);
    a->total = 0;
    a->current = -1;
}
void scan(App *a) {
    close_catalog(a);
    face_shutdown();
    a->page = 0;
    a->artPage = -1;
    a->notice_count = 0;
    for (const Built *b = built; b->key; b++) {
        add(a, b->key, b->entry);
    }
    SDL_EnumerateDirectory("installed", discover, a);
    if (!a->notice_count) {
        SET(a->notice, "%d games available", a->total);
    }
}
bool activate(App *a, int n) {
    if (n < 0 || n >= a->total) {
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
            }
            if (!i->entry) {
                report(a, i, "Loading " LIBRARY " failed: %.140s", SDL_GetError());
                return false;
            }
        }
        static const LcHost host = {LC_API, sizeof(LcHost), available, sizeof(LcScene)};
        const LcGame *g = i->entry(&host);
        if (!g || g->api != LC_API || g->size != sizeof *g || !g->id || strcmp(g->id, i->id) || !g->draw ||
            !g->step || g->state_size > 32u * 1024 * 1024 || !g->badge || !g->description) {
            report(a, i, "Incompatible game interface");
            return false;
        }
        i->game = g;
        SET(i->badge, "%s", g->badge);
        SET(i->description, "%s", g->description);
    }
    a->current = n;
    return true;
}
