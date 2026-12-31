#include "ragdolls.h"
#include "recovery.h"

// Game state decides injury and recovery. The same solver as Studio owns
// bodies, released branches and contact marks. None of these affect scoring.
typedef struct Falls {
    ActorSample last[LC_PLAYERS], prior[LC_PLAYERS];
    FallMotion motion[LC_PLAYERS];
    RecoveryFrame recovery[LC_PLAYERS];
    CharacterRecovery rise[LC_PLAYERS];
    Ragdolls dolls;
    Doll actor[LC_PLAYERS];
    fw_alloc_t *scratch;
} Falls;

static bool scratch(Falls *f) {
    if (!f->scratch) {
        f->scratch = fw_alloc_create("fall poses", 16u << 20, 0);
    }
    return f->scratch != NULL;
}

// The record contains physical values only. Rebind after rewind or an arbitrary
// review seek, using the original collider layout even if later cuts changed it.
static bool restore_recovery(App *a, unsigned i) {
    Falls *f = a->falls;
    const RecoveryFrame *record = f->recovery + i;
    f->rise[i] = (CharacterRecovery){0};
    if (!record->source.count) {
        return true;
    }
    if (record->choice.clip > RECOVERY_CLIPS || !scratch(f)) {
        return false;
    }
    fw_alloc_reset(f->scratch);
    const DollForm *form = doll_form(&f->dolls, a->avatar[i].rig, i, record->missing, -1);
    fw_model_instance_t instance;
    fw_pose_t *source =
        form ? fw_ragdoll_snapshot_pose(&record->source, form->binding, f->scratch, &instance) : NULL;
    fw_pose_t *previous =
        form ? fw_ragdoll_snapshot_pose(&record->previous, form->binding, f->scratch, &instance) : NULL;
    const LcActor *actor = &record->target;
    fw_model_instance_t root = {
        .position = {actor->at.x, actor->at.y, actor->at.z}, .yaw = actor->yaw, .scale = actor->scale};
    const Binding *destination = avatar_binding(a->avatar + i, actor->clip);
    const Binding *motion = record->pitch || !record->choice.clip
                                ? NULL
                                : avatar_binding(a->avatar + i, recovery_clips[record->choice.clip - 1]);
    CharacterRecovery entry = {.choice = record->choice};
    fw_pose_t *target =
        destination ? avatar_pose(destination, actor->time, root, record->pitch, f->scratch) : NULL;
    target = recovery_pose(&entry, motion, target, root, record->start, f->scratch, NULL,
                           form ? form->binding : NULL);
    return source && previous && target &&
           recovery_capture(f->rise + i, source, previous, target, form->binding, FW_TICK_DT, record->start,
                            record->choice);
}

static void begin_recovery(App *a, unsigned i, const ActorSample *now) {
    Falls *f = a->falls;
    Doll *body = f->actor + i;
    RecoveryFrame record = {
        .start = now->recoveryTime, .missing = body->missing, .target = now->actor, .pitch = now->pitch};
    f->recovery[i] = (RecoveryFrame){0};
    f->rise[i] = (CharacterRecovery){0};
    if (!fw_ragdoll_scene_snapshot(&record.source, f->dolls.world, body->id, 1) ||
        !fw_ragdoll_scene_snapshot(&record.previous, f->dolls.world, body->id, 0)) {
        return;
    }
    fw_vec3_t hips = record.source.parts[0].position;
    float x = hips.x - now->actor.at.x, z = hips.z - now->actor.at.z;
    if (x * x + z * z > 4.f) {
        return; // A game teleport supersedes the body left at the old location.
    }
    // Crawlers transition directly from the solved ragdoll to the low
    // contact pose. An upright recovery clip would lift them off the floor.
    if (!now->pitch && strcmp(now->actor.clip, "crawl") && scratch(f)) {
        fw_alloc_reset(f->scratch);
        fw_model_instance_t instance;
        fw_pose_t *source =
            fw_ragdoll_snapshot_pose(&record.source, body->form->binding, f->scratch, &instance);
        const Binding *clips[RECOVERY_CLIPS];
        for (unsigned j = 0; j < RECOVERY_CLIPS; ++j) {
            clips[j] = avatar_binding(a->avatar + i, recovery_clips[j]);
        }
        fw_model_instance_t root = {.scale = now->actor.scale,
                                    .yaw = now->actor.yaw,
                                    .position = {now->actor.at.x, now->actor.at.y, now->actor.at.z}};
        recovery_choose(&record.choice, clips, source, root, record.missing, f->scratch);
    }
    f->recovery[i] = record;
    if (!restore_recovery(a, i)) {
        f->recovery[i] = (RecoveryFrame){0};
    }
}

