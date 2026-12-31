#include "host.h"
#include "studio.h"
void preview(fw_game_t *g) {
    App *a = g->state;
    a->colors[0] = palette[a->profile.value[PLAYER_COLOR]];
    a->round.color[0] = a->colors[0];
    round_metals(a, a->round.metal);
    a->round.logo = a->profile.value[LOGO];
    prepare(g, 1);
}
void pause_game(fw_game_t *g, bool pause) {
    App *a = g->state;
    if (a->online) {
        if (pause && a->screen != LIVE && a->screen != COUNTDOWN) return;
        a->onlineMenu = pause;
        if (pause) { a->interrupted = a->screen; a->screen = PAUSED; }
        else { a->screen = a->interrupted; a->inputLost = false; }
        controls_clear(a);
        return; /* A local menu must never stop the room's simulation or pump. */
    }
    if (pause) {
        if (a->screen != LIVE && a->screen != COUNTDOWN) {
            return;
        }
        a->interrupted = a->screen;
        a->screen = PAUSED;
    } else {
        if (a->screen != PAUSED) {
            return;
        }
        a->screen = a->interrupted;
        a->inputLost = false;
    }
    controls_clear(a);
    pause_audio(a, pause);
    fw_game_set_paused(g, pause);
}
void leave(fw_game_t *g) {
    fw_game_set_rewind_enabled(g, false);
    if (fw_game_paused(g)) {
        fw_game_set_paused(g, false);
    }
    App *a = g->state;
    preparation_close(g);
    lc_online_close(a->online);
    a->online = NULL;
    a->onlineMenu = false;
    a->onlinePrepared = false;
    a->onlineRun = a->onlineRewarded = 0;
    a->gameBindings = (LcBindings){0};
    a->prep.reopening = false;
    prep_session_begin(&a->prep.session);
    studio_close(a);
    a->state = NULL;
    clear_candidates(a);
    for (int i = 0; i < 3; i++) {
        clear_highlight(a->reel + i);
    }
    stop_local(a);
    release(g);
    unload_packages(a);
    a->current = -1;
    a->champion = -1;
    a->page = 0;
    a->preview = -1;
    a->screen = HOME;
    a->editing = false;
    a->rebind = -1;
    a->round = (LcRound){0};
    if (g->window) {
        name_input(g, NULL);
    }
}
void reset_round(fw_game_t *g, bool practice, unsigned seed) {
    App *a = g->state;
    fw_game_set_rewind_enabled(g, false);
    clear_candidates(a);
    clear_cues(a);
    audio_stop_tracks(a);
    falls_clear(a);
    Item *i = current(a);
    unsigned count = (a->current == STUDIO_SLOT ? a->lab.bots : a->bots) + 1;
    memset(a->state, 0, i->game->state_size);
    a->round = (LcRound){.capabilities = i->capabilities,
                         .count = count,
                         .winner = -1,
                         .practice = practice,
                         .seed = seed,
                         .dt = FW_TICK_DT,
                         .audio = a->audioFrame};
    memcpy(a->round.color, a->colors, sizeof a->colors);
    round_metals(a, a->round.metal);
    a->round.logo = a->profile.value[LOGO];
    a->orbitDrag = false;
    a->roundTicks = 0;
    a->clientSand = (ClientSand){0};
    controls_clear(a);
    if (practice && i->game->practice.mode != LC_GAME_PRACTICE) {
        a->scene = (LcScene){0};
        return;
    }
    if (i->game->initialize) {
        i->game->initialize(a->state, &a->round, &a->prep.context);
    }
    draw_round(a);
}
static bool attempt(fw_game_t *g, int index) {
    App *a = g->state;
    preparation_close(g);
    if (!activate(a, index)) {
        return false;
    }
    Item *i = current(a);
    int bots = index == STUDIO_SLOT ? a->lab.bots : a->bots;
    if (bots + 1 < i->min || bots + 1 > i->max) {
        report(a, NULL, "Choose %d to %d players", i->min, i->max);
        a->screen = SETUP;
        return false;
    }
    for (int j = 0; j <= bots; j++) {
        a->colors[j] = palette[(a->profile.value[PLAYER_COLOR] + j) % 16];
    }
    if (!prepare(g, bots + 1)) {
        return false;
    }
    fw_game_set_rewind_enabled(g, false);
    a->state = history_state(g, i->game->state_size);
    if (!a->state) {
        report(a, i, "Cannot allocate round");
        return false;
    }
    start_audio(a, i);
    a->screen = HOW;
    a->timer = 0;
    preparation_open(g);
    return true;
}
// A Studio game uses the practice loop without entering matchmaking,
// changing the user's party settings, or publishing results.
void playground_back(fw_game_t *g) {
    App *a = g->state;
    leave(g);
    studio_open(g);
    Studio *s = a->studio;
    if (!s) {
        return;
    }
    s->draft = a->lab.draft;
    s->logo = a->lab.logo;
    s->layer = a->lab.layer;
    s->editingDecals = a->lab.editing;
    s->fit = a->lab.fit;
    s->tab = a->lab.tab;
    studio_action(g, ST_MODEL, a->lab.model);
    if (a->lab.finalView && s->file.existing) {
        studio_action(g, ST_FINAL, 0);
    }
    if (a->lab.clip >= 0 && a->lab.clip < s->clipCount) {
        studio_action(g, ST_CLIP, a->lab.clip);
    }
    s->firstModel = a->lab.firstModel;
    s->firstClip = a->lab.firstClip;
    s->time = lc_clamp(a->lab.time, 0, s->duration);
    s->playing = false;
    s->view = a->lab.view;
    s->view.button = 0;
    s->bones = a->lab.bones;
    s->grid = a->lab.grid;
    s->colliders = a->lab.colliders;
}

