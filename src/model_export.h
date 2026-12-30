#pragma once
#include "animation.h"

// One immutable input and one cumulative, independently loadable GLB.
// The loaded bytes also protect against overwriting edits from another tool.
typedef struct {
    char source[768], folder[768], path[1024];
    unsigned char *bytes;
    size_t length;
    char names[128][64];
    int count;
    bool existing, writable;
} ModelFile;

void model_close(ModelFile *);
bool model_open(ModelFile *, const char *source, const char *folder, char *message, size_t size);
bool model_contains(const ModelFile *, const char *name);
bool model_merge(ModelFile *, const Clip *, const char *name, char *message, size_t size);

// One shared motion library per catalog. Each fit binds tracks to its own rig.
#define HUMANOID_GLB "assets/characters/humanoid.glb"
bool humanoid_open(const char *path);
void humanoid_close(void);
const void *humanoid_template(size_t *size);
const Clip *humanoid_clip_at(int index);
const Clip *humanoid_clip(const char *name);
bool humanoid_load_clip(Clip *, const char *name, const char *loose);
