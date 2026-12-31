#include "asset_file.h"
#include "studio.h"
#include "catalog_names.h"
#include <ctype.h>
#include <float.h>

static const char *humanoid = "assets/characters/humanoid.glb";
static bool exists(const char *path) {
    SDL_PathInfo stat;
    return SDL_GetPathInfo(LC_FILE(path), &stat);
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
// Optional browser cache. Never use this for validation or for loading the selected mesh.
static const fw_part_colliders_t *indexed(Studio *s, const char *path, unsigned *count) {
    char file[720];
    SET(file, "%s.parts", path);
    SDL_PathInfo source, index;
    if (!SDL_GetPathInfo(LC_FILE(file), &index) || !SDL_GetPathInfo(LC_FILE(path), &source) ||
        source.modify_time > index.modify_time || index.size > 4u << 20) {
        return NULL;
    }
    FILE *f = fopen(LC_FILE(file), "rb");
    if (!f) {
        return NULL;
    }
    char row[512];
    unsigned long long bytes;
    unsigned n;
    fw_part_colliders_t *entries = NULL;
    if (!fgets(row, sizeof row, f) || sscanf(row, "lc-parts-1 %llu %u", &bytes, &n) != 2 ||
        bytes != source.size || n == 0 || n > 16384) {
        goto done;
    }
    entries = fw_alloc_push_struct_array(s->scratch, fw_part_colliders_t, n);
    if (!entries) {
        goto done;
    }
    for (unsigned k = 0; k < n; k++) {
        fw_part_colliders_t *p = entries + k;
        if (!fgets(row, sizeof row, f) ||
            sscanf(row, "%63[^\t]\t%f %f %f %f %f %f", p->name, &p->min.x, &p->min.y, &p->min.z, &p->max.x,
                   &p->max.y, &p->max.z) != 7 ||
            !isfinite(p->max.x - p->min.x) || !isfinite(p->max.y - p->min.y) ||
            !isfinite(p->max.z - p->min.z) || p->min.x > p->max.x || p->min.y > p->max.y ||
            p->min.z > p->max.z) {
            entries = NULL;
            goto done;
        }
    }
    *count = n;
done:
    fclose(f);
    return entries;
}
static void props(Studio *s, const char *path, const char *owner) {
    fw_alloc_reset(s->scratch);
    unsigned count = 0;
    const fw_part_colliders_t *data = indexed(s, path, &count);
    if (!data) {
        fw_alloc_reset(s->scratch);
        size_t n;
        void *bytes = lc_read(path, &n);
        if (!bytes || fw_part_decode_colliders(bytes, n, s->scratch, &data, &count)) {
            fprintf(stderr, "Model Studio could not decode %s\n", path);
            free(bytes);
            return;
        }
        free(bytes);
    }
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
static bool add_motion(Studio *s, const char *owner, const char *key, const char *path) {
    StudioMotion *next = realloc(s->clips, sizeof(*next) * (s->localCount + 1));
    if (!next) {
        return false;
    }
    s->clips = next;
    StudioMotion *c = next + s->localCount++;
    *c = (StudioMotion){0};
    SET(c->name, "%s", key);
    SET(c->target, "%s", key);
    SET(c->path, "%s", path);
    SET(c->owner, "%s", owner);
    return true;
}
static void files(Studio *s, const char *dir, const char *owner, const char *pattern, ModelKind kind) {
    if (!exists(dir)) {
        return;
    }
    int count = 0;
    char **list = SDL_GlobDirectory(LC_FILE(dir), pattern, 0, &count);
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
            if (!add_motion(s, owner, key, path)) {
                break;
            }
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
static int by_name(const void *left, const void *right) {
    const StudioMotion *a = left, *b = right;
    int n = strcmp(a->name, b->name);
    return n ? n : strcmp(a->owner, b->owner);
}
static int by_target(const void *left, const void *right) {
    const StudioMotion *a = left, *b = right;
    int order = strcmp(a->target, b->target);
    if (order) {
        return order;
    }
    // A literal name has priority over a generated one.
    int generated = !!strcmp(a->target, a->name) - !!strcmp(b->target, b->name);
    return generated ? generated : by_name(left, right);
}
static void qualify(StudioMotion *c) {
    if (strlen(c->owner) + strlen(c->name) + 2 < sizeof c->target) {
        SET(c->target, "%s__%s", c->owner, c->name);
        return;
    }
    // Include the complete owner and clip in the suffix even when the readable prefix is shortened.
    unsigned h = 2166136261u;
    for (const char *p = c->owner; *p; ++p) {
        h = (h ^ (unsigned char)*p) * 16777619u;
    }
    h *= 16777619u;
    for (const char *p = c->name; *p; ++p) {
        h = (h ^ (unsigned char)*p) * 16777619u;
    }
    SET(c->target, "%.21s__%.31s_%08x", c->owner, c->name, h);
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
    for (int f = HAT; f >= HAIR; --f) {
        for (int i = 1; i < limits[f]; i++) {
            char label[64];
            option_label(f, i, label);
            if (f == HAIR) {
                SET(label, "Hair %02d", i);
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
    char **paths = SDL_GlobDirectory(LC_FILE("assets/characters/faces"), "*.png", 0, &n);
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
    // A loose development file and its baked counterpart share one row.
    for (int i = 0; humanoid_clip_at(i); ++i) {
        const char *name = humanoid_clip_at(i)->name;
        char path[640];
        SET(path, "assets/animations/%s.clip", name);
        if (!exists(path) && !add_motion(s, "licornus", name, path)) {
            return false;
        }
    }
    for (int i = 0; i <= a->total; i++) {
        const Item *game = &a->items[i == a->total ? STUDIO_SLOT : i];
        if (!*game->id) {
            continue;
        }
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
            bool duplicate = !strcmp(list[i], a->items[STUDIO_SLOT].id);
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
        qsort(s->clips, s->localCount, sizeof *s->clips, by_name);
        for (int start = 0; start < s->localCount;) {
            int end = start + 1;
            while (end < s->localCount && !strcmp(s->clips[start].name, s->clips[end].name)) {
                ++end;
            }
            if (end > start + 1) {
                for (int i = start; i < end; i++) {
                    StudioMotion *c = s->clips + i;
                    if (strcmp(c->owner, "licornus")) {
                        qualify(c);
                    }
                }
            }
            start = end;
        }
        // Handle an existing literal such as owner__clip and even coincident suffixes.
        // This reserved format is longer than a loose clip and cannot start with a game ID.
        qsort(s->clips, s->localCount, sizeof *s->clips, by_target);
        for (int i = s->localCount - 1; i > 0; --i) {
            StudioMotion *c = s->clips + i;
            if (!strcmp(c->target, c[-1].target)) {
                SET(c->target, "--%08x_%-39.39s_%.12s", (unsigned)i,
                    "licornus_duplicate_animation_export_clip", c->name);
            }
        }
        qsort(s->clips, s->localCount, sizeof(*s->clips), compare);
    }
    accessories(s);
    expressions(s);
    return s->partStart > 0;
}
