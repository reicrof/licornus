#include "ragdolls.h"

// Game state decides injury and recovery. The same solver as Studio owns
// bodies, released branches and contact marks. None of these affect scoring.
typedef struct {
    LcActor actor;
    float pitch;
    unsigned tick;
} ActorSample;

typedef struct Falls {
    ActorSample last[LC_PLAYERS], prior[LC_PLAYERS];
    Ragdolls dolls;
    Doll actor[LC_PLAYERS];
    fw_alloc_t *scratch;
} Falls;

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
    if (!f->scratch) {
        f->scratch = fw_alloc_create("fall poses", 16u << 20, 0);
    }
    if (!f->scratch) {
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

static fw_pose_t *sample_pose(App *a, unsigned i, const ActorSample *sample) {
    const Avatar *v = a->avatar + i;
    const LcActor *actor = &sample->actor;
    if (!actor->scale) {
        return NULL;
    }
    for (int k = 0; k < v->n; k++) {
        const Binding *b = &v->clips[k].binding;
        if (!b->clip || strcmp(b->clip->name, actor->clip)) {
            continue;
        }
        fw_model_instance_t inst = {
            .position = {actor->at.x, actor->at.y, actor->at.z}, .scale = actor->scale, .yaw = actor->yaw};
        return avatar_pose(b, actor->time, inst, sample->pitch, a->falls->scratch);
    }
    return NULL;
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
        return sample_pose(a, i, now);
    }
    fw_pose_t *pose = sample_pose(a, i, last);
    if (!pose) {
        return sample_pose(a, i, now);
    }
    ActorSample prior = f->prior[i];
    if (continuous(&prior, last)) {
        // Keep translation through clip switches and instant facing changes.
        // Differencing unrelated poses would fling limbs across the scene.
        if (strcmp(prior.actor.clip, last->actor.clip) ||
            fabsf(last->actor.time - prior.actor.time) > 4 * FW_TICK_DT ||
            cosf(last->actor.yaw - prior.actor.yaw) < .94f || fabsf(last->pitch - prior.pitch) > .35f) {
            LcVec at = prior.actor.at;
            prior = *last;
            prior.actor.at = at;
        }
        *previous = sample_pose(a, i, &prior);
    }
    return pose;
}

static void playback_forms(App *a) {
    Ragdolls *d = &a->falls->dolls;
    for (unsigned i = 0; i < a->avatars; ++i) {
        if (a->fallFrame.pose[i].count) {
            doll_form(d, a->avatar[i].rig, i, a->scene.hidden[i], -1);
        }
    }
    for (unsigned j = 0; j < a->scene.fragments && j < LC_FRAGMENTS; ++j) {
        const LcFragment *part = &a->scene.fragment[j];
        if (a->fallFrame.limb[j].count && part->player < a->avatars && part->region < LC_REGION_COUNT) {
            doll_form(d, a->avatar[part->player].rig, part->player, 0, part->region);
        }
    }
}

void falls_tick(App *a) {
    if (a->headless || (a->screen != LIVE && a->screen != HOW && a->screen != PLAYBACK)) {
        return;
    }
    LcScene *s = &a->scene;
    if (!a->falls) {
        if (!a->avatars || !(a->falls = calloc(1, sizeof *a->falls))) {
            return;
        }
    }
    Falls *f = a->falls;
    if (a->screen == PLAYBACK) {
        playback_forms(a);
        return;
    }
    Ragdolls *d = &f->dolls;
    for (unsigned i = 0; i < a->avatars; i++) {
        Doll *body = f->actor + i;
        bool falling = (s->falling & (1u << i)) != 0;
        ActorSample now = {s->actor[i], s->actorPitch[i], a->round.tick};
        const fw_pose_t *pose = NULL, *previous = NULL;
        bool release = !body->id.value && (falling || (s->separation[i].regions & ~body->missing));
        if (release && !f->scratch) {
            f->scratch = fw_alloc_create("fall poses", 16u << 20, 0);
        }
        if (f->scratch) {
            fw_alloc_reset(f->scratch);
            if (release) {
                pose = release_pose(a, i, &now, &previous);
            }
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
    }
    if (!d->world) {
        return;
    }
    FallFrame *frame = &a->fallFrame;
    memset(frame, 0, sizeof *frame);
    unsigned tick = a->round.tick;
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
    dolls_step(d, s, tick);
    for (unsigned i = 0; i < a->avatars; i++) {
        if (f->actor[i].id.value) {
            fw_ragdoll_scene_snapshot(frame->pose + i, d->world, f->actor[i].id, 1);
        }
    }
    dolls_publish(d, s, frame, tick);
}

fw_pose_t *fall_pose(const App *a, unsigned i, fw_model_instance_t *inst, fw_alloc_t *scratch) {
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
