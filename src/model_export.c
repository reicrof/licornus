#include "asset_file.h"
#include "model_export.h"
#include <fieldwork/json_view.h>
#include <SDL3/SDL.h>
#include <math.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>

typedef struct {
    fw_json_view_t json;
    const unsigned char *bin;
    unsigned len;
    int views, accessors, animations, nodes, byteLength;
} Glb;

static uint32_t word(const unsigned char *ptr) {
    uint32_t value;
    memcpy(&value, ptr, 4);
    return value;
}
static int elements(const fw_json_view_t *j, int arr) {
    if (arr < 0 || j->tokens[arr].kind != FW_JSON_ARRAY) {
        return -1;
    }
    int count = 0;
    for (int t = arr + 1; t < j->tokens[arr].next; t = j->tokens[t].next) {
        count++;
    }
    return count;
}
static bool read_glb(Glb *g, const unsigned char *data, size_t n, fw_alloc_t *arena) {
    if (!data || n < 28 || memcmp(data, "glTF", 4) || word(data + 4) != 2 || word(data + 8) != n ||
        memcmp(data + 16, "JSON", 4)) {
        return false;
    }
    unsigned len = word(data + 12);
    if (len > n - 28 || len % 4 || memcmp(data + 24 + len, "BIN\0", 4) ||
        word(data + 20 + len) != n - 28 - len) {
        return false;
    }
    fw_json_view_t *j = &g->json;
    if (!fw_json_view(j, (const char *)data + 20, len, arena) || j->tokens[0].kind != FW_JSON_OBJECT) {
        return false;
    }
    g->bin = data + 28 + len;
    g->len = n - 28 - len;
    g->views = fw_json_field(j, 0, "bufferViews");
    g->accessors = fw_json_field(j, 0, "accessors");
    g->animations = fw_json_field(j, 0, "animations");
    g->nodes = fw_json_field(j, 0, "nodes");
    int buffers = fw_json_field(j, 0, "buffers");
    if (elements(j, buffers) != 1 || elements(j, g->views) < 1 || elements(j, g->accessors) < 1 ||
        elements(j, g->nodes) < 1) {
        return false;
    }
    g->byteLength = fw_json_field(j, buffers + 1, "byteLength");
    return g->byteLength >= 0 && j->tokens[g->byteLength].kind == FW_JSON_LITERAL &&
           (g->animations < 0 || elements(j, g->animations) >= 0);
}
static bool same_field(const Glb *a, const Glb *b, const char *key) {
    int i = fw_json_field(&a->json, 0, key), j = fw_json_field(&b->json, 0, key);
    if (i < 0 || j < 0) {
        return i == j;
    }
    fw_json_token_t x = a->json.tokens[i], y = b->json.tokens[j];
    return x.end - x.begin == y.end - y.begin &&
           !memcmp(a->json.text + x.begin, b->json.text + y.begin, x.end - x.begin);
}
static bool list_names(ModelFile *f, const Glb *g) {
    f->count = 0;
    const fw_json_view_t *j = &g->json;
    if (g->animations < 0) {
        return true;
    }
    for (int k = g->animations + 1; k < j->tokens[g->animations].next; k = j->tokens[k].next) {
        if (f->count >= 128) {
            return false;
        }
        char *name = f->names[f->count];
        int token = fw_json_field(j, k, "name");
        if (token < 0) {
            snprintf(name, 64, "Clip%d", f->count);
        } else if (!fw_json_string(j, token, name, 64)) {
            return false;
        }
        f->count++;
    }
    return true;
}
bool model_contains(const ModelFile *f, const char *name) {
    for (int i = 0; i < f->count; i++) {
        if (!strcmp(name, f->names[i])) {
            return true;
        }
    }
    return false;
}
void model_close(ModelFile *f) {
    free(f->bytes);
    *f = (ModelFile){0};
}
bool model_open(ModelFile *f, const char *source, const char *folder, char *msg, size_t size) {
    model_close(f);
    const char *name = strrchr(source, '/');
    name = name ? name + 1 : source;
    if (strlen(source) >= sizeof f->source || strlen(folder) >= sizeof f->folder ||
        snprintf(f->path, sizeof f->path, "%s/%s", folder, name) >= (int)sizeof f->path) {
        snprintf(msg, size, "Export path is too long");
        return false;
    }
    strcpy(f->source, source);
    strcpy(f->folder, folder);
    fw_alloc_t *temp = fw_alloc_create("studio file", 128u << 20, 0);
    Glb base, out;
    unsigned char *saved = NULL;
    f->bytes = lc_read(source, &f->length);
    const char *err = "Unreadable base model";
    if (!read_glb(&base, f->bytes, f->length, temp) || !list_names(f, &base)) {
        goto done;
    }
    int original = f->count;
    SDL_PathInfo info;
    if (SDL_GetPathInfo(f->path, &info)) {
        size_t n;
        saved = lc_read(f->path, &n);
        err = "Export differs from base. Move it aside before saving.";
        if (!read_glb(&out, saved, n, temp) || out.len < base.len || memcmp(out.bin, base.bin, base.len) ||
            !same_field(&base, &out, "nodes") || !same_field(&base, &out, "skins") ||
            !same_field(&base, &out, "meshes") || !same_field(&base, &out, "materials") ||
            elements(&out.json, out.animations) <= original) {
            goto done;
        }
        int k = out.animations + 1;
        for (int i = 0; i < original; i++) {
            k = out.json.tokens[k].next;
        }
        int extras = fw_json_field(&out.json, k, "extras");
        if (extras < 0 || fw_json_field(&out.json, extras, "licornusSource") < 0) {
            goto done;
        }
        fw_alloc_t *assets = fw_alloc_create("studio verify", 128u << 20, 0);
        const fw_rig_t *rig = NULL;
        bool valid = !fw_rig_decode(saved, n, assets, temp, &rig);
        fw_alloc_release(assets);
        if (!valid || !list_names(f, &out)) {
            goto done;
        }
        free(f->bytes);
        f->bytes = saved;
        saved = NULL;
        f->length = n;
        f->existing = true;
    }
    err = NULL;
    f->writable = true;
done:
    if (err) {
        snprintf(msg, size, "%s", err);
    }
    free(saved);
    fw_alloc_release(temp);
    return err == NULL;
}

