#include <licornus/game.h>
#include "sounds.h"

enum Signal { GREEN, TURN, CHARGE, RED, FADE, RETURN };
enum { FINISH = 110, ROCKS = 120, WALLS = 13 };
static const float guardDistance = FINISH + 3.5f;
static const float blastRadius = 8, fuseSeconds = 3;
enum Attack { NONE, THROW_BOMB, POUND, FEINT };
typedef struct {
    float x, d;
} Point;
typedef struct {
    enum Reward { EMPTY, SHELL, PEEL, WOOFER, BLUE } held;
    float useAt, releaseAt, recovery;
    Point aim;
    LcCharacter body;
    unsigned torsoHits;
    float bloodLoss, safeUntil, hitUntil;
    LcVec hit;
    unsigned headHits, hitTick;
    float react, respawn, startX;
    bool laser;
    unsigned wave;
    int faults, rock;
    bool outside, useItem;
    LcGait gait;
} Runner;
typedef struct {
    Point at;
    float width, height;
    float broken;
    enum { STONE, BOARD, POST } material;
} Wall;
enum { PRIZES = 10, OBJECTS = 32 };
typedef struct {
    Point at;
    float until;
    unsigned pickupTick;
} Prize;
typedef struct {
    enum Reward kind;
    Point at, dir;
    float since, dive;
    unsigned owner, target, hit, bounces;
    bool clear;
} Object;
typedef struct {
    unsigned shotSeed;
    LcSand sand;
    LcSandBlast blast;
    LcSandTracks tracks;
    Prize prizes[PRIZES];
    Object objects[OBJECTS];
    unsigned itemSeed;
    Runner runner[LC_PLAYERS];
    Wall walls[WALLS];
    unsigned wallCount, waves;
    enum Attack attack;
    float launch, impact, feint;
    int nextBeep;
    bool thrown, feintRight, flip, clockwise;
    RaceAudio audio;
    Point rock[ROCKS], bomb;
    float until, since, fuse;
    unsigned target;
    enum Signal signal;
} Race;
typedef LcIntent Intent;

static void trip(Race *c, Runner *p, LcRound *r);
#include "items.h"

static float spawn(unsigned i, unsigned count) {
    // Put the local player near the middle regardless of roster size.
    return 3 * ((int)((i + count / 2) % count) - .5f * (count - 1));
}