void playground_start(fw_game_t *g, int bots) {
    App *a = g->state;
    Studio *s = a->studio;
    Item *item = &a->items[STUDIO_SLOT];
    if (!*item->id || *item->error) {
        if (s) {
            SET(s->notice, "%.245s", *item->error ? item->error : "Playground unavailable");
            s->error = true;
        }
        return;
    }
    if (s) {
        a->lab.model = s->model;
        a->lab.tab = s->tab;
        a->lab.fit = s->fit;
        a->lab.clip = s->clip;
        a->lab.firstClip = s->firstClip;
        a->lab.firstModel = s->firstModel;
        a->lab.time = s->time;
        a->lab.view = s->view;
        a->lab.draft = s->draft;
        a->lab.logo = s->logo;
        a->lab.layer = s->layer;
        a->lab.editing = s->editingDecals;
        a->lab.finalView = s->finalView;
        a->lab.bones = s->bones;
        a->lab.grid = s->grid;
        a->lab.colliders = s->colliders;
    }
    a->lab.laser = a->orbitDrag = false;
    a->lab.feedback = 0;
    a->lab.camera = (fw_view_t){0};
    a->widgets.count = a->widgets.pressed = 0;
    a->scene = (LcScene){0};
    a->effectScreen = -1;
    if (in_playground(a) && a->lab.bots == bots) {
        reset_round(g, true, lc_draw(&a->prep.practiceSeed, 0x7fffffff));
        return;
    }
    leave(g);
    a->lab.bots = lc_clamp(bots, item->min - 1, item->max - 1);
    if (!attempt(g, STUDIO_SLOT)) {
        playground_back(g);
        if (a->studio) {
            SET(a->studio->notice, "Unable to start %.200s", *item->error ? item->error : item->title);
            a->studio->error = true;
        }
    }
}

