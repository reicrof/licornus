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