static void initialize(Race *c, LcRound *r) {
    c->sand = (LcSand){.center = {0, 0, -58}, .width = 128};
    c->shotSeed = r->seed ^ 0x40f58c33u;
    c->until = 1.5f + lc_rand(r, 2001) * .001f;
    unsigned slots[LC_PLAYERS], spawnSeed = r->seed ^ 0x48de712;
    lc_shuffle(&spawnSeed, slots, r->count);
    for (unsigned i = 0; i < r->count; i++) {
        Runner *p = &c->runner[i];
        p->startX = spawn(slots[i], r->count);
        p->body = lc_character_spawn((LcVec){p->startX, 0, 0}, r->capabilities);
        p->body.speed = i ? 4.45f + lc_rand(r, 551) * .001f : 5;
        p->rock = -1;
    }
    for (int k = 0; k < ROCKS; k++) {
        c->rock[k] = (Point){-29 + 6 * (k % 10) + lc_rand(r, 450) * .01f,
                             5.8f + 8.67f * (k / 10) + lc_rand(r, 802) * .01f};
    }
    unsigned seed = r->seed ^ 0x391a857;
    unsigned full = 3 + lc_draw(&seed, 2);
    unsigned stones = full + 2 + lc_draw(&seed, 2);
    for (unsigned i = 0; i < stones; i++) {
        for (int attempt = 0; attempt < 256; attempt++) {
            Wall wall = {.width = 4 + lc_draw(&seed, 301) * .01f, .height = i < full ? 2.2f : 1.1f};
            float t = lc_draw(&seed, 10000) * .0001f;
            float d = !i         ? FINISH * .5f - .35f
                      : i < full ? 11 + 43 * (i - 1 + t) / (full - 1)
                                 : 11 + 98 * t;
            wall.at = (Point){-26 + lc_draw(&seed, 5201) * .01f, d};
            bool clear = true;
            for (int j = 0; j < ROCKS; j++) {
                Point q = c->rock[j];
                if (fabsf(q.x - wall.at.x) < wall.width * .5f + .6f && fabsf(q.d - d) < 1) {
                    clear = false;
                }
            }
            for (unsigned j = 0; j < c->wallCount; j++) {
                Point q = c->walls[j].at;
                if (hypotf(q.x - wall.at.x, q.d - d) < 10) {
                    clear = false;
                }
            }
            if (clear) {
                c->walls[c->wallCount++] = wall;
                break;
            }
        }
    }
    int side = lc_draw(&seed, 2) ? 1 : -1;
    unsigned boards = 1 + lc_draw(&seed, 2);
    for (unsigned b = 0; b < boards; b++, side = -side) {
        for (int attempt = 0; attempt < 256; attempt++) {
            float x = side * (15 + lc_draw(&seed, 901) * .01f), d = 44 + lc_draw(&seed, 2201) * .01f;
            bool clear = true;
            for (unsigned j = 0; j < c->wallCount; j++) {
                Wall w = c->walls[j];
                if (fabsf(w.at.d - d) < 4 && fabsf(w.at.x - x) < 6.5f + w.width * .5f) {
                    clear = false;
                }
            }
            if (!clear) {
                continue;
            }
            c->walls[c->wallCount++] = (Wall){.at = {x, d}, .width = 10, .height = 2.2f, .material = BOARD};
            for (int sign = -1; sign <= 1; sign += 2) {
                c->walls[c->wallCount++] =
                    (Wall){.at = {x + 4 * sign, d}, .width = .55f, .height = 1.2f, .material = POST};
            }
            break;
        }
    }
    place_prizes(c, r->seed);
    c->audio.seed = r->seed ^ 0x27a11fu;
    // Practice always offers a throw without requiring the first random pickup.
    if (r->practice) {
        c->runner[0].held = SHELL;
    }
}
static void initialize_round(void *data, LcRound *r, const LcPregameContext *context) {
    const LcSettings *settings = &context->settings;
    (void)settings;
    initialize(data, r);
}
#include "attacks.h"

static Intent bot(const Race *c, const Runner *p, const LcRound *r) {
    bool go = (c->signal == GREEN && r->time >= p->react) || (c->signal == TURN && r->time < p->react);
    if (!go) {
        return (Intent){0};
    }
    Intent input = {.d = 1, .jump = p->body.down != 0};
    for (int j = 0; j < ROCKS; j++) {
        Point q = c->rock[j];
        if (fabsf(q.x - p->body.x) < .67f && q.d > p->body.distance && q.d < p->body.distance + 1.25f) {
            input.jump = true;
        }
    }
    if (c->fuse > r->time && fabsf(c->bomb.x - p->body.x) < 7 && fabsf(c->bomb.d - p->body.distance) < 8) {
        input.x = p->body.x > c->bomb.x ? 1 : -1;
        input.sprint = c->until - r->time > 1.4f;
    }
    for (unsigned j = 0; j < c->wallCount; j++) {
        const Wall *w = &c->walls[j];
        float dx = p->body.x - w->at.x, gap = w->at.d - p->body.distance;
        if (!w->broken && gap > 0 && gap < 4.5f && fabsf(dx) < w->width * .5f + .65f) {
            input.x = dx > 0 ? 1 : -1;
        }
    }
    for (unsigned j = 0; j < c->waves; j++) {
        float gap = hypotf(p->body.x, guardDistance - p->body.distance) - wave_radius(c, j, r->time + .19f);
        if (gap > 0 && gap < 3) {
            input.jump = true;
        }
    }
    if (!p->body.down && p->body.ready <= r->time && c->until - r->time > 1.8f && !input.jump) {
        input.sprint = true;
    }
    return input;
}

