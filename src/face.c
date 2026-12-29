#include "face.h"
#include <math.h>
#include <string.h>
#include <stdio.h>

// Decode a shared sheet only on first use. The cache is owned by the host.
static struct {
    char id[32];
    SDL_Surface *image;
} sheets[64];
static int used;
static float linear[256];
static Uint8 srgb[4097];

static SDL_Surface *read_sheet(const char *path, int width, int height) {
    SDL_Surface *png = SDL_LoadPNG(path);
    if (!png) {
        return NULL;
    }
    SDL_Surface *out = NULL;
    if (png->w == width && png->h == height) {
        out = SDL_ConvertSurface(png, SDL_PIXELFORMAT_RGBA32);
    }
    SDL_DestroySurface(png);
    return out;
}
bool face_valid(const char *path) {
    size_t n = strlen(path);
    const char *special = "_stubble.png";
    bool stubble = n >= strlen(special) && !strcmp(path + n - strlen(special), special);
    SDL_Surface *png = read_sheet(path, (stubble ? 3 : 2) * INK_SIZE, 2 * INK_SIZE);
    if (!png) {
        return false;
    }
    SDL_DestroySurface(png);
    return true;
}
static SDL_Surface *sheet(const char *id) {
    for (int i = 0; i < used; i++) {
        if (!strcmp(id, sheets[i].id)) {
            return sheets[i].image;
        }
    }
    if (used >= 64 || !*id || strlen(id) >= 32 ||
        strspn(id, "abcdefghijklmnopqrstuvwxyz0123456789_-") != strlen(id)) {
        return NULL;
    }
    int i = used++;
    strcpy(sheets[i].id, id);
    char path[128];
    bool stubble = !strcmp(id, "_stubble");
    snprintf(path, sizeof path, "assets/characters/faces/%s.png", id);
    sheets[i].image = read_sheet(path, (stubble ? 3 : 2) * INK_SIZE, 2 * INK_SIZE);
    if (!sheets[i].image) {
        fprintf(stderr, "wardrobe: unavailable %s\n", path);
    }
    return sheets[i].image;
}
bool face_available(const char *id) { return sheet(id) != NULL; }
void face_shutdown(void) {
    for (int i = 0; i < used; i++) {
        SDL_DestroySurface(sheets[i].image);
    }
    used = 0;
}
static void rgb(float *out, unsigned color) {
    for (int c = 0; c < 3; c++) {
        out[c] = linear[(color >> (16 - 8 * c)) & 255];
    }
}
static const Uint8 *row(SDL_Surface *image, int y) { return (Uint8 *)image->pixels + y * image->pitch; }
// Composite in linear light. The exporter separates ink from tint weights so
// changing an iris never repaints a pupil, eyelash, highlight or white of an eye.
SDL_Surface *face_texture(const FaceStyle *style, const char *id) {
    if (!srgb[4096]) {
        for (int i = 0; i < 256; i++) {
            float v = i / 255.f;
            linear[i] = v <= .04045f ? v / 12.92f : powf((v + .055f) / 1.055f, 2.4f);
        }
        for (int i = 0; i <= 4096; i++) {
            float v = i / 4096.f;
            srgb[i] = lroundf(255 * (v <= .0031308f ? v * 12.92f : 1.055f * powf(v, 1 / 2.4f) - .055f));
        }
    }
    SDL_Surface *ink = sheet(id);
    if (!ink) {
        id = "normal";
        ink = sheet(id);
    }
    SDL_Surface *out = SDL_CreateSurface(ATLAS_W, ATLAS_H, SDL_PIXELFORMAT_RGBA32);
    if (!out) {
        return NULL;
    }
    for (int i = 0; i < 16; i++) {
        unsigned c = style->colors[i];
        SDL_Rect rect = {i * ATLAS_W / 16, 0, ATLAS_W / 16, 64};
        SDL_FillSurfaceRect(out, i ? &rect : NULL, SDL_MapSurfaceRGB(out, c >> 16, c >> 8, c));
    }
    if (!ink) {
        return out;
    }
    float skin[3], eyes[3], hair[3];
    bool special = !strcmp(id, "super-saiyan") || !strcmp(id, "super-saiyan-cyan");
    rgb(skin, style->colors[0]);
    rgb(eyes, special ? 0x63cfff : style->colors[8]);
    rgb(hair, special ? (!strcmp(id, "super-saiyan") ? 0xffbf29 : 0x0df2ff) : style->colors[15]);
    SDL_Surface *stubble = style->stubble || style->mustache ? sheet("_stubble") : NULL;
    int beard = style->stubble - 1;
    for (int y = 0; y < INK_SIZE; y++) {
        const Uint8 *base = row(ink, y) + style->fit * INK_SIZE * 4;
        const Uint8 *mask = row(ink, y + INK_SIZE) + style->fit * INK_SIZE * 4;
        const Uint8 *chin = stubble && beard >= 0 && beard < 5
                                ? row(stubble, y + beard / 3 * INK_SIZE) + beard % 3 * INK_SIZE * 4
                                : NULL;
        const Uint8 *lip =
            stubble && style->mustache ? row(stubble, y + INK_SIZE) + 2 * INK_SIZE * 4 : NULL;
        Uint8 *dst = (Uint8 *)out->pixels + (y + INK_Y) * out->pitch + INK_X * 4;
        for (int x = 0; x < INK_SIZE * 4; x += 4) {
            const Uint8 *h = chin;
            if (lip && (!h || lip[x + 3] > h[x + 3])) {
                h = lip;
            }
            if (!base[x + 3] && (!h || !h[x + 3])) {
                continue;
            }
            float alpha = base[x + 3] / 255.f;
            float facial = h ? h[x + 3] * (1 - alpha) / 255.f : 0;
            for (int c = 0; c < 3; c++) {
                float color = linear[base[x + c]] + (eyes[c] * mask[x] + hair[c] * mask[x + 1]) / 255.f;
                float v = skin[c] * (1 - alpha - facial) + color * alpha;
                if (h) {
                    v += facial * hair[c] * linear[h[x]];
                }
                int index = (int)(v * 4096 + .5f);
                dst[x + c] = srgb[index > 4096 ? 4096 : index < 0 ? 0 : index];
            }
        }
    }
    return out;
}