// Resolve a click against the most recent visible skin, including its outfit.
// A nearer torso blocks the ray even when there is a limb behind it.
bool character_pick(App *a, fw_pick_ray_t ray, bool laser) {
    LcRound *r = &a->round;
    r->hit = (LcHit){0};
    r->laser.hit = false;
    Falls *f = a->falls;
    if (!f || !current(a) || !current(a)->skinHits) {
        return false;
    }
    if (!scratch(f)) {
        return false;
    }
    unsigned target = a->avatars;
    fw_surface_hit_t best = {0};
    for (unsigned i = 0; i < a->avatars; ++i) {
        if (a->scene.hiddenActors & (1u << i)) {
            continue;
        }
        fw_alloc_reset(f->scratch);
        fw_model_instance_t instance = {0};
        const fw_skin_pose_t *skin = avatar_actor_pose(a, i, &instance, f->scratch);
        if (avatar_pick(a->avatar + i, ray, -1, instance, skin, &best)) {
            target = i;
        }
    }
    if (target == a->avatars) {
        return false;
    }
    const fw_rig_t *rig = a->avatar[target].rig;
    const DollForm *form = doll_form(&f->dolls, rig, target, a->scene.hidden[target], -1);
    int region = doll_pick(rig, form, &best, NULL);
    if (!form || (region >= 0 && (a->scene.hidden[target] & (1u << region)))) {
        return false;
    }
    r->hit = (LcHit){.valid = true,
                     .player = target,
                     .region = region < 0 ? LC_REGION_COUNT : (LcRegion)region,
                     .at = {best.point.x, best.point.y, best.point.z},
                     .from = {ray.origin.x, ray.origin.y, ray.origin.z},
                     .direction = {ray.direction.x, ray.direction.y, ray.direction.z}};
    if (!laser) {
        return true;
    }
    if (region < 0) {
        return false;
    }
    r->laser.hit = true;
    r->laser.player = target;
    r->laser.region = (LcRegion)region;
    r->laser.at = r->hit.at;
    r->laser.from = r->hit.from;
    return true;
}

void falls_clear(App *a) {
    Falls *f = a->falls;
    if (f) {
        dolls_clear(&f->dolls);
        if (f->scratch) {
            fw_alloc_release(f->scratch);
        }
        free(f);
        a->falls = NULL;
    }
    memset(&a->fallFrame, 0, sizeof a->fallFrame);
}

static fw_pose_t *sample_pose(const App *a, unsigned i, const ActorSample *sample, fw_alloc_t *scratch,
                              fw_model_instance_t *instance) {
    const LcActor *actor = &sample->actor;
    const Binding *b = actor->scale ? avatar_binding(a->avatar + i, actor->clip) : NULL;
    if (!b) {
        return NULL;
    }
    fw_model_instance_t inst = {
        .position = {actor->at.x, actor->at.y, actor->at.z}, .scale = actor->scale, .yaw = actor->yaw};
    fw_pose_t *target = avatar_pose(b, actor->time, inst, sample->pitch, scratch);
    if (sample->recovering) {
        unsigned choice = a->falls->rise[i].choice.clip;
        const Binding *motion =
            sample->pitch || !choice ? NULL : avatar_binding(a->avatar + i, recovery_clips[choice - 1]);
        const DollForm *form = doll_form(&a->falls->dolls, a->avatar[i].rig, i, a->scene.hidden[i], -1);
        return recovery_pose(a->falls->rise + i, motion, target, inst, sample->recoveryTime, scratch,
                             instance, form ? form->binding : NULL);
    }
    if (instance) {
        *instance = inst;
    }
    return target;
}

