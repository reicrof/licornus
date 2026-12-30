// Offline port of the shared AvatarExpressionInk projection for the sculpted heads.
// Read the authored color, iris and brow regions at the same fitted coordinate.
#include "face.h"
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <math.h>

typedef struct {
    float x, y, w, h;
} Rect;
typedef struct {
    const char *id, *path;
    Rect region, left, right, brow;
    SDL_Surface *image;
} Cell;
static Cell cells[] = {
#include "expressions.inc"
};
static SDL_Surface *brows, *beards;
static float linear[256];
static float clamp(float v, float a, float b) { return fminf(b, fmaxf(a, v)); }
static float smooth(float a, float b, float x) {
    float t = clamp((x - a) / (b - a), 0, 1);
    return t * t * (3 - 2 * t);
}
static float mix(float a, float b, float t) { return a + (b - a) * t; }
static bool in(Rect r, float x, float y) {
    return r.w > 0 && x >= r.x && x <= r.x + r.w && y >= r.y && y <= r.y + r.h;
}
static Cell *lookup(const char *name) {
    for (size_t i = 0; i < SDL_arraysize(cells); i++) {
        if (!strcmp(name, cells[i].id)) {
            return cells + i;
        }
    }
    return NULL;
}
static SDL_Surface *load(const char *name) {
    SDL_Surface *p = SDL_LoadPNG(name);
    SDL_Surface *s = p ? SDL_ConvertSurface(p, SDL_PIXELFORMAT_RGBA32) : NULL;
    if (!s) {
        fprintf(stderr, "%s: %s\n", name, SDL_GetError());
        exit(1);
    }
    SDL_DestroySurface(p);
    return s;
}
static Uint8 *pixel(SDL_Surface *s, int x, int y) { return (Uint8 *)s->pixels + y * s->pitch + x * 4; }
static Uint8 byte(float v) { return lroundf(255 * clamp(v, 0, 1)); }
static Uint8 gamma_byte(float v) {
    return byte(v < .0031308f ? v * 12.92f : 1.055f * powf(v, 1 / 2.4f) - .055f);
}
static const Uint8 *sample(SDL_Surface *s, Rect r, float x, float y) {
    return pixel(s, clamp((r.x + clamp(x, .003f, .997f) * r.w) * s->w, 0, s->w - 1),
                 clamp((1 - r.y - clamp(y, .003f, .997f) * r.h) * s->h, 0, s->h - 1));
}
typedef struct {
    const char *id;
    float cut, shadow;
    float femaleCut, height, tilt;
    float maleEye, stretch;
} Fit;
// Cut lines and lid adjustments use the same units as FaceExpressions.cs.
static const Fit fits[] = {{"normal", .201, .205, .273, 1.065, -.032, 0, 0},
                           {"scared", .123, 0, 0, 0, 0, 0, 0},
                           {"hurt", .19, .13, .318, 1.05, .058, 0, 0},
                           {"focused", .164, .25, .317, 1.04, .067, .595, .09},
                           {"smug", .123, .23, .36, 1.035, .024, .59, .15},
                           {"unimpressed", .101, 0, .363, .976, -.046, .638, .18},
                           {"sad", .201, .21, .262, 1.055, -.134, .54, .15},
                           {"dead", .143, .23, 0, 0, 0, 0, 0},
                           {"smile", .118, .195, 0, 0, 0, 0, 0},
                           {"closed-smile", .118, .245, 0, 0, 0, 0, 0},
                           {"crying", .062, 0, 0, 0, 0, 0, 0},
                           {"crossed-eyes", .123, .25, 0, 0, 0, 0, 0},
                           {"super-saiyan", .101, .13, 0, 0, 0, 0, 0},
                           {"super-saiyan-cyan", .101, .13, 0, 0, 0, 0, 0},
                           {"maniac-laugh", .104, 0, 0, 0, 0, 0, 0},
                           {"eyes-gouged", .082, 0, 0, 0, 0, 0, 0},
                           {"zombie-scared-bitten", .094, 0, 0, 0, 0, 0, 0}};
