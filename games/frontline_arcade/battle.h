#pragma once
enum { RIFLE, SMG, SHOTGUN, LEWIS, BAYONET };
enum { SHOOTER, CHARGER, BOMBER };
enum { GREN = THROW, FIRE = ACTION, STAB = SPRINT, RELOAD = RECALL, ROLL = AIM_UP };
enum {
    LAST = 5400,
    RUSH = 4800,
    SUMMARY = 360,
    CROWD = 10,
    ACTOR_BUDGET = 12, // Shared between players and enemy ragdolls.
    SLOTS = 62,
    SHOTS = 448,
    BLASTS = 64,
    CAP = 10
};
typedef struct {
    LcXZ pos, dir, velocity, evade;
    int hp, immune, down, kills, points, streak, best, gain, award;
    int mag, bolt, reload, gun, power, grenades, regen, pin, swing, roll, recover, pending, flash, pain;
    float heat, suppression;
    bool clip, moving;
} Soldier;
typedef struct {
    LcXZ pos, dir;
    int type, death, target, flash;
    int body; // One-based actor slot until the corpse expires.
    bool smg, aggressive, assault;
    float maxSpeed, speed, range, retarget, wander, angle, edge, fire;
} Enemy;
typedef struct {
    LcXZ pos, delta;
    int owner, life;
    unsigned grazed;
} Bullet;
typedef struct {
    LcXZ start, at;
    int owner, time;
    bool shell;
} Blast;
typedef struct {
    LcXZ at;
    int gun, time;
} Supply;
typedef struct {
    LcXZ at;
    int time;
    bool shell;
} Smoke;
typedef struct {
    int tick, n, slots, cap, shots, blasts, drops, sparks, cratesAt;
    unsigned fx;
    float radius, spawn, shell;
    bool practice;
    bool ragdolls;
    LcSand sand;
    LcMarks scars;
    LcGait gait[CAP + SLOTS];
    LcXZ focus, aim;
    Soldier p[CAP];
    Enemy enemy[SLOTS];
    Bullet bullet[SHOTS];
    Blast blast[BLASTS];
    Smoke smoke[24];
    Supply crate[5];
} Battle;
typedef struct {
    LcXZ move, aim;
    unsigned pressed;
    bool fire;
} Input;
static const float dt = 1.f / 60;
static float random_range(LcRound *r, float a, float b) {
    return a + (b - a) * lc_rand(r, 65536) / 65536.f;
}
static LcXZ wheel(float angle, float d) { return lc_mul(lc_forward(angle), d); }
static bool alive(const Enemy *e) { return e->maxSpeed > 0 && !e->death; }
static void sound(Battle *g, LcRound *r, const char *stem, int variants) {
    char id[32];
    snprintf(id, sizeof id, "%s%u", stem, lc_draw(&g->fx, variants));
    lc_sound(r, id);
}
static int combo(int n) { return n >= 20 ? 4 : n >= 10 ? 3 : n >= 5 ? 2 : 1; }
static void equip(Soldier *p, int weapon) {
    p->gun = weapon;
    p->power = weapon ? 600 : 0;
    p->heat = 0;
    p->bolt = p->reload = 0;
}
static void hurt(Battle *g, LcRound *r, int i, int damage) {
    Soldier *p = g->p + i;
    if (!p->hp || p->immune || p->roll) {
        return;
    }
    p->hp = p->hp > damage ? p->hp - damage : 0;
    p->immune = 36;
    p->pain = g->tick;
    if (!i) {
        lc_sound(r, "hit0");
    }
    if (!p->hp) {
        p->gain = p->points < 20 ? -p->points : -20;
        p->points += p->gain;
        p->award = g->tick;
        p->streak = p->roll = p->swing = 0;
        p->down = 180;
        equip(p, RIFLE);
        if (!i) {
            sound(g, r, "botdown", 2);
        }
    }
}
static void kill_enemy(Battle *g, LcRound *r, Enemy *e, int owner, bool melee) {
    if (!alive(e)) {
        return;
    }
    e->death = g->tick;
    // Keep a stable slot until despawn. Excess deaths retain the animated fall.
    if (g->ragdolls) {
        unsigned occupied = 0;
        for (int j = 0; j < g->slots; j++) {
            if (g->enemy[j].body) {
                occupied |= 1u << (g->enemy[j].body - 1);
            }
        }
        for (int k = g->n; k < ACTOR_BUDGET && k < g->n + 5; k++) {
            if (!(occupied & (1u << k))) {
                e->body = k + 1;
                break;
            }
        }
    }
    e->speed = 0;
    if (lc_dist(g->p->pos, e->pos) < 18) {
        sound(g, r, "botdown", 2);
    }
    if (owner < 0) {
        return;
    }
    Soldier *p = g->p + owner;
    ++p->kills;
    if (++p->streak > p->best) {
        p->best = p->streak;
    }
    int mult = combo(p->streak);
    p->gain = (e->type == SHOOTER ? 10 : 20) * mult * (p->power ? 2 : 1) + (melee ? 5 : 0);
    p->points += p->gain;
    p->award = g->tick;
    if (melee || mult >= 2 || p->kills == 1) {
        lc_highlight(r, owner, melee ? "Bayonet charge" : "Unbroken streak", 40 + mult * 11 + melee * 10);
    }
    if (mult >= 3) {
        lc_badge(r, owner);
    }
}
static void shoot(Battle *g, LcRound *r, int owner, LcXZ pos, LcXZ dir, float spread, float muzzle,
                  int life) {
    if (g->shots >= SHOTS) {
        return;
    }
    LcXZ v = lc_rotate(dir, random_range(r, -spread, spread) * LC_PI / 180);
    g->bullet[g->shots++] =
        (Bullet){lc_add(pos, lc_mul(v, muzzle)), lc_mul(v, (owner < 0 ? 18 : 80) * dt), owner, life, 0};
}
static int melee_target(const Battle *g, const Soldier *p) {
    int best = -1;
    float range = 1.6f;
    for (int j = 0; j < g->slots; j++) {
        const Enemy *e = g->enemy + j;
        if (!alive(e)) {
            continue;
        }
        LcXZ offset = lc_sub(e->pos, p->pos);
        float d = lc_length(offset);
        if (d > range || (d > .9f && lc_dot(offset, p->dir) < .2f * d)) {
            continue;
        }
        best = j;
        range = d;
    }
    return best;
}
static void fire(Battle *g, LcRound *r, int i) {
    Soldier *p = g->p + i;
    if (p->reload) {
        if (p->clip || !p->mag) {
            return;
        }
        p->reload = 0;
    }
    if (p->bolt || (!p->gun && !p->mag)) {
        return;
    }
    float spread = p->moving ? 2.5f : 1;
    switch (p->gun) {
    case LEWIS:
        spread = 4.5f * (p->moving ? 2 : 1) + 5 * p->heat;
        p->heat = fminf(1, p->heat + .06f);
        p->bolt = 6;
        break;
    case SMG:
        spread *= 6.6f;
        p->bolt = 8;
        break;
    case SHOTGUN:
        spread *= 7;
        p->bolt = 54;
        break;
    default:
        spread = (spread * 5 + 6 * p->suppression) * (p->hp <= 2 ? 1.6f : 1);
        p->mag--;
        p->bolt = 57;
        break;
    }
    bool shotgun = p->gun == SHOTGUN;
    for (int j = 0; j < (shotgun ? 6 : 1); j++) {
        shoot(g, r, i, p->pos, p->dir, spread, p->gun == LEWIS ? .9f : .8f, shotgun ? 21 : 72);
    }
    p->pending = 0;
    p->flash = g->tick;
    if (!i || (lc_dist(p->pos, g->p->pos) < 14 && lc_draw(&g->fx, 4) == 0)) {
        sound(g, r, p->gun == SMG || p->gun == LEWIS ? "lewisshot" : "rifleplayer", 3);
    }
}
static void reload(Soldier *p, LcRound *r, bool empty, bool local) {
    if (p->mag == 5 || p->reload) {
        return;
    }
    p->clip = empty;
    p->reload = empty ? 120 : 51;
    if (local && empty) {
        lc_sound(r, "reloadload0");
    }
}
static void player(Battle *g, LcRound *r, int i, Input in) {
    Soldier *p = g->p + i;
    if (!p->hp) {
        p->moving = false;
        p->velocity = (LcXZ){0};
        if (p->down && !--p->down) {
            p->hp = p->mag = 5;
            p->immune = 90;
            p->suppression = 0;
            if (!i) {
                lc_sound(r, "gear0");
            }
        }
        return;
    }
    if (p->immune) {
        p->immune--;
    }
    if (p->pin) {
        p->pin--;
    }
    if (p->swing) {
        p->swing--;
    }
    if (p->pending) {
        p->pending--;
    }
    if (p->bolt && !--p->bolt && !p->power && !i) {
        lc_sound(r, "bolt0");
    }
    if (p->power && !--p->power) {
        equip(p, 0);
    }
    if (p->grenades < 2 && ++p->regen >= 600) {
        p->regen = 0;
        p->grenades++;
    }
    if (p->recover) {
        p->recover--;
    }
    p->suppression = fmaxf(0, p->suppression - .35f * dt);
    p->heat = fmaxf(0, p->heat - 1.2f * dt);
    LcXZ aim = lc_sub(in.aim, p->pos);
    if (lc_length(aim) > .2f) {
        p->dir = lc_direction(aim);
    }
    if ((in.pressed & ROLL) && !p->recover) {
        p->roll = 18;
        p->recover = 120;
        p->reload = 0;
        p->evade = lc_length(in.move) > .1f ? lc_direction(in.move) : p->dir;
        if (!i) {
            lc_sound(r, "gear0");
        }
    }
    bool roll = p->roll > 0;
    p->velocity =
        roll ? lc_mul(p->evade, 10) : lc_mul(lc_limit(in.move, 1), p->gun == LEWIS ? 3.85f : 5.5f);
    p->moving = lc_length(p->velocity) > .1f;
    p->pos = lc_limit(lc_add(p->pos, lc_mul(p->velocity, dt)), g->radius - .6f);
    if (roll) {
        p->roll--;
        if (!p->immune) {
            p->immune = 1;
        }
        return;
    }
    if (in.pressed & FIRE) {
        p->pending = 15;
    }
    if (!p->power) {
        if (p->reload) {
            if (!--p->reload) {
                if (p->clip) {
                    p->mag = 5;
                } else {
                    if (!i) {
                        sound(g, r, "round", 2);
                    }
                    if (++p->mag < 5) {
                        p->reload = 51;
                    }
                }
            }
        } else if (in.pressed & RELOAD) {
            reload(p, r, !p->mag, !i);
        }
    }
    if ((in.fire || p->pending) && p->swing <= 27) {
        fire(g, r, i);
    }
    if (!p->gun && !p->mag && !p->bolt) {
        reload(p, r, true, !i);
    }
    if ((in.pressed & GREN) && p->grenades && !p->pin && g->blasts < BLASTS) {
        aim = lc_sub(in.aim, p->pos);
        float distance = lc_length(aim);
        LcXZ dir = distance > .05f ? lc_direction(aim) : p->dir;
        LcXZ target = lc_add(p->pos, lc_mul(dir, lc_clamp(distance, 3, 18)));
        g->blast[g->blasts++] = (Blast){p->pos, target, i, 144, false};
        p->grenades--;
        p->pin = 48;
        if (!i) {
            lc_sound(r, "throw0");
        }
    }
    if ((in.pressed & STAB) && !p->swing) {
        int index = melee_target(g, p);
        p->swing = 48;
        if (index >= 0) {
            kill_enemy(g, r, g->enemy + index, i, true);
        }
        if (!i) {
            lc_sound(r, index >= 0 ? "clang0" : "gear0");
        }
    }
}
