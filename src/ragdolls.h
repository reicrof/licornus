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
typedef struct {
    const DollForm *form;
    fw_ragdoll_id_t id;
    unsigned missing;
} Doll;
typedef struct {
    fw_ragdoll_id_t id;
    unsigned player, region, age;
    bool landed;
    LcVec origin;
} Limb;
typedef struct {
    fw_ragdoll_scene_t *world;
    fw_alloc_t *arena;
    DollForm *forms[LC_PLAYERS][BODY_LAYOUTS + LC_REGION_COUNT];
    Limb limb[LC_FRAGMENTS];
    unsigned count;
    LcMarks stains;
    unsigned imported;
} Ragdolls;

int doll_pick(const fw_rig_t *, const DollForm *, const fw_surface_hit_t *, int *);
int doll_hit_region(const fw_rig_t *, const DollForm *, int);
void dolls_clear(Ragdolls *);
const DollForm *doll_form(Ragdolls *, const fw_rig_t *, unsigned player, unsigned missing, int branch);
bool doll_change(Ragdolls *, Doll *, const fw_rig_t *, unsigned player, const LcScene *,
                 const fw_pose_t *pose, const fw_pose_t *previous, fw_alloc_t *);
void dolls_step(Ragdolls *, LcScene *, unsigned tick);
void dolls_publish(const Ragdolls *, LcScene *, FallFrame *, unsigned tick);
fw_pose_t *doll_limb_pose(const Ragdolls *, const FallFrame *, const LcScene *, unsigned index,
                          fw_alloc_t *, fw_model_instance_t *);
