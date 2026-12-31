#pragma once
#include "host.h"

// One cached Fieldwork binding per distinct collider layout. Part indices
// belong to that layout, including indices used for mouse picking.
enum { BODY_LAYOUTS = 1 << LC_REGION_COUNT };
typedef struct {
    const fw_ragdoll_rig_t *binding;
    const char *names[FW_RAGDOLL_PARTS];
    unsigned count;
} DollForm;
// Each cursor points into the bounded solver journal. Body replacement or
// lifting a collider breaks that contact without disturbing other trails.
typedef struct {
    unsigned cursor[FW_RAGDOLL_PARTS];
} SandDrag;
typedef struct {
    const DollForm *form;
    fw_ragdoll_id_t id;
    unsigned missing;
    SandDrag drag;
} Doll;
typedef struct {
    fw_ragdoll_id_t id;
    unsigned player, region, age;
    bool landed;
    LcVec origin;
    SandDrag drag;
} Limb;
typedef struct {
    fw_ragdoll_scene_t *world;
    fw_alloc_t *arena, *level;
    DollForm *forms[LC_PLAYERS][BODY_LAYOUTS + LC_REGION_COUNT];
    Limb limb[LC_FRAGMENTS];
    unsigned count;
    LcMarks stains;
    LcSandTracks tracks;
    unsigned imported;
} Ragdolls;

typedef struct {
    LcActor actor;
    float pitch;
    unsigned tick;
    float recoveryTime;
    bool recovering;
} ActorSample;

// Only values and scene-local IDs cross a rewind. Bindings belong to the
// currently loaded avatars and scratch poses are rebuilt when needed.
typedef struct {
    ActorSample last[LC_PLAYERS], prior[LC_PLAYERS];
    FallMotion motion[LC_PLAYERS];
    RecoveryFrame recovery[LC_PLAYERS];
    struct {
        fw_ragdoll_id_t id;
        unsigned missing;
        SandDrag drag;
    } actor[LC_PLAYERS];
    Limb limb[LC_FRAGMENTS];
    unsigned count, imported;
    LcMarks stains;
    LcSandTracks tracks;
    bool active;
} FallHistory;
void falls_save(const App *, FallHistory *);
void falls_restore(App *, const FallHistory *, fw_ragdoll_scene_t *);
fw_ragdoll_scene_t *history_physics(fw_alloc_t *);
fw_ragdoll_scene_t *floor_world(fw_alloc_t *);

int doll_pick(const fw_rig_t *, const DollForm *, const fw_surface_hit_t *, int *);
int doll_hit_region(const fw_rig_t *, const DollForm *, int);
void dolls_clear(Ragdolls *);
const DollForm *doll_form(Ragdolls *, const fw_rig_t *, unsigned player, unsigned missing, int branch);
bool doll_change(Ragdolls *, Doll *, const fw_rig_t *, unsigned player, const LcScene *,
                 const fw_pose_t *pose, const fw_pose_t *previous, fw_alloc_t *);
void doll_drag(Ragdolls *, fw_ragdoll_id_t, SandDrag *, const LcSand *);
void dolls_step(Ragdolls *, LcScene *, unsigned tick);
void dolls_publish(const Ragdolls *, LcScene *, FallFrame *, unsigned tick);
fw_pose_t *doll_limb_pose(const Ragdolls *, const FallFrame *, const LcScene *, unsigned index,
                          fw_alloc_t *, fw_model_instance_t *);

// Lowest world-space point of the colliders this animated pose would spawn.
float doll_pose_floor(const fw_ragdoll_rig_t *, const fw_pose_t *);