// A trip can clear jump height and switch to a fallback clip on the hit
// tick. Release from the last visible animated pose before either change.
// Keep only the draw commands and evaluate them once, when released.
static bool continuous(const ActorSample *a, const ActorSample *b) {
    if (a->tick + 1 != b->tick || a->actor.scale <= 0 || a->actor.scale != b->actor.scale) {
        return false;
    }
    LcVec u = a->actor.at, v = b->actor.at;
    float x = v.x - u.x, y = v.y - u.y, z = v.z - u.z;
    return x * x + y * y + z * z <= 4.f;
}

static fw_pose_t *release_pose(App *a, unsigned i, const ActorSample *now, const fw_pose_t **previous) {
    const Falls *f = a->falls;
    const ActorSample *last = &f->last[i];
    if (!continuous(last, now)) {
        return sample_pose(a, i, now, f->scratch, NULL);
    }
    fw_pose_t *pose = sample_pose(a, i, last, f->scratch, NULL);
    if (!pose) {
        return sample_pose(a, i, now, f->scratch, NULL);
    }
    ActorSample prior = f->prior[i];
    if (continuous(&prior, last)) {
        // Keep translation through clip switches and instant facing changes.
        // Differencing unrelated poses would fling limbs across the scene.
        if (!last->recovering &&
            (strcmp(prior.actor.clip, last->actor.clip) ||
             fabsf(last->actor.time - prior.actor.time) > 4 * FW_TICK_DT ||
             cosf(last->actor.yaw - prior.actor.yaw) < .94f || fabsf(last->pitch - prior.pitch) > .35f)) {
            LcVec at = prior.actor.at;
            prior = *last;
            prior.actor.at = at;
        }
        *previous = sample_pose(a, i, &prior, f->scratch, NULL);
    }
    return pose;
}

static void playback_forms(App *a) {
    Ragdolls *d = &a->falls->dolls;
    for (unsigned i = 0; i < a->avatars; ++i) {
        if (a->fallFrame.pose[i].count) {
            doll_form(d, a->avatar[i].rig, i, a->scene.hidden[i], -1);
        }
        if (a->screen == PLAYBACK) {
            a->falls->recovery[i] = a->fallFrame.recovery[i];
            restore_recovery(a, i);
        }
    }
    for (unsigned j = 0; j < a->scene.fragments && j < LC_FRAGMENTS; ++j) {
        const LcFragment *part = &a->scene.fragment[j];
        if (a->fallFrame.limb[j].count && part->player < a->avatars && part->region < LC_REGION_COUNT) {
            doll_form(d, a->avatar[part->player].rig, part->player, 0, part->region);
        }
    }
}

void falls_save(const App *a, FallHistory *h) {
    const Falls *f = a->falls;
    if (!f) {
        *h = (FallHistory){0};
        return;
    }
    const Ragdolls *d = &f->dolls;
    memcpy(h->motion, f->motion, sizeof h->motion);
    memcpy(h->last, f->last, sizeof h->last);
    memcpy(h->prior, f->prior, sizeof h->prior);
    memcpy(h->recovery, f->recovery, sizeof h->recovery);
    for (unsigned i = 0; i < a->avatars; ++i) {
        h->actor[i].id = f->actor[i].id;
        h->actor[i].missing = f->actor[i].missing;
        h->actor[i].drag = f->actor[i].drag;
    }
    h->active = d->world != NULL;
    h->count = d->count;
    memcpy(h->limb, d->limb, sizeof h->limb);
    h->stains = d->stains;
    h->tracks = d->tracks;
    h->imported = d->imported;
}

