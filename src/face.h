#pragma once
#include "palette.h"
// Each PNG has two body fits above two corresponding iris and brow masks.
enum { INK_SIZE = 320, INK_X = 64, INK_Y = 128 };
typedef struct {
    unsigned colors[16];
    int fit, stubble;
    bool mustache;
} FaceStyle;
SDL_Surface *face_texture(const FaceStyle *, const char *id);
bool face_available(const char *id);
bool face_valid(const char *path);
void face_shutdown(void);
