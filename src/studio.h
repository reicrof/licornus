#pragma once
#include "ragdolls.h"
#include "model_export.h"
#include <fieldwork/ragdoll.h>
#include "recovery.h"

enum { STUDIO_KEY_LIMIT = 128 };

// Draw and pointer handling share these bounds, including on wider displays.
typedef struct {
    float top, height, thumb, length;
    int rows;
} StudioScroll;
typedef struct {
    fw_ui_rect_t view, ruler, toolField;
    StudioScroll library, motions;
    float canvasHeight, keyY;
} StudioLayout;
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
    int walkRow, femaleWalkRow;
    int modelsCount, partStart, model, firstModel, localCount, clipCount, clip, firstClip, fit;
    ModelFile file;
    char folder[768], notice[256];
    int tab, faceStart;
    StudioLayout layout;
    int scrollDrag, noticeTicks;
    float scrollGrab;
    Decals draft;
    int layer, logo, drag;
    fw_view_t camera;
    const fw_skin_pose_t *solved;
    bool editingDecals, placing;
    bool error, finalView, playing, loop, bones, colliders, grid, clipFocus, scrub;
    Orbit view;
    float time, duration, speed, pan, mouseX, mouseY;
    unsigned keys;
    Bound current;
    bool sourceTree;
    struct {
        uint64_t observed, attempted;
        unsigned ticks;
        bool rejected, authored;
    } watch;
    const fw_animation_clip_t *embedded;
    fw_alloc_t *scratch;
    fw_pose_t *pose;
    fw_model_instance_t instance;
    fw_model_instance_t origin;
    struct {
        Bound motion[RECOVERY_CLIPS];
        CharacterRecovery pose;
        fw_model_instance_t root;
        float elapsed;
        bool active, requested;
    } rise;
    Ragdolls dolls;
    Doll actor;
    fw_ragdoll_scene_t *shapePreview;
    fw_debris_shape_t shapes[FW_RAGDOLL_PARTS];
    unsigned shapeCount, attached;
    float shapeTime;
    fw_vec3_t focus;
    struct {
        fw_model_instance_t instance;
        const fw_skin_pose_t *skin;
    } pieces[LC_REGION_COUNT];
    fw_ragdoll_id_t hitLimb;
    const char *hitName;
    fw_vec3_t contact, impulse, localHit;
    struct {
        fw_pick_ray_t ray;
        fw_vec3_t point;
        int part, region;
        fw_ragdoll_id_t limb;
        const DollForm *form;
        bool valid;
    } aim;
    unsigned markerTicks;
    unsigned hitPart, simulated;
    float stepCredit;
    bool animatedStep;
    bool falling, drop, aiming, kick;
    fw_ui_dropdown_t tools;
    bool laser, cut;
    LcRegion region;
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
    ST_TOOLS,
    ST_FINAL,
    ST_SCROLL_MODEL,
    ST_SCROLL_CLIP,
    ST_SEEK,
    ST_DECALS,
    ST_LAYER,
    ST_ART,
    ST_ADJUST,
    ST_DRAG,
    ST_RESET,
    ST_SAVE,
    ST_AXIS,
    ST_PLAYGROUND,
    ST_COLLISIONS,
    ST_ORBIT,
    ST_STAND
};
static inline int library_start(const Studio *s, int tab) {
    return tab == 0 ? 0 : tab == 1 ? s->partStart : tab == 2 ? s->faceStart : s->modelsCount;
}
enum { PG_BACK = 200, PG_LESS, PG_MORE, PG_RESET, PG_LASER, PG_FALL, PG_VIEW };
void playground_start(fw_game_t *, int);
void playground_back(fw_game_t *);
void playground_input(fw_game_t *, const fw_game_event_t *, uint64_t);
void playground_overlay(App *, const fw_view_t *, float);
void studio_shapes(App *);
void studio_wireframe(App *, const fw_view_t *, float);
bool studio_discover(App *);
bool studio_read_motion(Bound *, const Avatar *, const StudioMotion *, const char *, char *, size_t);
const char *studio_clip_path(const Studio *, const StudioMotion *, char source[640], bool authored);
void studio_open(fw_game_t *);
void studio_close(App *);
void studio_tick(fw_game_t *);
void studio_scene(const App *, fw_scene_draw_t *, fw_alloc_t *);
void studio_overlay(App *, const fw_view_t *, float);
void studio_input(fw_game_t *, const fw_game_event_t *, uint64_t click);
void studio_action(fw_game_t *, int, int);
int studio_target(App *, float, float, fw_vec3_t *, fw_vec3_t *);
bool studio_bind_physics(Studio *, const fw_rig_t *);
void studio_end_physics(Studio *);
void studio_physics_tick(App *, const fw_pose_t *previous);
bool studio_begin_recovery(App *);
void studio_clear_recovery(Studio *);
fw_pose_t *studio_recovery_pose(App *, float, fw_model_instance_t *);
float studio_resume_time(const Studio *, float);
fw_pose_t *studio_animation_pose(Studio *, Avatar *, float, fw_model_instance_t);