void falls_restore(App *a, const FallHistory *h, fw_ragdoll_scene_t *world) {
    Falls *f = a->falls;
    if (!f) {
        return;
    }
    Ragdolls *d = &f->dolls;
    d->level = a->level;
    d->world = h->active ? world : NULL;
    memcpy(f->motion, h->motion, sizeof f->motion);
    memcpy(f->last, h->last, sizeof f->last);
    memcpy(f->prior, h->prior, sizeof f->prior);
    memcpy(f->recovery, h->recovery, sizeof f->recovery);
    for (unsigned i = 0; i < a->avatars; ++i) {
        Doll *body = f->actor + i;
        body->id = h->actor[i].id;
        body->missing = h->actor[i].missing;
        body->drag = h->actor[i].drag;
        body->form = body->id.value ? doll_form(d, a->avatar[i].rig, i, body->missing, -1) : NULL;
        restore_recovery(a, i);
    }
    d->count = h->count;
    memcpy(d->limb, h->limb, sizeof d->limb);
    d->stains = h->stains;
    d->tracks = h->tracks;
    d->imported = h->imported;
    playback_forms(a);
}

const FallMotion *fall_motion(const App *a) { return a->falls ? a->falls->motion : NULL; }

// The intact body owns the character position. A released limb has its
// own trajectory and must never pull its owner or the camera along.
static void follow_body(FallMotion *motion, LcVec actor, const fw_ragdoll_snapshot_t *pose) {
    motion->active = pose->count != 0;
    if (motion->active) {
        fw_vec3_t hips = pose->parts[0].position;
        motion->anchor = actor;
        motion->hips = (LcVec){hips.x, hips.y, hips.z};
        motion->lift += (hips.y - STANDING_HIP_HEIGHT - motion->lift) * (1 - expf(-16 * FW_TICK_DT));
    } else if (motion->lift) {
        motion->lift *= expf(-20 * FW_TICK_DT);
        if (fabsf(motion->lift) < .001f) {
            *motion = (FallMotion){0};
        }
    }
}

static unsigned presentation_tick(App *a) {
    if (a->screen == COUNTDOWN) {
        return a->prep.presentationTick;
    }
    return a->screen == HOW && current(a)->game->practice.mode == LC_CUSTOM_PRACTICE
               ? a->prep.practiceTick
               : a->round.tick;
}
/* Compose the current solver state onto a fresh scene, without a physics step. */
void falls_publish(App *a) {
    if (a->falls && a->falls->dolls.world) {
        dolls_publish(&a->falls->dolls, &a->scene, &a->fallFrame, presentation_tick(a));
    }
}

