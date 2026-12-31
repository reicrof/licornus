#include <licornus/game.h>
#include <stdlib.h>
#include "maze.h"

typedef struct {
    LcXZ at, velocity, broken;
    float lastHit, scrape, still, respawn, speed, reaction;
    LcVec up, right;
    int hits, target;
    bool contact, shattered;
} Ball;
typedef struct {
    Course course;
    Ball ball[LC_PLAYERS];
} Race;

static void respawn(Ball *b, const Course *c) {
    b->at = c->spawn;
    b->up = (LcVec){0, 1, 0};
    b->right = (LcVec){1, 0, 0};
    b->velocity = (LcXZ){0};
    b->hits = 0;
    b->still = 0;
    b->scrape = 0;
    b->contact = false;
    b->lastHit = -1;
    b->respawn = 0;
    b->target = c->maze.start;
}
static void initialize(void *state, LcRound *r, const LcPregameContext *context) {
    (void)context;
    Race *race = state;
    if (r->practice) {
        practice(&race->course);
    } else {
        labyrinth(&race->course, r->count, r->seed);
    }
    for (unsigned i = 0; i < r->count; ++i) {
        Ball *b = race->ball + i;
        respawn(b, &race->course);
        b->speed = .44f + .0001f * lc_rand(r, 2300);
        b->reaction = .3f + .001f * lc_rand(r, 900);
    }
}
// Simulate each ball in its own identical starting sector. Unfold into
// world coordinates only for drawing. Balls intentionally never collide.
static LcXZ bot(Ball *b, const Maze *m, float now) {
    if (now < b->reaction) {
        return (LcXZ){0};
    }
    if (b->target < 0 || lc_length(b->at) < m->inner - .1f) {
        return lc_mul(lc_direction(b->at), -b->speed);
    }
    LcXZ to = lc_sub(center(m, b->target), b->at);
    if (lc_length(to) < .24f) {
        int last = b->target;
        b->target = m->next[last];
        if (b->target < 0) {
            return lc_mul(lc_direction(b->at), -b->speed);
        }
        to = lc_sub(center(m, b->target), b->at);
        if (lc_dot(lc_direction(to), lc_direction(b->velocity)) < .7f) {
            b->reaction = now + .16f + (1 - b->speed) * .4f;
        }
    }
    // Follow the circular corridor instead of cutting across its inner arc.
    float radiusNow = lc_length(b->at), dest = radius(m, b->target);
    if (fabsf(radiusNow - dest) < .65f) {
        float angle = atan2f(b->at.x, -b->at.z);
        float ahead = lc_clamp((b->target % COLUMNS) * m->angle - angle, -1.4f / dest, 1.4f / dest);
        to = lc_sub(polar(angle + ahead, dest), b->at);
    }
    return lc_mul(lc_direction(to), fminf(b->speed, lc_length(to) * .46f));
}

static void break_ball(Ball *b, const Course *c, LcRound *r) {
    b->shattered = true;
    b->broken = b->at;
    b->respawn = r->time + 1.25f;
    b->velocity = (LcXZ){0};
    b->at = c->spawn;
    b->up = (LcVec){0, 1, 0};
    b->right = (LcVec){1, 0, 0};
    lc_sound(r, "shatter");
}
static bool collide(Ball *b, const Course *c, LcXZ *out) {
    const Maze *m = &c->maze;
    float sector = 0;
    if (m->sectors) {
        float angle = atan2f(b->at.x, -b->at.z);
        sector = floorf((angle / m->angle + .5f) / COLUMNS) * COLUMNS * m->angle;
    }
    LcXZ p = lc_rotate(b->at, sector), normal = {0};
    const float reach = ball_radius + thickness * .5f;
    bool hit = false;
    // The next rendered sector supplies our right boundary. Collide with
    // that edge on the near side too, before the center crosses sectors.
    unsigned count = c->count + (m->sectors != 0);
    for (unsigned i = 0; i < count; ++i) {
        float end = (COLUMNS - .5f) * m->angle;
        Wall w = i < c->count ? c->wall[i] : (Wall){polar(end, m->inner), polar(end, m->outer)};
        if (p.x < fminf(w.a.x, w.b.x) - reach || p.x > fmaxf(w.a.x, w.b.x) + reach ||
            p.z < fminf(w.a.z, w.b.z) - reach || p.z > fmaxf(w.a.z, w.b.z) + reach) {
            continue;
        }
        LcXZ ab = lc_sub(w.b, w.a), ap = lc_sub(p, w.a);
        LcXZ d = lc_sub(ap, lc_mul(ab, lc_clamp(lc_dot(ap, ab) / lc_dot(ab, ab), 0, 1)));
        float len = lc_length(d);
        if (len <= reach + .0001f && len > .0001f) {
            LcXZ n = lc_mul(d, 1.f / len);
            p = lc_add(p, lc_mul(n, reach - len));
            normal = lc_add(normal, n);
            hit = true;
        }
    }
    if (hit) {
        *out = lc_direction(lc_rotate(normal, -sector));
        b->at = lc_rotate(p, -sector);
    }
    return hit;
}
// Rotate about the no-slip axis perpendicular to the resolved travel.
// Re-orthogonalizing prevents drift over long runs and after a rewind.
static LcVec rotate_axis(LcVec v, LcVec axis, float c, float s) {
    return lc_vadd(lc_vmul(v, c),
                   lc_vadd(lc_vmul(lc_vcross(axis, v), s), lc_vmul(axis, lc_vdot(axis, v) * (1 - c))));
}
static void roll(Ball *b, LcXZ delta) {
    float distance = lc_length(delta);
    if (distance < 1e-6f) {
        return;
    }
    LcVec axis = {delta.z / distance, 0, -delta.x / distance};
    float c = cosf(distance / ball_radius), s = sinf(distance / ball_radius);
    b->up = lc_vunit(rotate_axis(b->up, axis, c, s));
    LcVec right = rotate_axis(b->right, axis, c, s);
    b->right = lc_vunit(lc_vsub(right, lc_vmul(b->up, lc_vdot(right, b->up))));
}

