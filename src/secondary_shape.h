#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum { SECONDARY_SIZE_KEYS = 5 };
typedef struct {
    uint32_t vertex;
    float influence, anchor[3];
    float sample[SECONDARY_SIZE_KEYS][6];
} SecondarySizeVertex;
typedef struct {
    unsigned char *body;
    size_t bytes;
    uint32_t vertices, indices, count;
    bool direct_morph;
    float keys[SECONDARY_SIZE_KEYS];
    SecondarySizeVertex *records;
} SecondaryShape;

// Authored size surfaces share topology and weights. Output is a fresh wardrobe
// stream. Direct chest targets retain unit-scale skinning; the male stream
// compensates helper scaling. Sampling is never cumulative.
bool secondary_shape_load(SecondaryShape *, const char *body, const char *sizes);
bool secondary_shape_sample(const SecondaryShape *, float size, unsigned char **out);
void secondary_shape_release(SecondaryShape *);
// Existing male growth field, starting from 100% neutral geometry.
void secondary_shape_resize_male_point(float size, const float from[3], float to[3]);
// Interpolated chest envelope for fitting cages to the current morphed surface.
void secondary_shape_chest_profile(float size, float out[6]);