void countdown(fw_game_t *g) { preparation_start(g); }
void reward_round(App *a) {
    LcRound *r = &a->round;
    Item *i = current(a);
    unsigned winners = a->online ? 0 : lc_winners(r);
    for (unsigned j = 0; j < r->count && j < LC_PLAYERS; ++j) {
        if (winners & (1u << j)) {
            if (++a->wins[j] >= a->target && a->party && a->champion < 0) {
                a->champion = (int)j;
            }
        }
    }
    unsigned local = r->routedInputs ? r->localPlayer : 0;
    if (local < LC_PLAYERS && (r->badges & (1u << local))) {
        Profile *p = &a->profile;
        for (int j = 0; j < p->unlocked; j++) {
            if (!strcmp(p->award[j].id, i->id)) {
                return;
            }
        }
        if ((unsigned)p->unlocked < ARRAY(p->award)) {
            SET(p->award[p->unlocked].id, "%s", i->id);
            SET(p->award[p->unlocked].title, "%s", i->badge);
            SET(p->award[p->unlocked].description, "%s", i->description);
            p->unlocked++;
            save(a);
        }
    }
}
static bool eligible(App *a, int k) {
    Item *i = &a->items[k];
    return i->pool && !i->error[0] && i->min <= a->bots + 1 && i->max >= a->bots + 1;
}
static int selection(App *a, int *out, int max) {
    int list[CAP], n = 0;
    for (int j = 0; j < a->total; j++) {
        if (eligible(a, j) && (!a->items[j].played || a->mode == 2)) {
            list[n++] = j;
        }
    }
    if (!n) {
        for (int j = 0; j < a->total; j++) {
            a->items[j].played = false;
            if (eligible(a, j)) {
                list[n++] = j;
            }
        }
    }
    int count = 0;
    while (n && count < max) {
        unsigned k = pick(a, n);
        out[count++] = list[k];
        list[k] = list[--n];
    }
    return count;
}
void start(fw_game_t *g, int index) {
    App *a = g->state;
    if (attempt(g, index)) {
        return;
    }
    // Mark only the failing package unavailable. Keep this party's wins and reel.
    if (a->party) {
        for (int k = 0; k < a->total; k++) {
            if (!selection(a, &index, 1)) {
                break;
            }
            if (attempt(g, index)) {
                return;
            }
        }
    }
    if (a->screen != SETUP) {
        a->screen = BROWSE;
    }
}
void series(fw_game_t *g) {
    App *a = g->state;
    prep_session_begin(&a->prep.session);
    clear_candidates(a);
    for (int j = 0; j < 3; j++) {
        clear_highlight(&a->reel[j]);
    }
    memset(a->wins, 0, sizeof a->wins);
    a->champion = -1;
    for (int k = 0; k < a->total; k++) {
        a->items[k].played = false;
    }
    int index = a->current;
    if (a->party && !selection(a, &index, 1)) {
        report(a, NULL, "Select a playable game for this roster");
        return;
    }
    start(g, index);
}
void choose(fw_game_t *g, int slot) {
    App *a = g->state;
    if (slot < 0 || slot >= a->choices) {
        return;
    }
    // One ticket per competitor, then draw one ticket uniformly.
    int votes[LC_PLAYERS] = {slot};
    for (int k = 1; k <= a->bots; k++) {
        votes[k] = pick(a, a->choices);
    }
    int selected = a->ballot[votes[pick(a, a->bots + 1)]];
    if (selected < 0 && !selection(a, &selected, 1)) {
        leave(g);
        return;
    }
    start(g, selected);
}
void after(App *a) {
    if (a->champion >= 0) {
        a->screen = CHAMPION;
        return;
    }
    a->choices = selection(a, a->ballot, a->mode ? 3 : 1);
    if (!a->choices) {
        report(a, NULL, "No eligible games left");
        a->screen = SETUP;
        return;
    }
    if (a->mode) {
        a->ballot[a->choices++] = -1;
    }
    bool present = false;
    for (int k = 0; k < a->choices; k++) {
        if (a->ballot[k] == a->current) {
            present = true;
        }
    }
    if (!present && a->rematch && eligible(a, a->current)) {
        a->ballot[a->choices++] = a->current;
    }
    a->screen = BALLOT;
}
void draw_round(App *a) {
    memset(&a->scene, 0, sizeof a->scene);
    draw_with_falls(current(a)->game, a->state, &a->round, &a->scene, fall_motion(a));
    if (current(a)->sandEvents) {
        sand_present(&a->clientSand, &a->scene);
    }
    if (a->scene.boxes > LC_BOXES) {
        a->scene.boxes = LC_BOXES;
    }
}
void sample_round(App *a) {
    controls_refresh(a);
    LcRound *r = &a->round;
    Item *i = current(a);
    bool stepped = r->winner == -1;
    if (stepped) {
        r->sound[0] = 0;
        r->sources = r->loops = 0;
        step_with_falls(i->game, a->state, r, fall_motion(a));
        r->tick++;
        r->time = r->tick * r->dt;
    }
    controls_consume(a);
    draw_round(a);
    if (stepped) {
        round_sounds(a);
        submit_cues(a);
    }
    if (a->scene.boxes > LC_BOXES) {
        a->scene.boxes = LC_BOXES;
    }
}
void update(fw_game_t *g, bool paused) {
    App *a = g->state;
    // Menu updates still run while Fieldwork suspends simulation and the track.
    a->clock++;
    if (a->online) {
        online_update_app(g);
        return;
    }
    if (a->testing) {
        script_step(g);
    }
    if (paused) {
        return;
    }
    preparation_surface(g);
    tick_cues(a);
    if (a->screen == HOW || a->screen == COUNTDOWN || a->screen == LIVE) {
        audio_tick(a);
    }
    switch (a->screen) {
    case STUDIO:
        studio_tick(g);
        break;
    case HOME:
    case CLOSET: {
        LcScene *s = &a->scene;
        *s = (LcScene){0};
        if (a->screen == HOME) {
            lc_camera(s, 0, 1, 3, 0, 0, .72f);
            break;
        }
        lc_camera(s, -1.06f, 1.23f, 3.8f, 0, -.07f, .72f);
        lc_actor(s, 0, 0, 0, 0, 0, "idle", a->clock * FW_TICK_DT);
        if (a->preview >= 0 && current(a) && current(a)->game->preview) {
            current(a)->game->preview(&a->round, s);
        }
        if (!a->previewView.zoom) {
            a->previewView = (Orbit){.zoom = 1};
        }
        Orbit v = a->previewView;
        float basePitch = s->pitch;
        v.pitch += basePitch;
        float dist = s->eye.z / cosf(s->pitch);
        orbit_view(&v, s, fw_vec3(0, s->eye.y + sinf(s->pitch) * dist, 0), dist, s->eye.x, s->fov);
        if (v.button == 1) {
            a->previewView.pitch = v.pitch - basePitch;
        }
        a->previewView.y = v.y;
        LcBox *wall = lc_box(s, 6 * sinf(v.yaw), 2, -6 * cosf(v.yaw), 48, 40, .08f, 0x414859);
        if (wall) {
            wall->yaw = -v.yaw;
        }
        lc_box(s, 0, -.12f, 0, 80, .2f, 80, 0x343a47);
        break;
    }
    case HOW:
        preparation_practice(g);
        break;
    case COUNTDOWN:
        preparation_tick(g);
        break;
    case LIVE:
        capture_highlight(a);
        if (a->round.winner != -1) {
            audio_stop_tracks(a);
            reward_round(a);
            a->sessionTab = a->party;
            current(a)->played = true;
            a->play = -1;
            a->frame = 0;
            a->screen = a->best.frames ? PLAYBACK : RESULT;
            if (lc_winners(&a->round) & 1) {
                play_feedback(a, a->win);
            }
        } else {
            sample_round(a);
            a->roundTicks++;
        }
        break;
    case PLAYBACK: {
        Highlight *h = a->play < 0 ? &a->best : &a->reel[a->play];
        if (a->frame < h->frame_count) {
            if (h->falls) {
                a->fallFrame = h->falls[a->frame];
            } else {
                memset(&a->fallFrame, 0, sizeof a->fallFrame);
            }
            replay_scene(&a->scene, h->frames, h->sand, a->frame++);
            break;
        }
        if (a->play >= 0 && a->play < 2 && a->reel[a->play + 1].frames) {
            a->frame = 0;
            a->current = a->reel[++a->play].index;
            if (!prepare(g, a->bots + 1)) {
                skip(a);
            }
        } else {
            skip(a);
        }
        break;
    }
    default:
        break;
    }
    falls_tick(a);
    particle_frame(g);
    // Publish only complete, playable ticks. Pause retains this round's history.
    fw_game_set_rewind_enabled(
        g, (a->screen == LIVE || (a->screen == HOW && a->round.inputActive &&
                                  current(a)->game->practice.mode == LC_GAME_PRACTICE)) &&
               a->round.tick > 0);
}