void falls_tick(App *a) {
    if (a->screen != LIVE && a->screen != HOW && a->screen != PLAYBACK &&
        !(a->screen == COUNTDOWN && a->prep.presentationActive)) {
        return;
    }
    LcScene *s = &a->scene;
    if (!a->falls) {
        if (!a->avatars || !(a->falls = calloc(1, sizeof *a->falls))) {
            return;
        }
    }
    if (a->screen == HOW && current(a)->game->practice.mode == LC_GAME_PRACTICE && !a->round.inputActive) {
        falls_publish(a);
        return;
    }
    Falls *f = a->falls;
    if (a->screen == PLAYBACK) {
        playback_forms(a);
        return;
    }
    Ragdolls *d = &f->dolls;
    d->level = a->level;
    unsigned tick = presentation_tick(a);
    s->recovering &= ~s->falling;
    for (unsigned i = 0; i < a->avatars; i++) {
        Doll *body = f->actor + i;
        bool falling = (s->falling & (1u << i)) != 0;
        ActorSample now = {.actor = s->actor[i],
                           .pitch = s->actorPitch[i],
                           .tick = tick,
                           .recovering = (s->recovering & (1u << i)) != 0,
                           .recoveryTime = s->recoveryTime[i]};
        const fw_pose_t *pose = NULL, *previous = NULL;
        bool release = !body->id.value && (falling || (s->separation[i].regions & ~body->missing));
        if (release) {
            scratch(f);
        }
        if (f->scratch) {
            fw_alloc_reset(f->scratch);
            if (release) {
                pose = release_pose(a, i, &now, &previous);
            }
        }
        if (!falling && now.recovering && body->id.value) {
            begin_recovery(a, i, &now);
        } else if (now.recovering && f->last[i].recovering &&
                   (!continuous(f->last + i, &now) || now.recoveryTime < f->last[i].recoveryTime)) {
            f->recovery[i] = (RecoveryFrame){0};
            f->rise[i] = (CharacterRecovery){0};
        }
        f->prior[i] = f->last[i];
        f->last[i] = falling ? (ActorSample){0} : now;
        if (!doll_change(d, body, a->avatar[i].rig, i, s, pose, previous, f->scratch)) {
            // Keep an animated fallback without leaving a ghost collider.
            if (body->id.value) {
                fw_ragdoll_remove(d->world, body->id);
                *body = (Doll){0};
            }
            continue;
        }
        // Keep the source until both release-history samples have left recovery.
        if (falling || (!now.recovering && !f->prior[i].recovering)) {
            f->recovery[i] = (RecoveryFrame){0};
            f->rise[i] = (CharacterRecovery){0};
        }
    }
    if (!d->world) {
        return;
    }
    FallFrame *frame = &a->fallFrame;
    memset(frame, 0, sizeof *frame);
    // Merge game-authored stamps with the solver's contact history.
    unsigned seq = s->marks.sequence;
    if (d->imported > seq) {
        d->imported = 0;
    }
    if (seq - d->imported > LC_MARKS) {
        d->imported = seq - LC_MARKS;
    }
    while (d->imported < seq) {
        const LcMark *m = s->marks.ring + (d->imported++ % LC_MARKS);
        lc_mark(&d->stains, m->tick, m->kind, m->at, m->radius, m->rotation);
    }
    uint64_t start = a->scripted && getenv("LC_REVIEW_PROFILE") ? SDL_GetTicksNS() : 0;
    dolls_step(d, s, tick);
    if (start) {
        a->probeDolls += SDL_GetTicksNS() - start;
    }
    for (unsigned i = 0; i < a->avatars; i++) {
        if (f->actor[i].id.value) {
            fw_ragdoll_scene_snapshot(frame->pose + i, d->world, f->actor[i].id, 1);
            doll_drag(d, f->actor[i].id, &f->actor[i].drag, &s->sand);
        }
        if (s->recovering & (1u << i)) {
            frame->recovery[i] = f->recovery[i];
        }
        follow_body(&f->motion[i], s->actor[i].at, frame->pose + i);
    }
    dolls_publish(d, s, frame, tick);
}

fw_pose_t *fall_pose(const App *a, unsigned i, fw_model_instance_t *inst, fw_alloc_t *scratch) {
    if (a->falls && (a->scene.recovering & (1u << i)) && !(a->scene.falling & (1u << i))) {
        ActorSample sample = {.actor = a->scene.actor[i],
                              .pitch = a->scene.actorPitch[i],
                              .recovering = true,
                              .recoveryTime = a->scene.recoveryTime[i]};
        return sample_pose(a, i, &sample, scratch, inst);
    }
    const fw_ragdoll_snapshot_t *p = a->fallFrame.pose + i;
    if (!(a->scene.falling & (1u << i)) || !p->count || !a->falls) {
        return NULL;
    }
    const DollForm *form = a->falls->dolls.forms[i][a->scene.hidden[i] & (BODY_LAYOUTS - 1)];
    return form ? fw_ragdoll_snapshot_pose(p, form->binding, scratch, inst) : NULL;
}

fw_pose_t *fragment_pose(const App *a, unsigned i, fw_model_instance_t *inst, fw_alloc_t *scratch) {
    return a->falls ? doll_limb_pose(&a->falls->dolls, &a->fallFrame, &a->scene, i, scratch, inst) : NULL;
}
