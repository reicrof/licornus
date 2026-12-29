#include "wardrobe_mesh.h"
#include <string.h>

// Keep a single pose and one copy of the head vertex/index streams. Each
// selectable expression is a material primitive referencing the same streams.
// Fieldwork can then switch the visible head without an upload during a round.
static uint32_t word(const void *p) {
    uint32_t n;
    memcpy(&n, p, 4);
    return n;
}
static unsigned number(const fw_json_view_t *j, int obj, const char *key) {
    int t = fw_json_field(j, obj, key);
    return t < 0 || j->tokens[t].kind != FW_JSON_LITERAL
               ? 0
               : (unsigned)strtoul(j->text + j->tokens[t].begin, NULL, 10);
}
static bool skeleton(SDL_IOStream *json, SDL_IOStream *bin, const unsigned char *base, size_t n,
                     fw_alloc_t *arena) {
    if (!base || n < 28 || memcmp(base, "glTF", 4) || word(base + 8) != n || word(base + 12) > n - 28) {
        return false;
    }
    unsigned length = word(base + 12);
    fw_json_view_t j;
    if (!fw_json_view(&j, (const char *)base + 20, length, arena) || !j.count) {
        return false;
    }
    // The Licornus exporter always places the inverse bind matrices first.
    int views = fw_json_field(&j, 0, "bufferViews"), accessors = fw_json_field(&j, 0, "accessors");
    if (views < 0 || accessors < 0 || j.tokens[views].next <= views + 1 ||
        j.tokens[accessors].next <= accessors + 1) {
        return false;
    }
    unsigned inv = number(&j, views + 1, "byteLength");
    if (!inv || inv > n - 28 - length || inv % 64 || number(&j, views + 1, "byteOffset") ||
        number(&j, accessors + 1, "count") != inv / 64) {
        return false;
    }
    const char *keys[] = {"asset", "scene", "scenes", "nodes", "skins"};
    SDL_IOprintf(json, "{");
    for (unsigned i = 0; i < ARRAY(keys); i++) {
        int t = fw_json_field(&j, 0, keys[i]);
        if (t < 0) {
            return false;
        }
        fw_json_token_t span = j.tokens[t];
        SDL_IOprintf(json, "\"%s\":%.*s,", keys[i], span.end - span.begin, j.text + span.begin);
    }
    return SDL_WriteIO(bin, base + 28 + length, inv) == inv;
}

