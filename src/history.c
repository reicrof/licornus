#include "ragdolls.h"
#include <stddef.h>

// One Fieldwork world per host. Only simulation data crosses a jump. The
// package, renderer, UI, audio devices and persistent profile stay live.
typedef struct {
    fw_world_ref_t state, effectTick, markTick;
    size_t capacity;
    fw_ragdoll_scene_t *physics;
    LcRound round;
    LcScene scene;
    LcAudioCommand trackPlan[LC_AUDIO_TRACKS];
    bool trackFinished[LC_AUDIO_TRACKS];
    FallFrame frame;
    FallHistory falls;
    PendingCue pending[LC_PENDING_CUES];
    unsigned pendingCount, seed, markSequence;
    int timer, roundTicks, capturedRank;
} RoundWorld;

bool history_init(fw_game_t *g) {
    App *a = g->state;
    a->level = g->level;
    fw_game_set_rewind_enabled(g, false);
    RoundWorld *w = fw_world_new(g->level, RoundWorld);
    if (!w || !fw_world_watch_pointer(g->level, w->physics)) {
        return false;
    }
    fw_world_set_root(g->level, w);
    return true;
}

void history_shutdown(fw_game_t *g) {
    RoundWorld *w = fw_world_root(g->level);
    if (w && w->physics) {
        fw_ragdoll_destroy(w->physics);
    }
}

// Allocate on first use. The same scene serves successive rounds, even
// when the host changes packages and drops all the old rig bindings.
fw_ragdoll_scene_t *history_physics(fw_alloc_t *level) {
    RoundWorld *w = fw_world_root(level);
    if (!w->physics) {
        w->physics = floor_world(level);
    }
    return w->physics;
}

void *history_state(fw_game_t *g, size_t size) {
    RoundWorld *w = fw_world_root(g->level);
    if (!w->capacity || size > w->capacity) {
        // Geometric growth bounds space across unlimited game switches.
        // Preserve calloc alignment even for installed native modules.
        size_t capacity = 256, mask = _Alignof(max_align_t) - 1;
        while (capacity < size) {
            capacity *= 2;
        }
        void *block = fw_world_alloc(g->level, 1, capacity + mask);
        if (!block) {
            return NULL;
        }
        void *aligned = (void *)(((uintptr_t)block + mask) & ~mask);
        w->state = fw_world_ref(g->level, aligned);
        w->capacity = capacity;
    }
    return fw_world_resolve(g->level, w->state);
}

void history_save(fw_game_t *g, void *root) {
    RoundWorld *w = root;
    const App *a = g->state;
    w->effectTick = fw_world_ref(g->level, a->effectTick);
    w->markTick = fw_world_ref(g->level, a->markTick);
    w->markSequence = a->markSequence;
    w->seed = a->seed;
    w->timer = a->timer;
    w->roundTicks = a->roundTicks;
    w->capturedRank = a->best.rank;
    w->round = a->round;
    w->scene = a->scene;
    memcpy(w->trackPlan, a->trackPlan, sizeof w->trackPlan);
    memcpy(w->trackFinished, a->trackFinished, sizeof w->trackFinished);
    w->frame = a->fallFrame;
    falls_save(a, &w->falls);
    w->pendingCount = a->pendingCount;
    memcpy(w->pending, a->pending, w->pendingCount * sizeof *w->pending);
}

void history_restore(fw_game_t *g, void *root) {
    const RoundWorld *w = root;
    App *a = g->state;
    a->level = g->level;
    a->effectTick = fw_world_resolve(g->level, w->effectTick);
    a->markTick = fw_world_resolve(g->level, w->markTick);
    if (!a->state) {
        return;
    }
    a->state = fw_world_resolve(g->level, w->state);
    a->markSequence = w->markSequence;
    a->effectScreen = a->screen;
    a->effectGame = a->current;
    a->seed = w->seed;
    a->timer = w->timer;
    a->roundTicks = w->roundTicks;
    a->round = w->round;
    a->scene = w->scene;
    sand_restore(&a->clientSand, &a->scene);
    audio_stop_tracks(a);
    memcpy(a->trackPlan, w->trackPlan, sizeof a->trackPlan);
    memcpy(a->trackFinished, w->trackFinished, sizeof a->trackFinished);
    a->audioFrame = w->round.audio;
    audio_restore(a);
    a->fallFrame = w->frame;
    falls_restore(a, &w->falls, w->physics);
    clear_cues(a);
    a->pendingCount = w->pendingCount;
    memcpy(a->pending, w->pending, w->pendingCount * sizeof *w->pending);
    rewind_highlight(a);
    // A deep jump can predate all retained clips. Do not mislabel the
    // restored frame as a much older play. Wait for a new nomination.
    if (!a->best.frames) {
        a->best.rank = w->capturedRank;
    }
    restore_controls(g);
    a->lab.feedback = 0;
    a->widgets.pressed = 0;
}