typedef struct {
    float rgb[3], a, eye, hair;
} Ink;
static Ink project(Cell *cell, Fit fit, bool female, float u, float v) {
    float x = u, y = v, h = fabsf(x - .5f), lateral = h * .86f, depth = (.5f - v) * .86f;
    Cell *src = cell;
    float coverage = 1;
    bool grin = cell == lookup("smile") || cell == lookup("closed-smile");
    bool closed = cell == lookup("closed-smile"), hurt = cell == lookup("hurt");
    if (female) {
        y += .014f * smooth(.39, .47, y) * smooth(.035, .105, h);
    }
    if (!female && fit.stretch > 0) {
        float dy = y - fit.maleEye;
        y -= smooth(.06, .15, h) * (1 - smooth(.076, .16, fabsf(dy))) * fit.stretch * dy;
    }
    if (female && !grin && !fit.femaleCut) {
        // The non-celebration reactions keep their original pupils and tears.
        // Open up their upper lids around each eye and lift the outer brow.
        bool scared = cell == lookup("scared") || cell == lookup("dead-scared") ||
                      cell == lookup("zombie-scared-bitten");
        bool dead = cell == lookup("dead"), crossed = cell == lookup("crossed-eyes"),
             cry = cell == lookup("crying");
        float centre = scared ? .56f : dead ? .59f : cry ? .69f : crossed ? .63f : .61f;
        float dy = y - centre, arc = clamp(1 - 24 * (h - .225f) * (h - .225f), 0, 1);
        float outer = smooth(.22, .41, h), eye = smooth(.03, .145, h) * (1 - smooth(.405, .5, h));
        float lid = 1 - smooth(.09, .25, fabsf(dy));
        float upper = smooth(-.02, .065, dy) * (1 - smooth(.10, .20, dy));
        float brow = smooth(.075, .19, dy) * (1 - smooth(.23, .34, dy));
        float lift = cry ? .19f : crossed ? .21f : .13f;
        y += eye * (-lid * (lift * dy * arc * .81f + .016f * outer) -
                    upper * lift * (.063f * arc * (1 - outer) - .022f * outer) +
                    brow * ((dy - .225f) * .22f - .021f * arc));
        x -= eye * (x - .5f) * (.019f * lid + .036f * brow);
        float line = dead ? .628f : crossed ? .774f : .718f;
        if ((dead || crossed || cell == lookup("scared") || cell == lookup("dead-scared")) && y > line) {
            y = .671f + y - line + (dead ? .32f : .16f) * (h - .21f);
            if (y < .671f) {
                coverage = 0;
            }
            src = lookup("closed-smile");
        }
    }
    if (female && fit.femaleCut > 0 && y > (hurt && x > .417f && x < .552f ? .268f : fit.femaleCut)) {
        // The enhanced female neutral and reaction eyes come from the two celebration cells.
        bool smug = cell == lookup("smug");
        float tilt = (h - .21f) * fit.tilt * 3;
        float lid = .604f + (y - .598f) / (fit.height * 1.08f) - .48f * tilt;
        float arch =
            .744f + tilt +
            (smug ? ((x < .5f ? .024f : -.016f) + clamp((h - .22f) * .36f, -.045f, .033f) - .025f) : 0);
        float start = fmaxf(arch, smug ? .683f : .703f);
        bool brow = y > start, wink = hurt && x < .5f && h > .085f;
        src = lookup(brow || wink ? "closed-smile" : "smile");
        y = brow   ? .677f + (y - start) * 1.05f
            : wink ? y + .01f
                   : mix(y, lid, smooth(.09, .137, h) * smooth(.46, .52, y));
        if (!wink && !brow && y > .496f) {
            x -= .125f * (x - (x < .5f ? .292f : .708f)) * smooth(.08, .14, h);
        }
        float clear = .727f - .074f * (1 - smooth(.10, .215, h)) - .033f * smooth(.32, .41, h);
        if (y < .415f || (brow && h > .39f) ||
            (!brow && (y > (wink ? .654f : clear) || (h < .093f && y > .595f)))) {
            coverage = 0;
        }
    } else if (!female && grin) {
        if (closed) {
            float lid = smooth(.05, .14, h) * (1 - smooth(.42, .50, h)) * smooth(.47, .55, y) *
                        (1 - smooth(.64, .71, y));
            y += lid * ((y - .596f) * .32f + .10f * fabsf(h - .218f));
            x -= lid * (x - .5f) * .052f;
        } else {
            y -= .037f * smooth(.63, .735, y) * (1 - smooth(.055, .32, h));
        }
        if (y > (closed ? .665f : .41f)) {
            src = lookup("normal");
            if (closed) {
                y -= .053f;
            }
            if (closed && y < .677f - .064f * (1 - smooth(.10, .24, h))) {
                coverage = 0;
            }
        }
    }
    // Clear the painted nose where the mesh supplies the real bridge and tip.
    if (lateral < .245f && depth > -.108f) {
        float cut = female && grin ? .074f : fit.cut;
        bool deep = cell == lookup("dead-scared") || cell == lookup("eyes-gouged") ||
                    cell == lookup("zombie-scared-bitten");
        float end = cell == lookup("scared") ? .38f : deep ? .401f : .43f;
        if (depth >= .201f) {
            x = u;
            y = .5f - mix(cut, .43f, (depth - .201f) / (end - .201f)) / .86f;
            src = cell;
            coverage = depth > end ? 0 : 1;
            if (fit.shadow > 0 && lateral < .09f) {
                coverage *= mix(.22f, 1, smooth(fit.shadow - .018f, fit.shadow, y));
            }
        } else if (lateral < mix(.048f, .07f, smooth(-.056, .01, depth)) ||
                   (depth > .05f && lateral < .207f)) {
            coverage = 0;
        }
    }
    Ink r = {0};
    const Uint8 *p = sample(src->image, src->region, x, y);
    r.a = p[3] / 255.f * coverage;
    if (!r.a) {
        return r;
    }
    float hi = 0, lo = 1;
    for (int c = 0; c < 3; c++) {
        r.rgb[c] = linear[p[c]];
        hi = fmaxf(hi, r.rgb[c]);
        lo = fminf(lo, r.rgb[c]);
    }
    float iris = (in(src->left, x, y) || in(src->right, x, y))
                     ? smooth(.035, .08, hi) * smooth(.25, .5, (hi - lo) / fmaxf(.001f, hi))
                     : 0;
    float brow = src->brow.w > 0 ? sample(brows, src->brow, x, y)[0] / 255.f : 0;
    r.eye = iris * clamp(hi / .28f, 0, 1) * (1 - brow);
    r.hair = brow * (.82f + .18f * hi);
    for (int c = 0; c < 3; c++) {
        r.rgb[c] *= (1 - iris) * (1 - brow);
    }
    return r;
}
static void bake(Cell *c, SDL_Surface *dst) {
    Fit fit = {.cut = .123f};
    for (size_t i = 0; i < SDL_arraysize(fits); i++) {
        if (!strcmp(c->id, fits[i].id)) {
            fit = fits[i];
        }
    }
    for (int body = 0; body < 2; body++) {
        for (int j = 0; j < INK_SIZE; j++) {
            for (int i = 0; i < INK_SIZE; i++) {
                Ink r = {0};
                // Supersample in premultiplied linear color before separating the tint layers.
                for (int k = 0; k < 4; k++) {
                    float u = (i + .25f + (k % 2) * .5f) / INK_SIZE,
                          v = 1 - (j + .25f + (k / 2) * .5f) / INK_SIZE;
                    Ink a = project(c, fit, body, u, v);
                    for (int ch = 0; ch < 3; ch++) {
                        r.rgb[ch] += a.rgb[ch] * a.a;
                    }
                    r.a += a.a;
                    r.eye += a.eye * a.a;
                    r.hair += a.hair * a.a;
                }
                float scale = 1 / fmaxf(.001f, r.a);
                Uint8 *p = pixel(dst, i + body * INK_SIZE, j),
                      *mask = pixel(dst, i + body * INK_SIZE, j + INK_SIZE);
                for (int ch = 0; ch < 3; ch++) {
                    p[ch] = gamma_byte(r.rgb[ch] * scale);
                }
                p[3] = byte(r.a * .25f);
                mask[0] = byte(r.eye * scale);
                mask[1] = byte(r.hair * scale);
                mask[2] = 0;
                mask[3] = 255;
            }
        }
    }
    char file[120];
    snprintf(file, sizeof file, "assets/characters/faces/%s.png", c->id);
    if (!SDL_SavePNG(dst, file)) {
        fprintf(stderr, "%s\n", SDL_GetError());
        exit(1);
    }
}
static void stubble(void) {
    const int cells[] = {1, 21, 22, 24, 26, 39};
    SDL_Surface *dst = SDL_CreateSurface(3 * INK_SIZE, 2 * INK_SIZE, SDL_PIXELFORMAT_RGBA32);
    for (int k = 0; k < 6; k++) {
        for (int y = 0; y < INK_SIZE; y++) {
            for (int x = 0; x < INK_SIZE; x++) {
                float u = (x + .5f) / INK_SIZE, v = 1 - (y + .5f) / INK_SIZE;
                float d = (.5f - v) * .86f, l = fabsf(u - .5f) * .86f;
                float edge = k < 5 ? smooth(.29, .475, hypotf(d, l)) * smooth(.08, .23, d) : 0;
                float scale = 1 - .165f * edge;
                int id = cells[k] - 1;
                Rect at = {.2f * (id % 5), .125f * (id / 5), .2f, .125f};
                const Uint8 *p =
                    sample(beards, at, .5f + (u - .5f) * scale, (.5f + (v - .5f) * scale) / .6f);
                Uint8 *out = pixel(dst, k % 3 * INK_SIZE + x, k / 3 * INK_SIZE + y);
                out[0] = out[1] = out[2] = p[0];
                out[3] = v < .6f ? byte(p[3] / 255.f * smooth(.153, .181, d + .3f * l)) : 0;
            }
        }
    }
    if (!SDL_SavePNG(dst, "assets/characters/faces/_stubble.png")) {
        exit(1);
    }
    SDL_DestroySurface(dst);
}
int main(int argc, char **argv) {
    if (argc != 3) {
        return 2;
    }
    for (int i = 0; i < 256; i++) {
        float v = i / 255.f;
        linear[i] = v <= .04045f ? v / 12.92f : powf((v + .055f) / 1.055f, 2.4f);
    }
    brows = load(argv[1]);
    beards = load(argv[2]);
    for (size_t i = 0; i < SDL_arraysize(cells); i++) {
        Cell *c = cells + i;
        for (size_t j = 0; j < i; j++) {
            if (!strcmp(c->path, cells[j].path)) {
                c->image = cells[j].image;
                break;
            }
        }
        if (!c->image) {
            c->image = load(c->path);
        }
    }
    SDL_Surface *dst = SDL_CreateSurface(2 * INK_SIZE, 2 * INK_SIZE, SDL_PIXELFORMAT_RGBA32);
    for (size_t i = 0; i < SDL_arraysize(cells); i++) {
        bake(&cells[i], dst);
    }
    SDL_DestroySurface(dst);
    stubble();
    FaceStyle style = {.colors = {0xe5a477, 0x278274, 0x20c4bb, 0x344675, 0x70362c, 0xdca743, 0xede5d3,
                                  0xfb9556, 0x31263a, 0x536888, 0x443c66, 0x273044, 0xe0a446, 0xf3efe4,
                                  0x15685e, 0x492b2a}};
    SDL_Surface *base = face_texture(&style, "normal");
    if (!base || !SDL_SavePNG(base, ".cache/neutral.png")) {
        return 1;
    }
    SDL_DestroySurface(base);
    SDL_Surface *finish = wardrobe_finishes();
    if (!finish || !SDL_SavePNG(finish, ".cache/finishes.png")) {
        return 1;
    }
    SDL_DestroySurface(finish);
    face_shutdown();
    SDL_DestroySurface(beards);
    SDL_DestroySurface(brows);
    for (size_t i = SDL_arraysize(cells); i-- > 0;) {
        bool own = true;
        for (size_t j = 0; j < i; j++) {
            if (cells[i].image == cells[j].image) {
                own = false;
            }
        }
        if (own) {
            SDL_DestroySurface(cells[i].image);
        }
    }
    return 0;
}
