#pragma once
enum { COUNT = 31, LIMIT = 7200 };
static const float scale = 2.236068f, deg = LC_PI / 180;
typedef LcXZ V;
typedef struct {
    V pos, visual, input;
    int team, load, touch, ready, converted, returned;
    int goal, decide, waiting, avoid, until;
    float yaw, height, phase;
    bool king;
} Player;
typedef struct {
    V pos, visual;
    int tier, ticks, carriers[LC_PLAYERS], n, count[2], owner, converter;
    float lift;
    bool active, delivered;
} Prize;
typedef struct {
    LcTeams teams;
    int king[2], score[2], capacity, n, tick, deliveries;
    Player p[LC_PLAYERS];
    Prize item[COUNT];
    LcVec focus;
    float yaw, pitch, zoom;
} Garden;
static int value(const Prize *o) { return ((int[]){1, 3, 6, 10})[o->tier]; }
static float radius(const Prize *o) { return .55f + .24f * o->tier; }
static int duration(const Prize *o) { return 180 + 60 * (o->tier < 2 ? o->tier : 2); }
static bool gold(const Prize *o) { return o->ticks >= duration(o); }
static int required(const Garden *g, const Prize *o) {
    return o->tier < g->capacity ? o->tier + 1 : g->capacity;
}
static float rate(const Garden *g, const Prize *o) {
    if (o->owner < 0) {
        return 0;
    }
    int n = o->count[o->owner];
    return (n >= required(g, o) ? 1 : .01f) * (n - o->count[1 - o->owner]) / n;
}
static V clamp_pos(V v, float border) {
    float x = 19 * scale - border, z = 12.5f * scale - border;
    return (V){lc_clamp(v.x, -x, x), lc_clamp(v.z, -z, z)};
}
static V base(int side) { return (V){0, (side ? 1 : -1) * 11.2f * scale}; }
static bool home(V v, int side) { return fabsf(v.x) <= 5.5f * scale && (side ? v.z : -v.z) >= 10 * scale; }
static bool river(V v) { return fabsf(v.x) > 3 * scale && fabsf(fabsf(v.z) - 4.8f * scale) < .9f * scale; }
static float footing(V v) {
    v = lc_mul(v, (v.x < 0 ? -1 : 1) / scale);
    if (v.x > 6 && v.x < 16 && v.z > 6 && v.z < 9) {
        return .55f;
    }
    return lc_dist(v, (V){10, -1.5f}) < 2.5f ? .3f : 1;
}
static int nearest(const Garden *g, const Player *p) {
    int id = -1;
    float d = 1e6f;
    for (int k = 0; k < COUNT; k++) {
        const Prize *o = g->item + k;
        if (o->delivered || (p->king && gold(o))) {
            continue;
        }
        float gap = lc_dist(o->pos, p->pos);
        if (gap < d && gap <= 2.6f + radius(o)) {
            id = k;
            d = gap;
        }
    }
    return id;
}
static void control(Garden *g, Prize *o) {
    o->count[0] = o->count[1] = 0;
    for (int i = 0; i < o->n; i++) {
        o->count[g->p[o->carriers[i]].team]++;
    }
    o->owner = o->count[0] == o->count[1] ? -1 : o->count[0] < o->count[1];
}
static void detach(Garden *g, Player *p) {
    Prize *o = g->item + p->load;
    int left = 0;
    for (int j = 0; j < o->n; j++) {
        int seat = o->carriers[j];
        if (g->p + seat != p) {
            o->carriers[left++] = seat;
        }
    }
    o->n = left;
    control(g, o);
    p->load = -1;
    p->waiting = 0;
}
static bool reachable(const Garden *g, const Player *p) {
    if (p->touch < 0) {
        return false;
    }
    const Prize *o = g->item + p->touch;
    return !o->delivered && !gold(o) && lc_dist(o->pos, p->pos) <= 2.6f + radius(o);
}
static void interact(Garden *g, LcRound *r, int i, bool down) {
    Player *p = g->p + i;
    if (p->king) {
        if (!down) {
            p->touch = -1;
        } else if (!reachable(g, p)) {
            p->touch = nearest(g, p);
        }
        return;
    }
    if (!down || p->ready > g->tick) {
        return;
    }
    p->ready = g->tick + 11;
    if (p->load >= 0) {
        detach(g, p);
        return;
    }
    p->load = nearest(g, p);
    if (p->load < 0) {
        return;
    }
    Prize *o = g->item + p->load;
    o->carriers[o->n++] = i;
    control(g, o);
    lc_sound_at(r, "pickup", lc_xyz(o->pos, .6f), 6, 42);
}
static void walk(Player *p, float dt) {
    if (p->load >= 0) {
        return;
    }
    float speed = p->king ? 5 * footing(p->pos) : 6.5f;
    V next = clamp_pos(lc_add(p->pos, lc_mul(p->input, speed * dt)), .45f);
    if (!p->king || !river((V){next.x, p->pos.z})) {
        p->pos.x = next.x;
    }
    if (!p->king || !river((V){p->pos.x, next.z})) {
        p->pos.z = next.z;
    }
}
static void carry(Garden *g, Prize *o, float dt) {
    if (o->owner >= 0) {
        V move = {0};
        for (int i = 0; i < o->n; i++) {
            Player *p = g->p + o->carriers[i];
            if (p->team == o->owner) {
                move = lc_add(move, p->input);
            }
        }
        float speed = 4.5f * rate(g, o) / o->count[o->owner];
        o->pos = clamp_pos(lc_add(o->pos, lc_mul(move, speed * dt)), radius(o) + .8f);
    }
    int index[2] = {0};
    float reach = fmaxf(radius(o) + .65f, o->n * .15f);
    for (int i = 0; i < o->n; i++) {
        Player *p = g->p + o->carriers[i];
        int t = p->team, n = o->count[t];
        float a = ((n == 1 ? 90 : 20 + 140.f * index[t]++ / (n - 1)) + t * 180) * deg;
        p->pos = clamp_pos(lc_add(o->pos, (V){cosf(a) * reach, -sinf(a) * reach}), .45f);
    }
}
static void convert(Garden *g, LcRound *r) {
    for (int j = 0; j < COUNT; j++) {
        g->item[j].active = false;
    }
    for (int i = 0; i < g->n; i++) {
        Player *p = g->p + i;
        if (!reachable(g, p)) {
            p->touch = -1;
            continue;
        }
        Prize *o = g->item + p->touch;
        // Two kings on the same relic never double the conversion rate.
        if (o->active) {
            continue;
        }
        o->active = true;
        if (++o->ticks == duration(o)) {
            o->active = false;
            o->converter = i;
            if (++p->converted == 3) {
                lc_badge(r, i);
            }
            lc_sound_at(r, "gold", lc_xyz(o->pos, 1), 6, 42);
            lc_highlight(r, i, "The golden touch", 30 + value(o));
            p->touch = -1;
        }
    }
}
static void deliver(Garden *g, LcRound *r, Prize *o) {
    if (o->delivered || !gold(o)) {
        return;
    }
    int team = o->n ? o->owner : (o->pos.z > 0);
    if (team < 0 || !home(o->pos, team)) {
        return;
    }
    int credit = g->king[team];
    for (int j = 0; j < o->n; j++) {
        int seat = o->carriers[j];
        Player *p = g->p + seat;
        if (p->team == team) {
            if (++p->returned == 3) {
                lc_badge(r, seat);
            }
            if (!seat || g->p[credit].king) {
                credit = seat;
            }
        }
        p->load = -1;
        p->goal = -1;
        p->waiting = 0;
    }
    bool stolen = o->converter >= 0 && g->p[o->converter].team != team;
    o->delivered = true;
    o->n = 0;
    control(g, o);
    g->score[team] += value(o);
    g->deliveries++;
    for (int i = 0; i < g->n; i++) {
        lc_points(r, i, g->score[g->p[i].team]);
    }
    lc_sound(r, "score");
    lc_highlight(r, credit,
                 o->tier == 3 ? "Center relic"
                 : stolen     ? "Golden steal"
                              : "Treasure delivered",
                 52 + 4 * value(o) + (stolen ? 6 : 0));
}
