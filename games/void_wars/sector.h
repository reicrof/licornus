#pragma once
// Distances in orthographic world units. Positive Z points up the screen.
// Timers are exclusive deadlines on the 60 Hz simulation clock.
enum { ROCKS = 240, COINS = 512, DROPS = 16, BOLTS = 128, END = 180 * 60, SURGE = 150 * 60, SPARKS = 52 };
enum { TRIPLE = 1, RICOCHET = 2, EXPLOSIVE = 4, RAPID = 8, SHIELD = 16 };
enum { HOME = RECALL, BUY = SPRINT, BEAM = AIM_LEFT, BOMB = AIM_RIGHT, PULSE = ACTION, FIRE = THROW };
enum { GOLD = 0xffd742, MINT = 0x57ffd1, VIOLET = 0xc584ff, ICE = 0x91dfff };
static const LcXZ docks[] = {{0, 0}, {6, 0}, {-6, 0}};
static const int prices[] = {40, 25, 20};
static const float halfView = 21.25f, gravity = 21.6f;
static const char *powers[] = {"TRIPLE SHOT", "RICOCHET", "EXPLOSIVE", "RAPID FIRE", "SHIELD"};
static const unsigned hue[] = {0xff77ce, MINT, 0xff8231, 0xf746ff, 0x498aff};
typedef struct {
    LcXZ p, v, aim, thrust, home, wave, beam, bomb;
    int hp, base, shield, cash, damage, frags, bases, weapon, lasers, charges;
    int fireAt, rebirth, immune, bump, heal, target, shots, defense, warpAt, waveAt, waveEnd, beamAt,
        beamEnd, bombEnd;
    int rapidEnd, shieldEnd, weaponEnd, boostEnd, alarm, hurt, baseHit, eliminated;
    bool comeback;
    unsigned shipsHit, basesHit;
} Pilot;
typedef struct {
    LcXZ p, v;
    float angle;
    int size, slot, fuse, owner, expires, hp, id;
    unsigned beams;
    bool hot;
} Rock;
typedef struct {
    LcXZ p, v;
    int exclude, ready, expires;
} Coin;
typedef struct {
    LcXZ p;
    int kind, expires;
} Drop;
typedef struct {
    LcXZ p, v;
    int owner, expires, bounces;
    unsigned bent, waves;
    bool explosive, turret;
} Bolt;
typedef struct {
    LcXZ p;
    int start;
    float radius;
    unsigned rgb;
} Spark;
typedef struct {
    LcXZ thrust, aim, cursor;
    unsigned act;
    bool fire;
} Order;
typedef struct {
    Pilot pilot[LC_PLAYERS];
    Rock rock[ROCKS];
    Coin coin[COINS];
    Bolt bolt[BOLTS];
    Drop drop[DROPS];
    Spark spark[SPARKS];
    LcXZ warning[3], camera;
    int n, t, rocks, coins, bolts, drops, slots, nextGold[6], serial, rush, arrive, warnings, watch, shake;
    unsigned next;
    float ring, radius;
    int face, voice, quip, until, alarmAt, attackAt, baseAt, tauntAt, notice, reason;
    bool surge;
} Sector;
static LcXZ unit(float a) { return (LcXZ){cosf(a), sinf(a)}; }
static LcXZ advance(LcXZ p, LcXZ v, float dt) { return lc_add(p, lc_mul(v, dt)); }
static float squared(LcXZ p) { return lc_dot(p, p); }
static float rng(LcRound *r) { return lc_rand(r, 1 << 20) * (1.f / (1 << 20)); }
static float radius(Rock b) { return b.hp ? 3.2f : b.size == 3 ? 2.1f : b.size == 2 ? 1.2f : .65f; }
static int station(LcXZ p) {
    for (int k = 0; k < 3; k++) {
        if (lc_dist(p, docks[k]) <= 2.8f) {
            return k;
        }
    }
    return -1;
}
static void burst(Sector *g, LcXZ p, float size, unsigned color) {
    g->spark[g->next++ % SPARKS] = (Spark){p, g->t, size, color};
}
static void hear(Sector *g, LcRound *r, LcXZ p, const char *name) {
    if (lc_dist(p, g->camera) < 27 && !strstr(r->sound, name)) {
        lc_sound(r, name);
    }
}
static int nearest_family(unsigned rgb) {
    const unsigned palette[] = {0x3773f5, 0x28aa46, 0xf564c3, 0x9b41dc, 0xfadc2d, 0xe63737, 0x915528};
    int best = 1 << 25, idx = 0;
    for (int k = 0; k < 7; k++) {
        int d = 0;
        for (int j = 0; j < 24; j += 8) {
            int a = (int)((rgb >> j) & 255) - (int)((palette[k] >> j) & 255);
            d += a * a;
        }
        if (d < best) {
            best = d;
            idx = k;
        }
    }
    return idx;
}
enum { READY, ATTACK, LOST, TAUNT, POWER, ALERT, CRITICAL, LAST, KILLER, OUT };
static void radio_call(Sector *g, LcRound *r, int speaker, int kind) {
    if (g->t < g->until && kind != LOST && kind != LAST && kind != KILLER && kind != OUT) {
        return;
    }
    if (kind == TAUNT) {
        if (g->t < g->tauntAt) {
            return;
        }
        g->tauntAt = g->t + 1200;
    }
    if (kind == ATTACK) {
        if (g->t < g->attackAt) {
            return;
        }
        g->attackAt = g->t + 600;
    }
    if (kind == ALERT || kind == CRITICAL) {
        if (g->t < g->baseAt) {
            return;
        }
        g->baseAt = g->t + 600;
    }
    static const int take[] = {0, 2, 4, 6, 8, 2, 2, 4, 6, 4};
    g->voice = nearest_family(r->color[speaker]);
    g->face = speaker;
    g->quip = kind;
    g->until = g->t + (kind == KILLER ? 151 : 216);
    int cue = take[kind] + (g->t + speaker) % 2;
    if (kind == READY && g->voice == 3 && (r->seed & 2)) {
        cue += 10;
    }
    char name[12];
    snprintf(name, sizeof name, "v%d%d", g->voice, cue);
    lc_sound(r, name);
}
static void notice(Sector *g, int reason) {
    g->reason = reason;
    g->notice = g->t + 90;
}
static void scatter(Sector *g, LcXZ p, int count, int exclude) {
    for (int k = 0; k < count && g->coins < COINS; k++) {
        LcXZ dir = unit(2 * LC_PI * k / count);
        g->coin[g->coins++] =
            (Coin){lc_limit(advance(p, dir, exclude >= 0 ? 3 : 0), g->radius - 1),
                   lc_mul(dir, exclude >= 0 ? 8 : 3), exclude, g->t + (exclude >= 0 ? 30 : 0), g->t + 1200};
    }
}
static void hurt(Sector *g, LcRound *r, int i, int owner, int damage) {
    Pilot *p = g->pilot + i;
    if (!p->hp || g->t < p->immune) {
        return;
    }
    int lost = p->shield < damage ? p->shield : damage;
    p->shield -= lost;
    if (!p->shield) {
        p->shieldEnd = 0;
    }
    damage -= lost;
    if (damage > p->hp) {
        damage = p->hp;
    }
    p->hp -= damage;
    p->hurt = g->t + 12;
    if (owner >= 0 && owner != i) {
        g->pilot[owner].damage += damage + lost;
    }
    burst(g, p->p, p->hp ? 1 : 3, r->color[i]);
    hear(g, r, p->p, p->hp ? "hit" : "killed");
    if (p->hp) {
        if (!i) {
            radio_call(g, r, i, ATTACK);
        }
        return;
    }
    if (owner >= 0 && owner != i) {
        Pilot *q = g->pilot + owner;
        q->frags++;
        lc_highlight(r, owner, p->base ? "Ship destroyed" : "Final elimination", p->base ? 55 : 96);
        if (!owner) {
            radio_call(g, r, p->base ? owner : i, p->base ? TAUNT : OUT);
        }
    }
    if (!i) {
        radio_call(g, r, owner >= 1 ? owner : 0, owner >= 1 ? KILLER : LOST);
    }
    p->cash = p->cash >= 10 ? p->cash - 10 : 0;
    p->lasers = p->charges = p->beamAt = p->beamEnd = p->waveEnd = p->shield = p->weapon = p->rapidEnd =
        p->shieldEnd = p->boostEnd = p->weaponEnd = 0;
    p->rebirth = p->base ? g->t + 180 : 0;
    p->v = p->thrust = (LcXZ){0};
}
static void siege(Sector *g, LcRound *r, int i, int owner, int damage) {
    Pilot *p = g->pilot + i, *q = g->pilot + owner;
    if (!p->base) {
        return;
    }
    if (damage > p->base) {
        damage = p->base;
    }
    p->base -= damage;
    p->target = owner;
    p->heal = g->t + 300;
    p->alarm = g->t + 150;
    p->baseHit = g->t + 10;
    q->damage += damage;
    if (!i && p->base) {
        if (g->alarmAt <= g->t) {
            lc_sound(r, "alarm");
            g->alarmAt = g->t + 180;
        }
        radio_call(g, r, i, p->base < 15 ? CRITICAL : ALERT);
    }
    if (p->base) {
        return;
    }
    q->bases++;
    p->rebirth = 0;
    scatter(g, p->home, 10 + lc_rand(r, 6), i);
    burst(g, p->home, 5, r->color[i]);
    g->shake = g->t + 27;
    lc_sound(r, "boom");
    lc_highlight(r, owner, "Base demolished", 90 + q->bases * 2);
    if (!owner) {
        radio_call(g, r, owner, TAUNT);
    }
    if (!i) {
        radio_call(g, r, i, LAST);
    }
    if (p->hp && !p->comeback) {
        p->comeback = true;
        p->boostEnd = g->t + 480;
        p->weapon |= EXPLOSIVE;
        if (p->weaponEnd < p->boostEnd) {
            p->weaponEnd = p->boostEnd;
        }
    }
}
static bool purchase(Sector *g, LcRound *r, int i) {
    Pilot *p = g->pilot + i;
    int k = station(p->p);
    if (k < 0 || !p->hp || p->cash < prices[k] || (k == 1 && p->lasers) || (k == 2 && p->charges)) {
        return false;
    }
    p->cash -= prices[k];
    if (k == 0) {
        if (!p->base) {
            p->target = -1;
            p->shots = p->defense = 0;
        }
        p->base += 10;
        p->heal = g->t + 300;
    } else if (k == 1) {
        p->lasers = 3;
    } else {
        p->charges = 1;
    }
    if (!i) {
        lc_sound(r, "buy");
        radio_call(g, r, i, POWER);
    }
    return true;
}
static int collector(const Sector *g, LcXZ p, int skip) {
    int best = -1;
    float d = 2.1f;
    for (int i = 0; i < g->n; i++) {
        if (i != skip && g->pilot[i].hp) {
            float dist = lc_dist(p, g->pilot[i].p);
            if (dist < d || (best < 0 && dist <= d)) {
                d = dist;
                best = i;
            }
        }
    }
    return best;
}
static void collect(Sector *g, LcRound *r) {
    for (int j = g->coins - 1; j >= 0; j--) {
        Coin *c = g->coin + j;
        c->p = lc_limit(advance(c->p, c->v, r->dt), g->radius - 1);
        c->v = lc_mul(c->v, expf(-2 * r->dt));
        int i = g->t < c->ready ? -1 : collector(g, c->p, c->exclude);
        if (i >= 0) {
            g->pilot[i].cash++;
            if (!i) {
                hear(g, r, c->p, "coin");
            }
        }
        if (i >= 0 || g->t >= c->expires) {
            *c = g->coin[--g->coins];
        }
    }
}
static void pickups(Sector *g, LcRound *r) {
    for (int i = 0; i < g->n; i++) {
        Pilot *p = g->pilot + i;
        if (g->t >= p->shieldEnd) {
            p->shield = 0;
        }
        if (g->t >= p->weaponEnd) {
            p->weapon = 0;
        }
    }
    for (int j = g->drops - 1; j >= 0; j--) {
        Drop d = g->drop[j];
        int i = g->t >= d.expires ? -1 : collector(g, d.p, -1);
        if (i < 0 && g->t < d.expires) {
            continue;
        }
        if (i >= 0) {
            Pilot *p = g->pilot + i;
            int end = g->t + 720;
            if (d.kind == 4) {
                p->shield = 3;
                p->shieldEnd = end;
            } else if (d.kind == 3) {
                p->rapidEnd = end;
            } else {
                p->weapon |= 1 << d.kind;
                p->weaponEnd = end;
            }
            if (!i) {
                notice(g, d.kind);
                lc_sound(r, "coin");
            }
        }
        g->drop[j] = g->drop[--g->drops];
    }
}
