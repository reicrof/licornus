#pragma once
#include "host.h"
#include "face.h"

typedef struct {
    unsigned char *data;
    unsigned n, t;
} Part;

// parts[1] is the fitted head. The remaining parts form one body.
void *wardrobe_mesh(Avatar *actor, const FaceStyle *look, const Part parts[6], size_t *bytes);
