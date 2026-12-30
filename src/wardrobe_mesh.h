#pragma once
#include "host.h"
#include "face.h"

typedef struct {
    unsigned char *data;
    unsigned n, t;
} Part;

// parts[1] is the fitted head. The remaining parts form one body.
void *wardrobe_mesh(Avatar *actor, const FaceStyle *look, const Part parts[6], size_t *bytes);
// Assemble a wardrobe document, optionally replacing just the body stream.
// The override is borrowed and copied; its topology/skin use the shared rig.
void *wardrobe_document(Avatar *, const Appearance *, uint32_t color, const Part *body, size_t *bytes);
