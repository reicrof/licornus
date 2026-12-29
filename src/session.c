#include "host.h"
#include "studio.h"
static const int keys[] = {FW_KEY_SPACE, FW_KEY_A,    FW_KEY_D,     FW_KEY_W,  FW_KEY_S,   FW_KEY_F,
                           FW_KEY_R,     FW_KEY_LEFT, FW_KEY_RIGHT, FW_KEY_UP, FW_KEY_DOWN};
void load(App *a) {
    Profile *p = &a->profile;
    *p = (Profile){.signature = "LIC01",
                   .name = "Player",
                   .music = 5,
                   .effects = 7,
                   .value = {[HAIR] = 21,
                             [SKIN] = 1,
                             [EYES] = 14,
                             [HAIR_COLOR] = 13,
                             [METAL1] = 11,
                             [METAL2] = 15,
                             [FABRIC1] = 10,
                             [FABRIC2] = 2,
                             [LEATHER1] = 13,
                             [LEATHER2] = 9,
                             [MISC] = 7,
                             [LOGO_SIZE] = 2,
                             [LOGO_COLOR] = 1}};
    memcpy(p->keys, keys, sizeof keys);
    const char *custom = getenv("LICORNUS_PROFILE");
    if (custom) {
        SET(a->save, "%s", custom);
    } else if (!a->testing) {
        char *dir = SDL_GetPrefPath("licornus", "licornus");
        if (dir) {
            SET(a->save, "%sprofile.sav", dir);
            SDL_free(dir);
        }
    }
    if (!*a->save) {
        return;
    }
    size_t n;
    Profile *q = lc_read(a->save, &n);
    if (q && n == sizeof *q && !memcmp(q->signature, p->signature, 8) && q->theme >= 0 && q->theme < 8 &&
        q->unlocked >= 0 && q->unlocked <= CAP && q->music >= 0 && q->music <= 10 && q->effects >= 0 &&
        q->effects <= 10) {
        q->name[47] = 0;
        for (int i = 0; i < FIELDS; i++) {
            if (q->value[i] < 0 || q->value[i] >= limits[i]) {
                q->value[i] = p->value[i];
            }
        }
        for (int i = 0; i < q->unlocked; i++) {
            q->award[i].id[47] = 0;
            q->award[i].title[63] = 0;
            q->award[i].description[127] = 0;
        }
        *p = *q;
    }
    free(q);
}
void save(App *a) {
    if (!*a->save) {
        return;
    }
    char tmp[800];
    SET(tmp, "%s.tmp", a->save);
    FILE *f = fopen(tmp, "wb");
    if (f) {
        bool ok = fwrite(&a->profile, sizeof a->profile, 1, f) == 1;
        if (!fclose(f) && ok && SDL_RenamePath(tmp, a->save)) {
            return;
        }
    }
    report(a, NULL, "Could not save the player profile");
}
void audio_change(App *a) {
    if (a->localAudio) {
        fw_audio_bus_gain(a->localAudio, 1, a->profile.music * .1f);
    }
    if (a->audio) {
        fw_audio_bus_gain(a->audio, 0, a->profile.music * .1f);
        fw_audio_bus_gain(a->audio, 1, a->profile.effects * .1f);
    }
}
static void play(App *a, const fw_audio_clip_t *sound) {
    if (sound && a->audio) {
        fw_audio_play(a->audio, 1, sound, .72f, false);
    }
}
static void clear_highlight(Highlight *h) {
    free(h->frames);
    *h = (Highlight){0};
}
static void stop_local(App *a) {
    if (a->localAudio) {
        fw_audio_close(a->localAudio);
    }
    memset(a->effects, 0, sizeof a->effects);
    a->localAudio = NULL;
    a->localSound = a->localMusic = NULL;
    if (a->audio && a->song) {
        fw_audio_voice_gain(a->audio, a->song, .24f, 300);
    }
}
void preview(fw_game_t *g) {
    App *a = g->state;
    a->colors[0] = palette[a->profile.value[PLAYER_COLOR]];
    a->round.color[0] = a->colors[0];
    a->round.metal[0] = palette[a->profile.value[METAL1]];
    a->round.metal[1] = palette[a->profile.value[METAL2]];
    a->round.logo = a->profile.value[LOGO];
    prepare(g, 1);
}
void leave(fw_game_t *g) {
    App *a = g->state;
    studio_close(a);
    free(a->state);
    a->state = NULL;
    clear_highlight(&a->best);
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
        fw_game_text_input(g, NULL);
    }
}
static void reset_round(App *a, bool practice) {
    Item *i = current(a);
    unsigned count = a->bots + 1;
    memset(a->state, 0, i->game->state_size);
    a->round = (LcRound){
        .count = count, .winner = -1, .practice = practice, .seed = pick(a, 0x7fffffff), .dt = FW_TICK_DT};
    memcpy(a->round.color, a->colors, sizeof a->colors);
    for (int j = 0; j < 2; j++) {
        a->round.metal[j] = palette[a->profile.value[METAL1 + j]];
    }
    a->round.logo = a->profile.value[LOGO];
    a->roundTicks = 0;
}
static bool attempt(fw_game_t *g, int index) {
    App *a = g->state;
    if (!activate(a, index)) {
        return false;
    }
    Item *i = current(a);
    if (a->bots + 1 < i->min || a->bots + 1 > i->max) {
        report(a, NULL, "Choose %d to %d players", i->min, i->max);
        a->screen = SETUP;
        return false;
    }
    for (int j = 0; j <= a->bots; j++) {
        a->colors[j] = palette[(a->profile.value[PLAYER_COLOR] + j) % 16];
    }
    if (!prepare(g, a->bots + 1)) {
        return false;
    }
    free(a->state);
    a->state = calloc(1, i->game->state_size + 1);
    if (!a->state) {
        report(a, i, "Cannot allocate round");
        return false;
    }
    stop_local(a);
    char file[620];
    SET(file, "%s/assets/audio/action.wav", i->dir);
    SDL_PathInfo stat;
    char music[620];
    SET(music, "%s/assets/audio/music.ogg", i->dir);
    bool extra = false;
    for (int k = 0; k < i->effectCount; k++) {
        char local[650];
        SET(local, "%s/assets/audio/%s.wav", i->dir, i->effects[k]);
        if (strcmp(i->effects[k], "tap") || SDL_GetPathInfo(local, &stat)) {
            extra = true;
        }
    }
    if (a->audio && (extra || SDL_GetPathInfo(file, &stat) || SDL_GetPathInfo(music, &stat))) {
        unsigned budget[2] = {4, 1};
        a->localAudio = fw_audio_open(budget, 2);
        if (a->localAudio) {
            for (int k = 0; k < i->effectCount; k++) {
                char path[650];
                SET(path, "%s/assets/audio/%s.wav", i->dir, i->effects[k]);
                if (!SDL_GetPathInfo(path, &stat)) {
                    if (!strcmp(i->effects[k], "tap")) {
                        continue;
                    }
                    SET(path, "assets/audio/%s.wav", i->effects[k]);
                }
                a->effects[k] = fw_audio_load(a->localAudio, path);
                if (!a->effects[k] && i->requiredEffect[k]) {
                    report(a, i, "Cannot load sound %.130s", path);
                    stop_local(a);
                    return false;
                }
            }
            if (SDL_GetPathInfo(file, &stat)) {
                a->localSound = fw_audio_load(a->localAudio, file);
            }
            if (SDL_GetPathInfo(music, &stat)) {
                a->localMusic = fw_audio_load(a->localAudio, music);
            }
            if (a->localMusic) {
                fw_audio_voice_gain(a->audio, a->song, 0, 300);
                fw_audio_play(a->localAudio, 1, a->localMusic, .27f, true);
            }
            audio_change(a);
        }
    }
    reset_round(a, true);
    a->screen = HOW;
    a->timer = 0;
    return true;
}
void countdown(App *a) {
    reset_round(a, false);
    a->timer = 3 * RATE;
    a->screen = COUNTDOWN;
    play(a, a->start);
}
static void reward(App *a) {
    LcRound *r = &a->round;
    Item *i = current(a);
    if (r->winner >= 0 && r->winner < (int)r->count) {
        if (++a->wins[r->winner] >= a->target && a->party) {
            a->champion = r->winner;
        }
    }
    if (r->badges & 1) {
        Profile *p = &a->profile;
        for (int j = 0; j < p->unlocked; j++) {
            if (!strcmp(p->award[j].id, i->id)) {
                return;
            }
        }
        if (p->unlocked < CAP) {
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
    clear_highlight(&a->best);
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
void record(const fw_game_t *g, const fw_simulation_track_t *track, void *dst) {
    const App *a = g->state;
    if (track == a->track && a->screen == LIVE) {
        memcpy(dst, &a->scene, sizeof a->scene);
    }
}
// Copy candidates while their samples remain in Fieldwork's bounded track.
static void capture(App *a) {
    if (!a->track || a->round.rank <= a->best.rank || !a->roundTicks) {
        return;
    }
    fw_track_range_t range = fw_track_range(a->track);
    if (range.first > range.last) {
        return;
    }
    unsigned length = a->roundTicks < 180 ? a->roundTicks : 180;
    if (range.last - range.first + 1 > length) {
        range.first = range.last - length + 1;
    }
    Highlight h = {.rank = a->round.rank, .index = a->current};
    h.frames = malloc(sizeof(LcScene) * length);
    if (!h.frames) {
        return;
    }
    h.frame_count = fw_track_copy(a->track, range, h.frames, sizeof(LcScene) * length);
    if (!h.frame_count) {
        free(h.frames);
        return;
    }
    SET(h.label, "%s   /   %s", current(a)->title, a->round.event);
    clear_highlight(&a->best);
    a->best = h;
}
static void retain(App *a) {
    if (a->party && a->best.frames) {
        for (int j = 0; j < 3; j++) {
            if (a->best.rank > a->reel[j].rank) {
                Highlight tmp = a->reel[j];
                a->reel[j] = a->best;
                a->best = tmp;
            }
        }
    }
    clear_highlight(&a->best);
}
void skip(App *a) {
    if (a->play < 0) {
        retain(a);
        a->screen = RESULT;
    } else {
        a->screen = CHAMPION;
    }
}
static void sample(App *a) {
    LcRound *r = &a->round;
    Item *i = current(a);
    if (r->winner == -1) {
        r->sound[0] = 0;
        i->game->step(a->state, r);
        if (*r->sound) {
            const fw_audio_clip_t *effect = a->localSound;
            for (int k = 0; k < i->effectCount; k++) {
                if (!strcmp(r->sound, i->effects[k]) && a->effects[k]) {
                    effect = a->effects[k];
                }
            }
            if (effect) {
                fw_audio_play(a->localAudio, 0, effect, a->profile.effects * .09f, false);
            } else {
                play(a, a->tap);
            }
        }
        r->tick++;
        r->time = r->tick * r->dt;
    }
    r->pressed = r->released = 0;
    memset(&a->scene, 0, sizeof a->scene);
    i->game->draw(a->state, r, &a->scene);
    if (a->scene.boxes > LC_BOXES) {
        a->scene.boxes = LC_BOXES;
    }
}
void update(fw_game_t *g, bool paused) {
    App *a = g->state;
    if (paused) {
        return;
    }
    a->clock++;
    if (a->testing) {
        script_step(g);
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
            break;
        }
        lc_camera(s, -1.06f, 1.23f, 3.8f, 0, -.07f, .72f);
        lc_box(s, 0, 1, -1.35f, 14, 7, .1f, 0x26345e);
        for (int k = 0; k < 12; k++) {
            float x = cosf(k * .5236f), z = sinf(k * .5236f);
            lc_box(s, x * 1.6f, .32f, z * 1.6f, .04f, .65f, .04f, a->colors[0]);
        }
        lc_box(s, 0, -.1f, 0, 2, .2f, 2, 0x283557);
        lc_actor(s, 0, 0, 0, 0, a->turn, "idle", a->clock * FW_TICK_DT);
        if (a->preview >= 0 && current(a) && current(a)->game->preview) {
            current(a)->game->preview(&a->round, s);
        }
        break;
    }
    case HOW:
        sample(a);
        if (a->round.winner != -1 && ++a->timer > RATE) {
            reset_round(a, true);
            a->timer = 0;
        }
        break;
    case COUNTDOWN:
        if (a->timer == RATE || a->timer == 2 * RATE) {
            play(a, a->start);
        }
        if (--a->timer <= 0) {
            a->screen = LIVE;
            a->round.pressed = 0;
            a->round.released = 0;
        }
        break;
    case LIVE:
        capture(a);
        if (a->round.winner != -1) {
            reward(a);
            current(a)->played = true;
            a->play = -1;
            a->frame = 0;
            a->screen = a->best.frames ? PLAYBACK : RESULT;
            if (a->round.winner == 0) {
                play(a, a->win);
            }
        } else {
            sample(a);
            a->roundTicks++;
        }
        break;
    case PLAYBACK: {
        Highlight *h = a->play < 0 ? &a->best : &a->reel[a->play];
        if (a->frame < h->frame_count) {
            a->scene = h->frames[a->frame++];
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
}