typedef struct {
    unsigned start, n, t;
} Span;
static bool geometry(SDL_IOStream *bin, const Part *parts, bool head, Span *span) {
    span->start = SDL_TellIO(bin);
    for (int i = 0; i < 6; i++) {
        const Part *p = &parts[i];
        if (!p->data || ((i == 1) != head)) {
            continue;
        }
        if (SDL_WriteIO(bin, p->data + 8, p->n * 52) != p->n * 52) {
            return false;
        }
        span->n += p->n;
        span->t += p->t;
    }
    if (!span->n || span->n > 200000 || !span->t || span->t > 1200000 || span->t % 3) {
        return false;
    }
    unsigned offset = 0;
    for (int i = 0; i < 6; i++) {
        const Part *p = &parts[i];
        if (!p->data || ((i == 1) != head)) {
            continue;
        }
        unsigned char *ix = p->data + 8 + p->n * 52;
        if (offset) {
            for (unsigned k = 0; k < p->t; k++) {
                uint32_t index = word(ix + 4 * k) + offset;
                memcpy(ix + 4 * k, &index, 4);
            }
        }
        if (SDL_WriteIO(bin, ix, 4 * p->t) != 4 * p->t) {
            return false;
        }
        offset += p->n;
    }
    return true;
}
static void attributes(SDL_IOStream *j, int view, Span s) {
    const char *types[] = {"VEC3", "VEC3", "VEC2", "VEC4", "VEC4"};
    int offsets[] = {0, 12, 24, 32, 36};
    for (int i = 0; i < 5; i++) {
        SDL_IOprintf(
            j, ",{\"bufferView\":%d,\"byteOffset\":%d,\"componentType\":%d,\"count\":%u,\"type\":\"%s\"}",
            view, offsets[i], i == 3 ? 5121 : 5126, s.n, types[i]);
    }
    SDL_IOprintf(j, ",{\"bufferView\":%d,\"componentType\":5125,\"count\":%u,\"type\":\"SCALAR\"}",
                 view + 1, s.t > 600000 ? 600000 : s.t);
}
static void primitive(SDL_IOStream *j, int first, int indices, int material) {
    SDL_IOprintf(j,
                 "{\"attributes\":{\"POSITION\":%d,\"NORMAL\":%d,\"TEXCOORD_0\":%d,\"JOINTS_0\":%d,"
                 "\"WEIGHTS_0\":%d},\"indices\":%d,\"material\":%d}",
                 first, first + 1, first + 2, first + 3, first + 4, indices, material);
}
static bool align4(SDL_IOStream *s) {
    while (SDL_TellIO(s) % 4) {
        if (!SDL_WriteU8(s, ' ')) {
            return false;
        }
    }
    return true;
}
static bool copy_stream(SDL_IOStream *s, unsigned char *p, size_t n) {
    return SDL_SeekIO(s, 0, SDL_IO_SEEK_SET) == 0 && SDL_ReadIO(s, p, n) == n;
}
void *wardrobe_mesh(Avatar *actor, const FaceStyle *look, const Part parts[6], size_t *bytes) {
    unsigned char *out = NULL;
    size_t n;
    unsigned char *base = lc_read("assets/characters/humanoid.glb", &n);
    fw_alloc_t *arena = fw_alloc_create("wardrobe template", 8u << 20, 0);
    SDL_IOStream *j = SDL_IOFromDynamicMem(), *bin = SDL_IOFromDynamicMem();
    if (!j || !bin || !skeleton(j, bin, base, n, arena)) {
        goto done;
    }
    Span body = {0}, head = {0};
    if (!geometry(bin, parts, false, &body) || !geometry(bin, parts, true, &head) || head.t > 600000) {
        goto done;
    }
    actor->bodyPieces = body.t > 600000 ? 2 : 1;
    SDL_IOprintf(j, "\"meshes\":[{\"primitives\":[");
    primitive(j, 1, 6, 0);
    if (body.t > 600000) {
        SDL_IOprintf(j, ",");
        primitive(j, 1, 13, 0);
    }
    int count = actor->faces.count;
    for (int i = 0; i < count; i++) {
        SDL_IOprintf(j, ",");
        primitive(j, 7, 12, i);
    }
    SDL_IOprintf(
        j, "]}],\"accessors\":[{\"bufferView\":0,\"componentType\":5126,\"count\":%u,\"type\":\"MAT4\"}",
        body.start / 64);
    attributes(j, 1, body);
    attributes(j, 3, head);
    if (body.t > 600000) {
        SDL_IOprintf(j,
                     ",{\"bufferView\":2,\"byteOffset\":2400000,\"componentType\":5125,\"count\":%u,"
                     "\"type\":\"SCALAR\"}",
                     body.t - 600000);
    }
    SDL_IOprintf(j, "],\"bufferViews\":[{\"buffer\":0,\"byteLength\":%u}", body.start);
    for (int i = 0; i < 2; i++) {
        Span s = i ? head : body;
        SDL_IOprintf(j,
                     ",{\"buffer\":0,\"byteOffset\":%u,\"byteLength\":%u,\"byteStride\":52},"
                     "{\"buffer\":0,\"byteOffset\":%u,\"byteLength\":%u}",
                     s.start, 52 * s.n, s.start + 52 * s.n, 4 * s.t);
    }
    for (int i = 0; i < count; i++) {
        unsigned start = SDL_TellIO(bin);
        SDL_Surface *png = face_texture(look, actor->faces.id[i]);
        bool ok = png && SDL_SavePNG_IO(png, bin, false);
        SDL_DestroySurface(png);
        if (!ok) {
            goto done;
        }
        SDL_IOprintf(j, ",{\"buffer\":0,\"byteOffset\":%u,\"byteLength\":%u}", start,
                     (unsigned)SDL_TellIO(bin) - start);
        if (!align4(bin)) {
            goto done;
        }
    }
    SDL_IOprintf(j, "],\"images\":[");
    for (int i = 0; i < count; i++) {
        SDL_IOprintf(j, "%s{\"bufferView\":%d,\"mimeType\":\"image/png\"}", i ? "," : "", 5 + i);
    }
    SDL_IOprintf(j, "],\"textures\":[");
    for (int i = 0; i < count; i++) {
        SDL_IOprintf(j, "%s{\"source\":%d}", i ? "," : "", i);
    }
    SDL_IOprintf(j, "],\"materials\":[");
    for (int i = 0; i < count; i++) {
        SDL_IOprintf(j,
                     "%s{\"pbrMetallicRoughness\":{\"baseColorTexture\":{\"index\":%d},\"metallicFactor\":"
                     "0,\"roughnessFactor\":0.65}}",
                     i ? "," : "", i);
    }
    unsigned length = SDL_TellIO(bin);
    SDL_IOprintf(j, "],\"buffers\":[{\"byteLength\":%u}]}", length);
    if (!align4(j)) {
        goto done;
    }
    unsigned header = SDL_TellIO(j);
    *bytes = 28 + header + length;
    out = malloc(*bytes);
    if (!out) {
        goto done;
    }
    uint32_t prefix[] = {0x46546c67, 2, *bytes, header, 0x4e4f534a}, chunk[] = {length, 0x004e4942};
    memcpy(out, prefix, 20);
    memcpy(out + 20 + header, chunk, 8);
    if (!copy_stream(j, out + 20, header) || !copy_stream(bin, out + 28 + header, length)) {
        free(out);
        out = NULL;
    }
done:
    SDL_CloseIO(bin);
    SDL_CloseIO(j);
    free(base);
    fw_alloc_release(arena);
    return out;
}