static void interrupted(Race *c, Runner *p, LcRound *r) {
    float now = r->time;
    if (hypotf(p->body.x - c->runner->body.x, p->body.distance - c->runner->body.distance) < 9 &&
        lc_cooldown(&c->audio.nextFall, now, .5f)) {
        lc_sound(r, "fall");
    }
    p->releaseAt = p->recovery = 0;
}

static void trip(Race *c, Runner *p, LcRound *r) {
    if (lc_character_trip(&p->body, r->time)) {
        interrupted(c, p, r);
    }
}

static void caught(Race *c, LcRound *r, unsigned i, bool laser) {
    Runner *p = c->runner + i;
    p->laser = laser;
    p->respawn = r->time + .7f;
    p->faults++;
    p->body.moving = false;
    p->body.down = p->body.rise = p->body.impact = p->body.sprint = p->releaseAt = p->recovery = 0;
    lc_highlight(r, i,
                 laser                 ? "Caught by the guard"
                 : p->bloodLoss >= 100 ? "Bled out"
                                       : "Inside the blast",
                 laser ? 37 : 43);
    penalty_audio(&c->audio, r, laser, c->signal == RED);
}

#include "injuries.h"

static Intent local_intent(Runner *p, LcInput input) {
    p->useItem = p->held && lc_take_press(&input, THROW | RECALL);
    return lc_player_intent(input);
}

static void course_bounds(Race *c, LcRound *r, unsigned i) {
    Runner *p = c->runner + i;
    float x = lc_clamp(p->body.x, -29.6f, 29.6f), d = lc_clamp(p->body.distance, 0, FINISH);
    for (unsigned j = 0; j < c->wallCount; j++) {
        Wall *w = &c->walls[j];
        if (p->body.y < w->height) {
            separate_wall(w, &x, &d, .45f, .8f);
        }
    }
    p->body.x = lc_clamp(x, -29.6f, 29.6f);
    p->body.distance = lc_clamp(d, 0, FINISH);
    // Wait for the entire body to clear the spawn line before retriggering.
    if (p->outside ? p->body.distance <= 5.55f : p->body.distance >= 6.45f) {
        p->outside = !p->outside;
        if (!i) {
            lc_sound(r, "barrier");
        }
    }
}

static bool prepare_move(Race *c, LcRound *r, LcRoster *team, unsigned i) {
    Intent in = team->input[i];
    Runner *p = c->runner + i;
    float now = r->time;
    if (p->respawn) {
        if (now < p->respawn) {
            return false;
        }
        float start = p->startX;
        bool free = false;
        for (unsigned k = 0; k < 80 && !free; k++) {
            start = p->startX + (k % 2 ? -1 : 1) * .8f * ((k + 1) / 2);
            free = fabsf(start) < 29.6f;
            for (unsigned j = 0; j < r->count; j++) {
                if (i != j && !c->runner[j].respawn &&
                    hypotf(c->runner[j].body.x - start, c->runner[j].body.distance) < .75f) {
                    free = false;
                }
            }
        }
        if (!free) {
            return false;
        }
        float speed = p->body.speed;
        *p = (Runner){.body = lc_character_spawn((LcVec){start, 0, 0}, r->capabilities),
                      .startX = p->startX,
                      .faults = p->faults,
                      .rock = -1};
        p->body.speed = speed;
    }
    p->bloodLoss += drain(p) * r->dt;
    if (p->bloodLoss >= 100) {
        caught(c, r, i, false);
        return false;
    }
    bool protected = !p->outside && p->body.distance <= 6.45f;
    bool watched = !protected && c->signal == RED && now >= p->safeUntil;
    for (unsigned k = 0; k < c->waves; k++) {
        float radius = wave_radius(c, k, now);
        float dist = hypotf(p->body.x, guardDistance - p->body.distance);
        if (radius > 0 && fabsf(radius - dist) < .56f && !(p->wave & (1u << k))) {
            p->wave |= 1u << k;
            if (!protected && p->body.y < .35f && !p->body.down &&
                !wave_blocked(c, k, p->body.x, p->body.distance)) {
                trip(c, p, r);
                if (!i) {
                    lc_sound(r, "trip");
                }
            }
        }
    }
    bool throwing = lc_character_can(&p->body, LC_THROW) && (p->releaseAt || (p->held && p->useItem));
    if (p->held || p->releaseAt || p->recovery > now) {
        in.shove = false;
    }
    if (p->releaseAt || p->recovery > now) {
        in.sprint = false;
    }
    bool wasDown = p->body.down != 0;
    if (!lc_character_control(&p->body, r, i, &in)) {
        if (wasDown) {
            // The shared controller moved the runner with its physical body.
            course_bounds(c, r, i);
        }
        if (watched && (now < p->body.rise || now < p->body.down)) {
            shoot(c, r, i);
        }
        return false;
    }
    if (watched &&
        (in.x || in.d || in.jump || p->body.y > 0 || throwing ||
         ((in.shove || p->body.impact) && !hidden_shove(team, r, i))) &&
        shoot(c, r, i)) {
        return false;
    }

    team->input[i] = in;
    return true;
}