// Edit four JSON spans only. Existing mesh data, metadata and animations
// survive byte for byte. Each track reuses the same time accessor.
typedef struct {
    char *str;
    size_t used, cap;
    bool failed;
} Text;
static void add(Text *b, const char *fmt, ...) {
    if (b->failed) {
        return;
    }
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(b->str + b->used, b->cap - b->used, fmt, ap);
    va_end(ap);
    if (n < 0 || (size_t)n >= b->cap - b->used) {
        b->failed = true;
    } else {
        b->used += n;
    }
}
typedef struct {
    int at, after;
    Text text;
} Patch;
static void insert(Patch *p, fw_json_view_t *j, int t, fw_alloc_t *arena) {
    p->at = p->after = j->tokens[t].end - 1;
    p->text = (Text){.str = fw_alloc_push_uninit(arena, 131072), .cap = 131072};
}
static int node(const Glb *g, const char *name) {
    const fw_json_view_t *j = &g->json;
    int found = -1, k = 0;
    for (int t = g->nodes + 1; t < j->tokens[g->nodes].next; t = j->tokens[t].next, k++) {
        char id[96];
        if (fw_json_string(j, fw_json_field(j, t, "name"), id, sizeof id) && !strcmp(id, name)) {
            if (found >= 0) {
                return -1;
            }
            found = k;
        }
    }
    return found;
}
static unsigned char *append_clip(Glb *g, const Clip *c, const char *name, fw_alloc_t *arena,
                                  size_t *size) {
    fw_json_view_t *j = &g->json;
    int view = elements(j, g->views), acc = elements(j, g->accessors);
    unsigned frames = c->frames > 1 ? c->frames : 2;
    unsigned offset = (g->len + 3) & ~3u;
    unsigned components = 1;
    for (unsigned k = 0; k < c->count; k++) {
        components += c->tracks[k].translation ? 3 : 4;
    }
    unsigned binLen = offset + 4 * frames * components;
    Patch change[4];
    insert(&change[0], j, g->views, arena);
    insert(&change[1], j, g->accessors, arena);
    insert(&change[2], j, g->animations < 0 ? 0 : g->animations, arena);
    insert(&change[3], j, g->byteLength, arena);
    change[3].at = j->tokens[g->byteLength].begin;
    change[3].after = j->tokens[g->byteLength].end;
    add(&change[3].text, "%u", binLen);
    Text *v = &change[0].text, *a = &change[1].text, *anim = &change[2].text;
    if (g->animations < 0) {
        add(anim, ",\"animations\":[");
    } else if (elements(j, g->animations)) {
        add(anim, ",");
    }
    add(anim,
        "{\"name\":\"%s\",\"extras\":{\"licornusSource\":\"%s\",\"licornusFrames\":%u},\"samplers\":[",
        name, c->owner, c->frames);
    add(v, ",{\"buffer\":0,\"byteOffset\":%u,\"byteLength\":%u}", offset, 4 * frames);
    add(a,
        ",{\"bufferView\":%d,\"componentType\":5126,\"count\":%u,\"type\":\"SCALAR\",\"min\":[0],\"max\":[%"
        ".9g]}",
        view, frames, c->duration);
    unsigned trackOffset = offset + 4 * frames;
    for (unsigned k = 0; k < c->count; k++) {
        unsigned width = c->tracks[k].translation ? 3 : 4;
        add(v, ",{\"buffer\":0,\"byteOffset\":%u,\"byteLength\":%u}", trackOffset, 4 * width * frames);
        add(a, ",{\"bufferView\":%u,\"componentType\":5126,\"count\":%u,\"type\":\"VEC%u\"}", view + 1 + k,
            frames, width);
        trackOffset += 4 * width * frames;
        add(anim, "%s{\"input\":%d,\"output\":%u,\"interpolation\":\"LINEAR\"}", k ? "," : "", acc,
            acc + 1 + k);
    }
    add(anim, "],\"channels\":[");
    for (unsigned k = 0; k < c->count; k++) {
        int target = node(g, c->tracks[k].name);
        if (target < 0) {
            return NULL;
        }
        add(anim, "%s{\"sampler\":%u,\"target\":{\"node\":%d,\"path\":\"%s\"}}", k ? "," : "", k,
            target, c->tracks[k].translation ? "translation" : "rotation");
    }
    add(anim, "]}%s", g->animations < 0 ? "]" : "");
    size_t len = j->tokens[0].end;
    for (int k = 0; k < 4; k++) {
        if (change[k].text.failed) {
            return NULL;
        }
        len += change[k].text.used - (change[k].after - change[k].at);
        for (int z = k; z > 0 && change[z].at < change[z - 1].at; z--) {
            Patch t = change[z];
            change[z] = change[z - 1];
            change[z - 1] = t;
        }
    }
    len = (len + 3) & ~(size_t)3;
    *size = 28 + len + binLen;
    unsigned char *out = calloc(1, *size);
    if (!out) {
        return NULL;
    }
    uint32_t head[] = {0x46546c67, 2, *size, len, 0x4e4f534a};
    memcpy(out, head, 20);
    unsigned char *p = out + 20;
    int old = 0;
    for (int k = 0; k < 4; k++) {
        Patch t = change[k];
        if (t.at < old) {
            free(out);
            return NULL;
        }
        memcpy(p, j->text + old, t.at - old);
        p += t.at - old;
        memcpy(p, t.text.str, t.text.used);
        p += t.text.used;
        old = t.after;
    }
    memcpy(p, j->text + old, j->tokens[0].end - old);
    p += j->tokens[0].end - old;
    memset(p, ' ', out + 20 + len - p);
    uint32_t chunk[] = {binLen, 0x004e4942};
    memcpy(out + 20 + len, chunk, 8);
    unsigned char *bin = out + 28 + len;
    memcpy(bin, g->bin, g->len);
    float *key = (float *)(bin + offset);
    for (unsigned i = 0; i < frames; i++) {
        *key++ = c->duration * ((float)i / (frames - 1));
    }
    for (unsigned k = 0; k < c->count; k++) {
        for (unsigned i = 0; i < frames; i++) {
            const float *q = c->tracks[k].q[c->frames == 1 ? 0 : i];
            bool translation = c->tracks[k].translation;
            float mag = translation ? 1 : sqrtf(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
            for (int b = 0; b < (translation ? 3 : 4); b++) {
                *key++ = q[b] / mag;
            }
        }
    }
    return out;
}
static bool unchanged(const ModelFile *f) {
    SDL_PathInfo info;
    if (!f->existing && SDL_GetPathInfo(f->path, &info)) {
        return false;
    }
    size_t n;
    void *before = lc_read(f->existing ? f->path : f->source, &n);
    bool same = before && n == f->length && !memcmp(before, f->bytes, n);
    free(before);
    return same;
}
static bool clean_name(const char *s) {
    return s && *s && strlen(s) < 64 &&
           strspn(s, "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz_0123456789-") == strlen(s);
}
bool model_merge(ModelFile *f, const Clip *c, const char *name, char *msg, size_t size) {
    if (!f->writable || !c || !c->tracks || !clean_name(name) || !clean_name(c->owner) ||
        model_contains(f, name) || f->count >= 128) {
        snprintf(msg, size, "Cannot add this clip to the selected model");
        return false;
    }
    fw_alloc_t *temp = fw_alloc_create("merge scratch", 256u << 20, 0),
               *assets = fw_alloc_create("merge rig", 128u << 20, 0);
    const fw_rig_t *rig = NULL;
    Glb in;
    unsigned char *out = NULL;
    size_t n = 0;
    char tmp[1100] = {0};
    bool ok = false;
    const char *err = "Invalid input model";
    if (!read_glb(&in, f->bytes, f->length, temp) ||
        fw_rig_decode(f->bytes, f->length, assets, temp, &rig)) {
        goto done;
    }
    if (!clip_validate(c, rig, msg, size)) {
        err = NULL;
        goto done;
    }
    out = append_clip(&in, c, name, temp, &n);
    err = "Unable to resolve track or write animation";
    if (!out) {
        goto done;
    }
    fw_alloc_reset(temp);
    fw_alloc_reset(assets);
    err = "Fieldwork rejected merged animation data";
    if (fw_rig_decode(out, n, assets, temp, &rig) || !fw_rig_clip(rig, name) ||
        fw_rig_clip_count(rig) != (unsigned)f->count + 1) {
        goto done;
    }
    err = "Export changed on disk. Reopen Model Studio.";
    if (!unchanged(f)) {
        goto done;
    }
    err = "Cannot create export folder";
    if (!SDL_CreateDirectory(f->folder)) {
        goto done;
    }
    snprintf(tmp, sizeof tmp, "%s.%llu.tmp", f->path, (unsigned long long)SDL_GetPerformanceCounter());
    err = "Save failed. Check export folder permissions.";
    if (!SDL_SaveFile(tmp, out, n)) {
        goto done;
    }
    if (!unchanged(f) || !SDL_RenamePath(tmp, f->path)) {
        goto done;
    }
    tmp[0] = 0;
    free(f->bytes);
    f->bytes = out;
    out = NULL;
    f->length = n;
    f->existing = true;
    strcpy(f->names[f->count++], name);
    snprintf(msg, size, "Saved %s   /   %d embedded", name, f->count);
    ok = true;
    err = NULL;
done:
    if (*tmp) {
        SDL_RemovePath(tmp);
    }
    if (err) {
        snprintf(msg, size, "%s", err);
    }
    free(out);
    fw_alloc_release(temp);
    fw_alloc_release(assets);
    return ok;
}

// Read only the dense, uniformly timed float channels emitted by append_clip.
// Keep their original keys (including single-key hand poses) for the shared
// sampler. The final GLB viewer uses Fieldwork's normal resampled animations.
static struct {
    unsigned char *bytes;
    size_t size;
    Clip clips[128];
    int count;
} humanoid;

void humanoid_close(void) {
    for (int i = 0; i < humanoid.count; ++i) {
        free(humanoid.clips[i].tracks);
    }
    free(humanoid.bytes);
    memset(&humanoid, 0, sizeof humanoid);
}
const void *humanoid_template(size_t *size) {
    *size = humanoid.size;
    return humanoid.bytes;
}
const Clip *humanoid_clip_at(int index) {
    return index >= 0 && index < humanoid.count ? &humanoid.clips[index] : NULL;
}
const Clip *humanoid_clip(const char *name) {
    for (int i = 0; i < humanoid.count; ++i) {
        if (!strcmp(humanoid.clips[i].name, name)) {
            return &humanoid.clips[i];
        }
    }
    return NULL;
}
bool humanoid_load_clip(Clip *out, const char *name, const char *loose) {
    if (loose && SDL_GetPathInfo(LC_FILE(loose), NULL)) {
        return clip_load(out, "licornus", name, loose);
    }
    const Clip *clip = humanoid_clip(name);
    if (!clip) {
        fprintf(stderr, "licornus / %s / humanoid: missing baked clip\n", name);
        return false;
    }
    // Owned by the caller, like clip_load. Bindings may outlive a catalog refresh.
    *out = *clip;
    size_t bytes = clip->count * sizeof(Track);
    out->tracks = malloc(bytes);
    if (!out->tracks) {
        return false;
    }
    memcpy(out->tracks, clip->tracks, bytes);
    return true;
}

static int integer(const fw_json_view_t *j, int obj, const char *key) {
    int t = fw_json_field(j, obj, key);
    if (t < 0 || j->tokens[t].kind != FW_JSON_LITERAL) {
        return -1;
    }
    char *end;
    long n = strtol(j->text + j->tokens[t].begin, &end, 10);
    return n >= 0 && n <= INT_MAX && end == j->text + j->tokens[t].end ? (int)n : -1;
}
static int element(const fw_json_view_t *j, int list, int index) {
    if (list < 0 || index < 0 || j->tokens[list].kind != FW_JSON_ARRAY) {
        return -1;
    }
    for (int i = list + 1; i < j->tokens[list].next; i = j->tokens[i].next) {
        if (!index--) {
            return i;
        }
    }
    return -1;
}
static const unsigned char *keys(const Glb *g, int index, unsigned frames, unsigned width) {
    const fw_json_view_t *j = &g->json;
    int a = element(j, g->accessors, index);
    if (a < 0 || integer(j, a, "componentType") != 5126 || integer(j, a, "count") != (int)frames ||
        fw_json_field(j, a, "byteOffset") >= 0) {
        return NULL;
    }
    char type[8];
    if (!fw_json_string(j, fw_json_field(j, a, "type"), type, sizeof type) ||
        strcmp(type, width == 1   ? "SCALAR"
                     : width == 3 ? "VEC3"
                                  : "VEC4")) {
        return NULL;
    }
    int v = element(j, g->views, integer(j, a, "bufferView"));
    if (v < 0 || integer(j, v, "buffer") != 0 || fw_json_field(j, v, "byteStride") >= 0) {
        return NULL;
    }
    int at = integer(j, v, "byteOffset"), bytes = integer(j, v, "byteLength");
    return at >= 0 && (unsigned)at <= g->len && bytes == (int)(frames * width * sizeof(float)) &&
                   (unsigned)bytes <= g->len - at
               ? g->bin + at
               : NULL;
}
static bool read_animation(const Glb *g, int anim, const fw_rig_t *rig, Clip *c) {
    const fw_json_view_t *j = &g->json;
    int extra = fw_json_field(j, anim, "extras"), samplers = fw_json_field(j, anim, "samplers");
    int channels = fw_json_field(j, anim, "channels"), count = elements(j, channels);
    if (extra < 0 || count < 1 || count > JOINTS || elements(j, samplers) != count ||
        !fw_json_string(j, fw_json_field(j, anim, "name"), c->name, sizeof c->name) ||
        !clean_name(c->name) || humanoid_clip(c->name)) {
        return false;
    }
    strcpy(c->owner, "licornus");
    c->frames = integer(j, extra, "licornusFrames");
    if (!c->frames || c->frames > SAMPLES) {
        return false;
    }
    unsigned n = c->frames == 1 ? 2 : c->frames;
    int input = integer(j, samplers + 1, "input");
    const unsigned char *times = keys(g, input, n, 1);
    if (!times) {
        return false;
    }
    memcpy(&c->duration, times + (n - 1) * sizeof(float), sizeof(float));
    if (!(c->duration > 0) || !isfinite(c->duration)) {
        return false;
    }
    for (unsigned k = 0; k < n; ++k) {
        float seconds;
        memcpy(&seconds, times + k * sizeof(float), sizeof seconds);
        if (!isfinite(seconds) || fabsf(seconds - c->duration * ((float)k / (n - 1))) > .00001f) {
            return false;
        }
    }
    c->tracks = calloc(count, sizeof *c->tracks);
    if (!c->tracks) {
        return false;
    }
    int sampler = samplers + 1;
    for (int t = channels + 1; t < j->tokens[channels].next; t = j->tokens[t].next) {
        Track *track = &c->tracks[c->count];
        int target = fw_json_field(j, t, "target");
        if (target < 0 || integer(j, t, "sampler") != (int)c->count ||
            integer(j, sampler, "input") != input) {
            return false;
        }
        int node = element(j, g->nodes, integer(j, target, "node"));
        char path[16];
        if (node < 0 || !fw_json_string(j, fw_json_field(j, target, "path"), path, sizeof path) ||
            !fw_json_string(j, fw_json_field(j, node, "name"), track->name, sizeof track->name)) {
            return false;
        }
        int joint = fw_rig_joint(rig, track->name);
        track->translation = !strcmp(path, "translation");
        if (joint < 0 || (!track->translation && strcmp(path, "rotation"))) {
            return false;
        }
        int parent = fw_rig_parent(rig, joint);
        snprintf(track->parent, sizeof track->parent, "%s",
                 parent < 0 ? "-" : fw_rig_joint_name(rig, parent));
        unsigned width = track->translation ? 3 : 4;
        const unsigned char *values = keys(g, integer(j, sampler, "output"), n, width);
        if (!values) {
            return false;
        }
        for (unsigned k = 0; k < c->frames; ++k) {
            float *q = track->q[k];
            memcpy(q, values + k * width * sizeof(float), width * sizeof(float));
            float norm = 0;
            for (unsigned b = 0; b < width; ++b) {
                if (!isfinite(q[b])) {
                    return false;
                }
                norm += q[b] * q[b];
            }
            if (!track->translation && fabsf(norm - 1) > .01f) {
                return false;
            }
        }
        c->count++;
        sampler = j->tokens[sampler].next;
    }
    return true;
}

bool humanoid_open(const char *path) {
    humanoid_close();
    humanoid.bytes = lc_read(path, &humanoid.size);
    fw_alloc_t *temp = fw_alloc_create("humanoid tracks", 128u << 20, 0);
    Glb g;
    bool ok = read_glb(&g, humanoid.bytes, humanoid.size, temp);
    if (ok && g.animations >= 0) {
        // Decode a neutral template once. Partial and game-owned clips must start
        // on the bind pose, never on frame zero of the first shared animation.
        fw_json_token_t span = g.json.tokens[g.animations];
        unsigned char *list = humanoid.bytes + 20 + span.begin + 1;
        size_t length = span.end - span.begin - 2;
        // Keep the parsed spans pointing at the original JSON while the in-memory
        // skin template gets an empty animation array. Nothing on disk changes.
        size_t jsonLength = word(humanoid.bytes + 12);
        char *original = fw_alloc_push_uninit(temp, jsonLength);
        memcpy(original, g.json.text, jsonLength);
        g.json.text = original;
        memset(list, ' ', length);
        const fw_rig_t *rig = NULL;
        fw_alloc_t *assets = fw_alloc_create("humanoid rig", 128u << 20, 0);
        ok = !fw_rig_decode(humanoid.bytes, humanoid.size, assets, temp, &rig);
        for (int t = g.animations + 1; ok && t < span.next; t = g.json.tokens[t].next) {
            Clip clip = {0};
            if (humanoid.count < 128 && read_animation(&g, t, rig, &clip)) {
                humanoid.clips[humanoid.count++] = clip;
            } else {
                fprintf(stderr, "%s / %s: invalid baked animation\n", path, clip.name);
                free(clip.tracks);
            }
        }
        fw_alloc_release(assets);
    }
    fw_alloc_release(temp);
    if (!ok) {
        humanoid_close();
    }
    return ok;
}
