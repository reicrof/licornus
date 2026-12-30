#include "face.h"
#include <assert.h>
#include <string.h>

static Uint8 *at(const SDL_Surface *s, int x, int y) {
    assert(s && x >= 0 && x < s->w && y >= 0 && y < s->h);
    return (Uint8 *)s->pixels + y * s->pitch + 4 * x;
}
static unsigned differences(SDL_Surface *a, SDL_Surface *b, SDL_Surface *sheet, int channel, int fit) {
    unsigned changed = 0;
    for (int y = 0; y < INK_SIZE; y++) {
        for (int x = 0; x < INK_SIZE; x++) {
            if (memcmp(at(a, INK_X + x, INK_Y + y), at(b, INK_X + x, INK_Y + y), 4)) {
                if (sheet) {
                    assert(at(sheet, x + fit * INK_SIZE, y + INK_SIZE)[channel]);
                }
                changed++;
            }
        }
    }
    return changed;
}
static void check_finishes(const char *path) {
    SDL_Surface *png = SDL_LoadPNG(path);
    assert(png);
    SDL_Surface *baked = SDL_ConvertSurface(png, SDL_PIXELFORMAT_RGBA32);
    SDL_DestroySurface(png);
    SDL_Surface *live = wardrobe_finishes();
    assert(live && baked && baked->w == live->w && baked->h == live->h);
    for (int y = 0; y < live->h; ++y) {
        for (int x = 0; x < live->w; ++x) {
            const Uint8 *p = at(live, x, y);
            assert(!memcmp(p, at(baked, x, y), 4));
            bool metal = y == 0 && (x == 5 || x == 7 || x == 9);
            assert(metal ? p[2] > 220 && p[1] < 80 : p[2] == 0 && p[1] > 100);
        }
    }
    assert(at(live, 7, 0)[1] < at(live, 5, 0)[1]);
    fw_vec3_t tint = world_color(0xff8000);
    assert(tint.x == 1 && tint.y > .215f && tint.y < .217f && tint.z == 0);
    SDL_DestroySurface(live);
    SDL_DestroySurface(baked);
}
int main(int argc, char **argv) {
    assert(argc == 2);
    check_finishes(argv[1]);
    SDL_Surface *png = SDL_LoadPNG("assets/characters/faces/normal.png");
    assert(png);
    SDL_Surface *sheet = SDL_ConvertSurface(png, SDL_PIXELFORMAT_RGBA32);
    SDL_DestroySurface(png);
    assert(sheet && sheet->w == 2 * INK_SIZE && sheet->h == 2 * INK_SIZE);
    for (int fit = 0; fit < 2; fit++) {
        FaceStyle style = {.colors = {[0] = 0x85402b, [8] = 0x45608a, [15] = 0x38263f}, .fit = fit};
        SDL_Surface *base = face_texture(&style, "normal");
        assert(base && !memcmp(at(base, 0, 80), "\x85\x40\x2b\xff", 4));
        for (int channel = 0; channel < 2; channel++) {
            FaceStyle dye = style;
            dye.colors[channel ? 15 : 8] = 0x44ded0;
            SDL_Surface *tinted = face_texture(&dye, "normal");
            assert(differences(base, tinted, sheet, channel, fit) > 100);
            SDL_DestroySurface(tinted);
        }
        SDL_Surface *other = face_texture(&style, "smile");
        assert(differences(base, other, NULL, 0, fit) > 1000);
        SDL_DestroySurface(other);
        other = face_texture(&style, "absent-expression");
        assert(!differences(base, other, NULL, 0, fit));
        SDL_DestroySurface(other);
        for (int k = 1; k <= 6; k++) {
            style.mustache = k == 6;
            style.stubble = k <= 5 ? k : 0;
            other = face_texture(&style, "normal");
            assert(differences(base, other, NULL, 0, fit) > 60);
            SDL_DestroySurface(other);
        }
        SDL_DestroySurface(base);
    }
    SDL_DestroySurface(sheet);
    face_shutdown();
    return 0;
}
