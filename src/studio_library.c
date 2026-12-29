#include "studio.h"
#include "catalog_names.h"
#include <ctype.h>
#include <float.h>

static const char *humanoid = "assets/characters/humanoid.glb";
static bool exists(const char *path) {
    SDL_PathInfo stat;
    return SDL_GetPathInfo(path, &stat);
}
static bool id(const char *name, size_t max) {
    return *name && strlen(name) < max &&
           strspn(name, "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-") == strlen(name);
}
static StudioModel *model(Studio *s, ModelKind kind, const char *path, const char *name,
                          const char *owner) {
    StudioModel *items = realloc(s->models, sizeof(*items) * (s->modelsCount + 1));
    if (!items) {
        return NULL;
    }
    s->models = items;
    StudioModel *m = &items[s->modelsCount++];
    *m = (StudioModel){.kind = kind,
                       .outfit = -1,
                       .min = {FLT_MAX, FLT_MAX, FLT_MAX},
                       .max = {-FLT_MAX, -FLT_MAX, -FLT_MAX}};
    SET(m->path, "%s", path);
    SET(m->name, "%s", name);
    SET(m->owner, "%s", owner);
    return m;
}
static void props(Studio *s, const char *path, const char *owner) {
    size_t n;
    void *bytes = lc_read(path, &n);
    const fw_part_colliders_t *data = NULL;
    unsigned count = 0;
    fw_alloc_reset(s->scratch);
    if (!bytes || fw_part_decode_colliders(bytes, n, s->scratch, &data, &count)) {
        fprintf(stderr, "Model Studio could not decode %s\n", path);
        free(bytes);
        return;
    }
    free(bytes);
    // A prop may use several GLB nodes for different materials (bike0, bike1, ...).
    int first = s->modelsCount;
    for (unsigned k = 0; k < count; k++) {
        const fw_part_colliders_t *p = data + k;
        char group[64];
        SET(group, "%s", p->name);
        size_t size = strlen(group);
        while (size > 1 && isdigit((unsigned char)group[size - 1])) {
            group[--size] = 0;
        }
        StudioModel *m = NULL;
        for (int i = first; i < s->modelsCount; i++) {
            if (!strcmp(s->models[i].name, group)) {
                m = s->models + i;
            }
        }
        if (!m) {
            m = model(s, ST_PROP, path, group, owner);
        }
        if (!m) {
            continue;
        }
        void *parts = realloc(m->parts, (m->count + 1) * sizeof *m->parts);
        if (!parts) {
            continue;
        }
        m->parts = parts;
        SET(m->parts[m->count], "%s", p->name);
        m->count++;
        m->min = fw_vec3(fminf(m->min.x, p->min.x), fminf(m->min.y, p->min.y), fminf(m->min.z, p->min.z));
        m->max = fw_vec3(fmaxf(m->max.x, p->max.x), fmaxf(m->max.y, p->max.y), fmaxf(m->max.z, p->max.z));
    }
}
static void files(Studio *s, const char *dir, const char *owner, const char *pattern, ModelKind kind) {
    if (!exists(dir)) {
        return;
    }
    int count = 0;
    char **list = SDL_GlobDirectory(dir, pattern, 0, &count);
    for (int k = 0; list && k < count; k++) {
        char path[640], key[80];
        SET(path, "%s/%s", dir, list[k]);
        SET(key, "%s", list[k]);
        char *dot = strrchr(key, '.');
        if (!dot) {
            continue;
        }
        *dot = 0;
        if (!id(key, 48)) {
            continue;
        }
        if (!strcmp(pattern, "*.clip")) {
            StudioMotion *next = realloc(s->clips, sizeof(*next) * (s->localCount + 1));
            if (!next) {
                break;
            }
            s->clips = next;
            StudioMotion *c = next + s->localCount++;
            *c = (StudioMotion){0};
            SET(c->name, "%s", key);
            SET(c->target, "%s", key);
            SET(c->path, "%s", path);
            SET(c->owner, "%s", owner);
        } else if (kind == ST_BASE) {
            if (strcmp(path, humanoid)) {
                model(s, ST_BASE, path, key, owner);
            }
        } else {
            props(s, path, owner);
        }
    }
    SDL_free(list);
}
static void library(Studio *s, const char *dir, const char *owner) {
    char sub[640];
    SET(sub, "%s/animations", dir);
    files(s, sub, owner, "*.clip", ST_BASE);
    SET(sub, "%s/characters", dir);
    files(s, sub, owner, "*.glb", ST_BASE);
    files(s, dir, owner, "*.glb", ST_PROP);
}
static int priority(const StudioMotion *c) {
    if (strcmp(c->owner, "licornus")) {
        return 3;
    }
    if (!strcmp(c->name, "idle")) {
        return 0;
    }
    if (!strcmp(c->name, "walk")) {
        return 1;
    }
    if (!strcmp(c->name, "run")) {
        return 2;
    }
    return 4;
}
static int compare(const void *a, const void *b) {
    const StudioMotion *x = a, *y = b;
    int n = priority(x) - priority(y);
    if (n) {
        return n;
    }
    n = strcmp(x->owner, y->owner);
    return n ? n : strcmp(x->name, y->name);
}
static void accessories(Studio *s) {
    s->partStart = s->modelsCount;
    const char *hat[] = {"Default", "Knight helm", "Cap", "Full helmet", "No headwear"};
    for (int f = HAT; f >= HAIR; --f) {
        for (int i = 1; i < limits[f]; i++) {
            char label[64];
            if (f == HAIR) {
                SET(label, "Hair %02d", i);
            } else {
                SET(label, "%s", f == HAT ? hat[i] : facial_names[f == BEARD ? Beards[i] : Mustaches[i]]);
            }
            StudioModel *m = model(s, ST_OUTFIT, humanoid, label, "licornus");
            if (m) {
                m->field = f;
                m->part = i;
            }
        }
    }
}
static int compare_expression(const void *lhs, const void *rhs) {
    const StudioModel *a = lhs, *b = rhs;
    const char *first[] = {"normal", "smile", "closed-smile", "focused", "smug", "scared", "hurt", "sad"};
    for (unsigned i = 0; i < ARRAY(first); i++) {
        int n = (!strcmp(b->name, first[i])) - (!strcmp(a->name, first[i]));
        if (n) {
            return n;
        }
    }
    return strcmp(a->name, b->name);
}
static void expressions(Studio *s) {
    s->faceStart = s->modelsCount;
    int n = 0;
    char **paths = SDL_GlobDirectory("assets/characters/faces", "*.png", 0, &n);
    for (int i = 0; paths && i < n; i++) {
        char *dot = strrchr(paths[i], '.');
        if (!dot) {
            continue;
        }
        *dot = 0;
        if (paths[i][0] < 'a' || paths[i][0] > 'z' || !id(paths[i], 32)) {
            continue;
        }
        StudioModel *m = model(s, ST_OUTFIT, humanoid, paths[i], "Expression");
        if (m) {
            m->expression = true;
        }
    }
    SDL_free(paths);
    if (s->modelsCount > s->faceStart) {
        qsort(s->models + s->faceStart, s->modelsCount - s->faceStart, sizeof(*s->models),
              compare_expression);
    }
}
bool studio_discover(App *a) {
    Studio *s = a->studio;
    const char *override = getenv("LICORNUS_EXPORT_DIR");
    const char *folder = exists("../../../include/licornus/game.h") ? "../../../exports" : "exports";
    if (override && *override) {
        folder = override;
    }
    if (strlen(folder) >= sizeof s->folder) {
        return false;
    }
    SET(s->folder, "%s", folder);
    model(s, ST_BASE, humanoid, "Humanoid", "licornus");
    model(s, ST_OUTFIT, humanoid, "My character", "licornus");
    for (int k = 0; k < limits[OUTFIT]; k++) {
        StudioModel *m = model(s, ST_OUTFIT, humanoid, styles[k], "licornus");
        if (m) {
            m->outfit = k;
        }
    }
    library(s, "assets", "licornus");
    for (int i = 0; i < a->total; i++) {
        const Item *game = &a->items[i];
        char dir[640];
        SET(dir, "%s/assets", game->dir);
        library(s, dir, game->id);
    }
    // Development builds can inspect sibling packages without executing their native code.
    if (exists("../.licornus-build")) {
        int count = 0;
        char **list = SDL_GlobDirectory("../packages", "*", 0, &count);
        for (int i = 0; list && i < count; i++) {
            if (!id(list[i], 44)) {
                continue;
            }
            bool duplicate = false;
            for (int j = 0; j < a->total; j++) {
                if (!strcmp(list[i], a->items[j].id)) {
                    duplicate = true;
                }
            }
            if (duplicate) {
                continue;
            }
            char dir[640];
            SET(dir, "../packages/%s/assets", list[i]);
            library(s, dir, list[i]);
        }
        SDL_free(list);
    }
    if (s->localCount > 1) {
        qsort(s->clips, s->localCount, sizeof(*s->clips), compare);
    }
    for (int i = 0; i < s->localCount; i++) {
        StudioMotion *c = s->clips + i;
        if (!strcmp(c->owner, "licornus")) {
            continue;
        }
        for (int k = 0; k < s->localCount; k++) {
            if (k != i && !strcmp(c->name, s->clips[k].name)) {
                SET(c->target, "%.30s__%.31s", c->owner, c->name);
                break;
            }
        }
    }
    accessories(s);
    expressions(s);
    return s->partStart > 0;
}
