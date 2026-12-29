#pragma once
#include <SDL3/SDL.h>
// Each PNG has two body fits above two corresponding iris and brow masks.
enum { INK_SIZE = 320, ATLAS_W = 448, ATLAS_H = 512, INK_X = 64, INK_Y = 128 };
typedef struct {
    unsigned colors[16];
    int fit, stubble;
    bool mustache;
} FaceStyle;
SDL_Surface *face_texture(const FaceStyle *, const char *id);
bool face_available(const char *id);
bool face_valid(const char *path);
void face_shutdown(void);
