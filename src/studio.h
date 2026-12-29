#pragma once
#include "host.h"
#include "model_export.h"
#include <fieldwork/ragdoll.h>

enum { MODEL_ROWS = 10, MOTION_ROWS = 8 };
typedef enum { ST_BASE, ST_OUTFIT, ST_PROP } ModelKind;
typedef struct {
    ModelKind kind;
    char path[640], name[64], owner[48];
    int outfit, field, part;
    bool expression;
    char (*parts)[64];
    unsigned count;
    fw_vec3_t min, max;
    const fw_part_library_t *library;
} StudioModel;

typedef struct {
    char name[64], owner[48], path[640], target[64];
    bool embedded;
} StudioMotion;

typedef struct Studio {
    StudioModel *models;
    StudioMotion *clips, *sources;
    int modelsCount, partStart, model, firstModel, localCount, clipCount, clip, firstClip, fit;
    ModelFile file;
    char folder[768], notice[256];
    int tab, faceStart;
    bool error, finalView, playing, loop, bones, grid, orbit, scrub;
    float time, duration, speed, zoom, yaw, pitch, pan, mouseX, mouseY;
    unsigned keys;
    Bound current;
    const fw_animation_clip_t *embedded;
    fw_alloc_t *scratch, *physics;
    fw_pose_t *pose;
    fw_model_instance_t instance;
    fw_ragdoll_scene_t *world;
    fw_ragdoll_id_t body;
    fw_vec3_t focus;
    bool falling, drop, kick;
} Studio;

enum {
    ST_BACK = 1,
    ST_TAB,
    ST_MODEL,
    ST_FIT,
    ST_CLIP,
    ST_MERGE,
    ST_HOME,
    ST_PLAY,
    ST_STEP,
    ST_LOOP,
    ST_SPEED,
    ST_GRID,
    ST_BONES,
    ST_FRAME,
    ST_RAGDOLL,
    ST_KICK,
    ST_FINAL,
    ST_SCROLL_MODEL,
    ST_SCROLL_CLIP,
    ST_SEEK,
    ST_ORBIT
};
static inline int library_start(const Studio *s, int tab) {
    return tab == 0 ? 0 : tab == 1 ? s->partStart : tab == 2 ? s->faceStart : s->modelsCount;
}
bool studio_discover(App *);
void studio_open(fw_game_t *);
void studio_close(App *);
void studio_tick(fw_game_t *);
void studio_scene(const App *, fw_scene_draw_t *, fw_alloc_t *);
void studio_overlay(App *, const fw_view_t *, float);
void studio_input(fw_game_t *, const fw_game_event_t *);
void studio_action(fw_game_t *, int, int);
void studio_end_physics(Studio *);
void studio_physics_tick(Studio *, const fw_rig_t *);