static void finish_move(Race *c, LcRound *r, unsigned i, LcContacts hit) {
    Runner *p = c->runner + i;
    if (hit.knocked) {
        lc_highlight(r, i,
                     hit.shove    ? "A well-timed shove"
                     : hit.headOn ? "Head-on collision"
                                  : "Sprint tackle",
                     hit.shove ? 46 : 54);
        if (hit.headOn) {
            return;
        }
    }
    if (p->body.down) {
        return;
    }
    if (p->body.moving) {
        course_bounds(c, r, i);
    }
    for (int k = 0; k < ROCKS; k++) {
        Point q = c->rock[k];
        if (fabsf(q.d - p->body.distance) > .7f || hypotf(q.x - p->body.x, q.d - p->body.distance) > .52f) {
            if (p->rock == k) {
                p->rock = -1;
            }
        } else if (p->body.y < .16f && p->rock != k) {
            trip(c, p, r);
            if (!i) {
                lc_sound(r, "trip");
            }
            p->rock = k;
            break;
        }
    }
}

static void advance_race(Race *c, LcRound *r, LcRoster *team, unsigned mask) {
    LcXZ from[LC_PLAYERS];
    for (unsigned i = 0; i < r->count; i++) {
        if (!c->runner[i].respawn) {
            team->body[i] = &c->runner[i].body;
        }
        from[i] = (LcXZ){c->runner[i].body.x, -c->runner[i].body.distance};
    }
    for (unsigned i = 0; i < r->count; i++) {
        if ((mask & (1u << i)) && prepare_move(c, r, team, i)) {
            team->active |= 1u << i;
        }
        team->body[i] = c->runner[i].respawn ? NULL : &c->runner[i].body;
    }
    lc_characters_move(team, r);
    unsigned knocked = 0;
    for (unsigned i = 0; i < r->count; i++) {
        knocked |= team->contact[i].knocked;
    }
    for (unsigned i = 0; i < r->count; i++) {
        if (knocked & (1u << i)) {
            interrupted(c, &c->runner[i], r);
        }
        if (team->active & (1u << i)) {
            finish_move(c, r, i, team->contact[i]);
        }
        Runner *p = c->runner + i;
        LcCharacter *b = &p->body;
        bool walking = !p->respawn && !b->down && b->rise <= r->time && !lc_crawling(b) && b->y <= .01f;
        lc_sand_step(&c->sand, &p->gait, r->tick, from[i], (LcXZ){b->x, -b->distance}, walking);
    }
}

#include "guard.inc"

// Spend the final part of the existing throw sliding to the warning centre.
// The drawn trajectory and the swept contact use the same landing point.
static const float touchdown = 1.37f, flight = 1.53f;
static LcXZ bomb_position(const Race *c, float elapsed) {
    LcVec palm = guardPalm[GUARD_KEYS - 1];
    LcXZ end = {c->bomb.x, -c->bomb.d};
    LcXZ incoming = lc_sub((LcXZ){palm.x, palm.z - guardDistance}, end);
    float left = lc_clamp((flight - elapsed) / (flight - touchdown), 0, 1);
    return lc_add(end, lc_mul(lc_limit(incoming, 1.65f), left * left));
}

