#include "ragdolls.h"
#include "recovery.h"
#include "studio.h"

#define VERIFY(condition)                                                                                  \
    do {                                                                                                   \
        if (!(condition)) {                                                                                \
            fprintf(stderr, "Recovery check failed at %s:%d: %s\n", __FILE__, __LINE__, #condition);       \
            return false;                                                                                  \
        }                                                                                                  \
    } while (0)

// A small SDK-only controller fixture. Asset loading, physics, recovery and
// recorded presentation all go through the same host used by native games.
static void recovery_step(void *state, LcRound *r) {
    LcCharacter *p = state;
    LcRoster team = {0};
    for (unsigned i = 0; i < r->count; ++i) {
        team.body[i] = p + i;
        team.input[i] = lc_player_intent(lc_input(r));
    }
    lc_characters_step(&team, r);
}

static void recovery_draw(const void *state, const LcRound *r, LcScene *s) {
    const LcCharacter *p = state;
    lc_floor(s, 50);
    for (unsigned i = 0; i < r->count; ++i) {
        lc_character_draw(p + i, i, r, s);
    }
}

static const LcGame recovery_fixture = {.step = recovery_step, .draw = recovery_draw};

static void recovery_tick(App *a, LcCharacter *p) {
    LcRound *r = &a->round;
    step_with_falls(&recovery_fixture, p, r, fall_motion(a));
    r->tick++;
    r->time = r->tick * r->dt;
    r->pressed = 0;
    a->scene = (LcScene){0};
    draw_with_falls(&recovery_fixture, p, r, &a->scene, fall_motion(a));
    falls_tick(a);
}

typedef struct {
    LcScene scene;
    FallFrame physics;
    fw_vec3_t joints[JOINTS];
} RecoverySample;

static bool joint_positions(App *a, fw_alloc_t *scratch, fw_vec3_t *points) {
    fw_alloc_reset(scratch);
    fw_model_instance_t root;
    fw_pose_t *pose = fall_pose(a, 0, &root, scratch);
    const fw_rig_t *rig = a->avatar[0].rig;
    if (!pose) {
        const LcActor *actor = a->scene.actor;
        root = (fw_model_instance_t){
            .position = {actor->at.x, actor->at.y, actor->at.z}, .yaw = actor->yaw, .scale = actor->scale};
        pose = avatar_pose(avatar_binding(a->avatar, actor->clip), actor->time, root,
                           a->scene.actorPitch[0], scratch);
    }
    VERIFY(pose);
    for (unsigned j = 0; j < fw_rig_joint_count(rig); ++j) {
        fw_joint_pose_t joint;
        VERIFY(fw_pose_joint_world(pose, j, &joint));
        points[j] = joint.position;
    }
    return true;
}

static float pose_difference(const App *a, const fw_vec3_t *u, const fw_vec3_t *v) {
    float largest = 0;
    const fw_rig_t *rig = a->avatar[0].rig;
    for (unsigned j = 0; j < fw_rig_joint_count(rig); ++j) {
        int region = avatar_region(rig, j);
        if (region >= 0 && (a->scene.hidden[0] & (1u << region))) {
            continue;
        }
        fw_vec3_t delta = fw_sub(u[j], v[j]);
        largest = fmaxf(largest, sqrtf(fw_dot(delta, delta)));
    }
    return largest;
}

// Continuity alone cannot detect a smooth but anatomically stretched limb.
// Check the shared character's non-root links throughout interrupted get-ups.
bool recovery_shape(App *a, fw_alloc_t *scratch) {
    for (unsigned i = 0; i < a->avatars; ++i) {
        if (!(a->scene.recovering & (1u << i))) {
            continue;
        }
        fw_alloc_reset(scratch);
        const LcActor *actor = a->scene.actor + i;
        fw_model_instance_t root = {
            .position = {actor->at.x, actor->at.y, actor->at.z}, .yaw = actor->yaw, .scale = actor->scale};
        fw_pose_t *pose = fall_pose(a, i, NULL, scratch);
        fw_pose_t *rest = fw_pose_sample(a->avatar[i].rig, root, scratch);
        VERIFY(pose && rest);
        const fw_rig_t *rig = a->avatar[i].rig;
        for (unsigned j = 0; j < fw_rig_joint_count(rig); ++j) {
            int parent = fw_rig_parent(rig, j), region = avatar_region(rig, j);
            if (parent < 0 || !strcmp(fw_rig_joint_name(rig, j), "Hips") ||
                (region >= 0 && (a->scene.hidden[i] & (1u << region)))) {
                continue;
            }
            fw_joint_pose_t child, base, refChild, refBase;
            VERIFY(fw_pose_joint_world(pose, j, &child) && fw_pose_joint_world(pose, parent, &base) &&
                   fw_pose_joint_world(rest, j, &refChild) && fw_pose_joint_world(rest, parent, &refBase));
            fw_vec3_t delta = fw_sub(child.position, base.position);
            fw_vec3_t reference = fw_sub(refChild.position, refBase.position);
            float length = sqrtf(fw_dot(delta, delta));
            float expected = sqrtf(fw_dot(reference, reference));
            if (length > expected * 1.25f + .03f) {
                fprintf(
                    stderr, "Recovery stretch: tick %u joint %s length %.4f expected %.4f elapsed %.3f\n",
                    a->round.tick, fw_rig_joint_name(rig, j), length, expected, a->scene.recoveryTime[i]);
                return false;
            }
        }
        if (!a->scene.actorPitch[i]) {
            Ragdolls bounds = {0};
            const DollForm *form = doll_form(&bounds, rig, i, a->scene.hidden[i], -1);
            float floor = form ? doll_pose_floor(form->binding, pose) : -INFINITY;
            dolls_clear(&bounds);
            if (floor < -.06f) {
                fprintf(stderr, "Recovery floor: tick %u bottom %.4f\n", a->round.tick, floor);
                return false;
            }
        }
    }
    return true;
}

static bool recovery_choices(App *a, fw_alloc_t *scratch) {
    const Binding *clips[RECOVERY_CLIPS];
    for (unsigned i = 0; i < RECOVERY_CLIPS; ++i) {
        clips[i] = avatar_binding(a->avatar, recovery_clips[i]);
        VERIFY(clips[i] && clips[i]->clip);
    }
    for (unsigned i = 0; i < RECOVERY_CLIPS; ++i) {
        for (unsigned turn = 0; turn < 4; ++turn) {
            fw_alloc_reset(scratch);
            fw_model_instance_t root = {.position = {2, 0, -3}, .scale = 1, .yaw = turn * 1.55f};
            fw_pose_t *source = clip_pose(clips[i], 0, false, root, scratch);
            RecoveryChoice choice;
            VERIFY(recovery_choose(&choice, clips, source, root, 0, scratch));
            VERIFY(choice.clip == i + 1 && fabsf(sinf(choice.entry.yaw - root.yaw)) < .0001f);
            VERIFY(fw_dot(fw_sub(choice.entry.position, root.position),
                          fw_sub(choice.entry.position, root.position)) < 1e-8f);
            VERIFY(recovery_choose(&choice, clips, source, root, 1u << LC_LEFT_ARM, scratch));
            VERIFY(choice.clip == i + 1);
            CharacterRecovery transition = {0}, saved;
            VERIFY(recovery_capture(&transition, source, NULL, source, NULL, 0, 0, choice));
            VERIFY(transition.transition.anchored);
            memcpy(&saved, &transition, sizeof saved);
            VERIFY(!recovery_capture(&transition, source, NULL, NULL, NULL, 0, 0, choice));
            VERIFY(!memcmp(&transition, &saved, sizeof saved));
            fw_pose_t *invalid = fw_pose_copy(source, scratch, NULL);
            VERIFY(invalid && fw_pose_collapse(invalid, 0, false));
            VERIFY(!recovery_capture(&transition, source, NULL, invalid, NULL, 0, 0, choice));
            VERIFY(!memcmp(&transition, &saved, sizeof saved));
            const Binding *missing[RECOVERY_CLIPS] = {0};
            VERIFY(!recovery_choose(&choice, missing, source, root, 0, scratch) && !choice.clip);
        }
    }
    puts("Recovery selection: all four entries, facing changes, missing arm, missing library and transactional capture passed");
    return true;
}

bool recovery_test(fw_game_t *g) {
    App *a = g->state;
    playground_start(g, 1);
    VERIFY(a->screen == HOW && a->avatars == 2 && avatar_binding(a->avatar, "stumble"));
    fw_alloc_t *scratch = fw_alloc_create("recovery verification", 8u << 20, 0);
    RecoverySample *saved = calloc(3, sizeof *saved);
    FallHistory *history = calloc(1, sizeof *history);
    VERIFY(scratch && saved && history);
    VERIFY(recovery_choices(a, scratch));
    for (unsigned scenario = 0; scenario < 5; ++scenario) {
        falls_clear(a);
        LcCharacter p[LC_PLAYERS] = {0};
        a->round.tick = 0;
        a->round.time = 0;
        a->round.pressed = a->round.held = 0;
        for (unsigned i = 0; i < a->avatars; ++i) {
            p[i] = lc_character_spawn((LcVec){i * 4.f, 0, 0}, LC_CHARACTER_ALL);
            p[i].yaw = scenario * .8f;
        }
        recovery_tick(a, p);
        if (scenario >= 2) {
            VERIFY(lc_character_cut(p,
                                    scenario == 2   ? LC_RIGHT_ARM
                                    : scenario == 3 ? LC_LEFT_LEG
                                                    : LC_RIGHT_LEG,
                                    (LcVec){0, 1, 0}, (LcVec){0, 1, 1}));
        }
        for (unsigned i = 0; i < a->avatars; ++i) {
            VERIFY(lc_character_trip(p + i, a->round.time));
        }
        for (unsigned t = 0; t < 90; ++t) {
            recovery_tick(a, p);
        }
        VERIFY(a->fallFrame.pose[0].count && a->fallFrame.pose[1].count);
        fw_vec3_t before[JOINTS], now[JOINTS];
        VERIFY(joint_positions(a, scratch, before));
        a->round.pressed = ACTION;
        recovery_tick(a, p);
        VERIFY(a->scene.recovering == 3 && !a->scene.falling && !a->fallFrame.pose[0].count &&
               a->fallFrame.recovery[0].source.count && a->fallFrame.recovery[1].source.count);
        VERIFY(joint_positions(a, scratch, now) && pose_difference(a, before, now) < .0001f);
        VERIFY(a->scene.hidden[0] == p[0].missing && a->scene.fragments == (scenario >= 2));
        float largest = 0;
        for (unsigned t = 0; t < (unsigned)ceilf(LC_RECOVERY_SECONDS * RATE) + 8; ++t) {
            memcpy(before, now, sizeof before);
            recovery_tick(a, p);
            VERIFY(joint_positions(a, scratch, now));
            VERIFY(recovery_shape(a, scratch));
            float step = pose_difference(a, before, now);
            if (step >= .30f) {
                fprintf(
                    stderr,
                    "Recovery discontinuity: case %u tick %u elapsed %.3f, mask %u, step %.4f, clip %s\n",
                    scenario, t, a->scene.recoveryTime[0], a->scene.recovering, step,
                    a->scene.actor[0].clip);
            }
            largest = fmaxf(largest, step);
            if (t == 10 || t == 35 || t == 65) {
                unsigned index = t == 10 ? 0 : t == 35 ? 1 : 2;
                saved[index].scene = a->scene;
                saved[index].physics = a->fallFrame;
                memcpy(saved[index].joints, now, sizeof now);
            }
        }
        printf("Shared recovery %u: maximum joint step %.4f m\n", scenario, largest);
        VERIFY(!a->scene.recovering && !a->scene.falling && largest < .30f);
        if (scenario >= 3) {
            VERIFY(!a->scene.actorPitch[0] && !a->scene.actor[0].at.y &&
                   !strcmp(a->scene.actor[0].clip, "crawl"));
            int head = fw_rig_joint(a->avatar[0].rig, "Head");
            int hips = fw_rig_joint(a->avatar[0].rig, "Hips");
            VERIFY(head >= 0 && hips >= 0 && now[head].y > now[hips].y && now[head].y < .85f &&
                   now[hips].y < .35f);
        }

        // Recorded poses have no renderer history: seek backward, forward and
        // repeat a frame, then restore the live host's value state.
        LcScene liveScene = a->scene;
        FallFrame liveFrame = a->fallFrame;
        falls_save(a, history);
        a->screen = PLAYBACK;
        const unsigned order[] = {2, 0, 1, 2, 0};
        for (unsigned n = 0; n < ARRAY(order); ++n) {
            RecoverySample *sample = saved + order[n];
            a->scene = sample->scene;
            a->fallFrame = sample->physics;
            falls_tick(a);
            VERIFY(joint_positions(a, scratch, now) && pose_difference(a, sample->joints, now) < .0001f);
        }
        a->screen = HOW;
        a->scene = liveScene;
        a->fallFrame = liveFrame;
        falls_restore(a, history, history_physics(a->level));

        // A moving character can be knocked down again while still rising.
        for (unsigned attempt = 0; attempt < 2; ++attempt) {
            VERIFY(lc_character_trip(p, a->round.time));
            for (unsigned t = 0; t < 45; ++t) {
                recovery_tick(a, p);
            }
            a->round.pressed = ACTION;
            for (unsigned t = 0; t < 12; ++t) {
                recovery_tick(a, p);
                VERIFY(recovery_shape(a, scratch));
            }
            VERIFY((a->scene.recovering & 1) && a->fallFrame.recovery[0].source.count);
            VERIFY(joint_positions(a, scratch, before));
            falls_save(a, history);
            falls_restore(a, history, history_physics(a->level));
            VERIFY(joint_positions(a, scratch, now) && pose_difference(a, before, now) < .0001f);
        }
        // A respawn omits the recovery directive, so there is no pull back to
        // the old body. Reusing the slot keeps neither a pose nor an injury.
        p[0] = lc_character_spawn((LcVec){10, 0, 4}, LC_CHARACTER_ALL);
        recovery_tick(a, p);
        recovery_tick(a, p);
        fw_model_instance_t unused;
        VERIFY(!a->scene.recovering && !a->scene.hidden[0] && !a->fallFrame.recovery[0].source.count &&
               !fall_pose(a, 0, &unused, scratch) && a->scene.actor[0].at.x == 10);
    }
    free(history);
    free(saved);
    fw_alloc_release(scratch);
    puts("Shared recovery handoff, injuries, interruption, seek, restore and slot reuse passed");
    leave(g);
    return true;
}
