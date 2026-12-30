#pragma once
#include <fieldwork/overlays.h>

enum { DECAL_FACE, DECAL_LOGO, DECAL_LAYERS };
enum { DX, DY, DZ, DW, DH, DEPTH, ANGLE, ALPHA, DECAL_FIELDS };
typedef struct {
    float v[DECAL_FIELDS];
} Placement;
typedef struct {
    Placement layer[DECAL_LAYERS];
} Decals;
extern const Decals default_decals;
extern const float decal_low[DECAL_FIELDS], decal_high[DECAL_FIELDS], decal_step[DECAL_FIELDS];
const char *decal_path(void);
void decals_load(Decals *);
bool decals_save(const Decals *);
bool decals_read(Decals *, const char *path);
bool lc_decal_project(fw_overlay_t *, Placement, float right);