static void bomb_contact(Race *c, unsigned tick, float time, float dt, bool blast) {
    float elapsed = time - c->launch;
    if (elapsed >= touchdown && elapsed - dt < flight) {
        lc_sand_stroke(&c->sand, &c->tracks, OBJECTS + 1, tick, LC_TRACK_SKID,
                       bomb_position(c, elapsed - dt), bomb_position(c, elapsed));
    }
    if (blast) {
        c->blast = (LcSandBlast){{c->bomb.x, 0, -c->bomb.d}, blastRadius, tick};
    }
}

static void step(void *data, LcRound *r) {
    Race *c = data;
    lc_sand_begin(&c->sand, &c->tracks);
    c->audio.out.count = 0;
    if (!r->tick) {
        if (!r->practice) {
            lc_cue(&c->audio.out, "start", LC_ANNOUNCEMENT, 0);
        }
        announce_light(&c->audio, false, r->practice ? 0 : 1.37f);
    }
    signal_step(c, r);
    bool blast = c->fuse > 0 && r->time >= c->fuse;
    if (c->thrown || c->fuse) {
        bomb_contact(c, lc_event_tick(r), r->time, r->dt, blast);
    }
    if (blast) {
        lc_sound(r, "blast");
    }
    LcRoster team = {0};
    for (unsigned i = 0; i < r->count; i++) {
        Runner *p = c->runner + i;
        if (blast && !p->respawn && (p->outside || p->body.distance > 6.45f) &&
            hypotf(c->bomb.x - p->body.x, c->bomb.d - p->body.distance) <= 10) {
            blast_hit(c, r, i);
        }
    }
    for (unsigned i = 0; i < r->count; ++i) {
        team.input[i] = lc_player_bot(r, i) ? bot(c, c->runner + i, r)
                                           : local_intent(c->runner + i, lc_player_input(r, i));
    }
    advance_race(c, r, &team, ~0u);
    int leader = 0;
    for (unsigned i = 0; i < r->count; i++) {
        Runner *p = c->runner + i;
        if (p->body.distance > c->runner[leader].body.distance) {
            leader = (int)i;
        }
    }
    items(c, r);
    if (blast) {
        for (unsigned j = 0; j < c->wallCount; j++) {
            Wall *w = c->walls + j;
            if (!w->broken &&
                hypotf(c->bomb.x - w->at.x, c->bomb.d - w->at.d) < blastRadius + w->width * .5f) {
                w->broken = r->time;
            }
        }
        c->fuse = 0;
    }
    if (c->audio.reaction && r->time >= c->audio.reaction) {
        c->audio.reaction = 0;
        lc_cue(&c->audio.out, "reaction", LC_VOICE, 0);
    }
    Runner *p = c->runner + leader;
    if (p->body.distance >= FINISH || r->time >= 90) {
        if (!p->faults && p->body.distance >= FINISH) {
            lc_badge(r, leader);
        }
        lc_highlight(r, leader, p->body.distance >= FINISH ? "Across the line" : "Ahead at the bell", 78);
        if (!r->practice) {
            finish_audio(&c->audio, p->body.distance >= FINISH);
        }
        float progress[LC_PLAYERS];
        for (unsigned i = 0; i < r->count; i++) {
            progress[i] = c->runner[i].body.distance;
            lc_stat(r, i, 0, "Distance", "%.1f m", progress[i]);
            lc_stat(r, i, 1, "Faults", "%d", (int)c->runner[i].faults);
        }
        lc_rank_progress(r, progress, leader);
        lc_win(r, leader);
    }
}

#include "courtyard.h"

LC_GAME(.initialize = initialize_round, .actor_capacity = INTRO_CAST,
        .practice = {.mode = LC_GAME_PRACTICE},
        .cinematic = {.policy = LC_FIRST_PER_SESSION,
                      .state_size = sizeof(Race),
                      .timing = intro_timing,
                      .begin = intro_begin,
                      .draw = intro_draw},
        .id = "dawnstone_keep", .state_size = sizeof(Race), .step = step, .draw = draw,
        .badge = "Perfect Timing", .description = "Win the race without moving on red.")
