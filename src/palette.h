#pragma once
#include <SDL3/SDL.h>
#include <fieldwork/types.h>

enum { ATLAS_W = 448, ATLAS_H = 512 };
const float *palette_linear(void);
fw_vec3_t world_color(unsigned srgb);
SDL_Surface *wardrobe_palette(const unsigned colors[16]);
SDL_Surface *wardrobe_finishes(void);