static bool drive(Ball *b, const Course *c, LcXZ input, LcRound *r, unsigned seat) {
    if (b->respawn) {
        if (r->time >= b->respawn) {
            respawn(b, c);
        }
        return false;
    }
    float dt = r->dt;
    bool active = lc_dot(input, input) > 0;
    if (r->time - b->lastHit >= .12f) {
        LcXZ delta = lc_sub(lc_mul(input, 7), b->velocity);
        b->velocity = lc_add(b->velocity, lc_limit(delta, dt * (active ? 32 : 48)));
    }
    LcXZ previous = b->at;
    b->at = lc_add(b->at, lc_mul(b->velocity, dt));
    float speed = lc_length(b->velocity);
    LcXZ n;
    bool contact = collide(b, c, &n);
    roll(b, lc_sub(b->at, previous));
    if (contact) {
        float into = lc_dot(b->velocity, n);
        b->velocity = lc_sub(b->velocity, lc_mul(n, fminf(0, into)));
        if (lc_length(b->velocity) >= .5f) {
            b->scrape += dt;
        }
        if (r->time - b->lastHit >= .3f && ((!b->contact && into < 0) || b->scrape >= 1)) {
            b->lastHit = r->time;
            b->scrape = 0;
            lc_sound(r, "knock");
            lc_sound(r, "zap");
            if (++b->hits == 3) {
                break_ball(b, c, r);
                lc_highlight(r, seat, "Shattered marble", 42);
                return false;
            }
            b->velocity = lc_mul(n, 2.5f);
        }
    } else {
        b->scrape = 0;
    }
    b->contact = contact;
    if (!b->hits || active || speed > .05f) {
        b->still = 0;
    } else {
        if (b->still == 0) {
            lc_sound(r, "regen");
        }
        b->still += dt;
        if (b->still >= 5 - .0001f) {
            b->still = 0;
            --b->hits;
            lc_sound(r, "ting");
        }
    }
    LcXZ d = lc_sub(b->at, c->goal);
    return hypotf(fmaxf(fabsf(d.x) - 1, 0), fmaxf(fabsf(d.z) - 1, 0)) <= ball_radius;
}
static unsigned closest(const Race *race, unsigned count) {
    int best = INT32_MAX;
    unsigned winner = 0;
    for (unsigned i = 0; i < count; ++i) {
        int mm = (int)lroundf(1000 * remaining(&race->course.maze, race->ball[i].at));
        if (mm < best) {
            best = mm;
            winner = i;
        }
    }
    return winner;
}
static void finish_race(const Race *race, LcRound *r, unsigned winner) {
    if (!r->practice) {
        float progress[LC_PLAYERS];
        for (unsigned i = 0; i < r->count; i++) {
            const Ball *b = race->ball + i;
            progress[i] = -remaining(&race->course.maze, b->at);
            lc_stat(r, i, 0, "Route left", "%.1f m", -progress[i]);
            lc_stat(r, i, 1, "Shattered", "%s", b->shattered ? "Yes" : "No");
        }
        lc_rank_progress(r, progress, winner);
    }
    lc_win(r, winner);
}
static void step(void *state, LcRound *r) {
    Race *race = state;
    if (!r->practice && r->time >= 60) {
        unsigned p = closest(race, r->count);
        lc_highlight(r, p, "Shortest route left", 55);
        finish_race(race, r, p);
        return;
    }
    unsigned h = r->held;
    LcXZ input = {!!(h & (RIGHT | AIM_RIGHT)) - !!(h & (LEFT | AIM_LEFT)),
                  !!(h & (GUARD | AIM_DOWN)) - !!(h & (BOOST | AIM_UP))};
    for (unsigned i = 0; i < (r->practice ? 1 : r->count); ++i) {
        Ball *b = &race->ball[i];
        LcXZ control = i ? bot(b, &race->course.maze, r->time) : lc_direction(input);
        if (drive(b, &race->course, control, r, i)) {
            if (!b->shattered) {
                lc_badge(r, i);
            }
            lc_highlight(r, i, "Into the center", 90);
            finish_race(race, r, i);
            return;
        }
    }
}

#include "board.h"
LC_GAME(.id = "ball_race", .state_size = sizeof(Race), .initialize = initialize, .step = step, .draw = draw,
        .practice = {.mode = LC_GAME_PRACTICE}, .badge = "Unbreakable",
        .description = "Reach the goal without shattering.")
