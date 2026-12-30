#include "palette.h"
#include <math.h>

// Game and profile colors are packed sRGB. The GPU decodes textures, but
// instance tints, overlay dyes and the offline face compositor need linear RGB.
const float *palette_linear(void) {
    static float linear[256];
    if (!linear[255]) {
        for (int i = 0; i < 256; ++i) {
            float v = i / 255.f;
            linear[i] = v <= .04045f ? v / 12.92f : powf((v + .055f) / 1.055f, 2.4f);
        }
    }
    return linear;
}
fw_vec3_t world_color(unsigned c) {
    const float *linear = palette_linear();
    return fw_vec3(linear[c >> 16 & 255], linear[c >> 8 & 255], linear[c & 255]);
}

SDL_Surface *wardrobe_palette(const unsigned colors[16]) {
    SDL_Surface *out = SDL_CreateSurface(ATLAS_W, ATLAS_H, SDL_PIXELFORMAT_RGBA32);
    if (!out) {
        return NULL;
    }
    for (int i = 0; i < 16; i++) {
        unsigned c = colors[i];
        SDL_Rect rect = {i * ATLAS_W / 16, 0, ATLAS_W / 16, 64};
        SDL_FillSurfaceRect(out, i ? &rect : NULL, SDL_MapSurfaceRGB(out, c >> 16, c >> 8, c));
    }
    return out;
}
// Mesh UVs address the centers of the 16 dye swatches in the upper eighth.
// Remaining UVs belong to the head. glTF stores roughness in G and metal in B,
// both linear. The finish follows the surface, independent of the selected dye.
SDL_Surface *wardrobe_finishes(void) {
    SDL_Surface *out = SDL_CreateSurface(16, 8, SDL_PIXELFORMAT_RGBA32);
    if (!out) {
        return NULL;
    }
    SDL_FillSurfaceRect(out, NULL, SDL_MapSurfaceRGB(out, 255, 177, 0));
    static const struct {
        int slot;
        float roughness, metal;
    } surfaces[] = {
        {4, .48f, 0},     {10, .48f, 0},    // leather
        {5, .265f, .89f}, {9, .265f, .89f}, // plates
        {7, .16f, .89f},                    // polished trim
        {15, .57f, 0},                      // hair
    };
    for (unsigned i = 0; i < SDL_arraysize(surfaces); ++i) {
        SDL_Rect cell = {surfaces[i].slot, 0, 1, 1};
        SDL_FillSurfaceRect(out, &cell,
                            SDL_MapSurfaceRGB(out, 255, lroundf(255 * surfaces[i].roughness),
                                              lroundf(255 * surfaces[i].metal)));
    }
    return out;
}
