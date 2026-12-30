#pragma once
#include "stages.h"

// IDs follow the supplied sprite sheet. Foot positions use tile coordinates.
enum {
    RED,
    GREEN,
    BLUE,
    GOOMBA,
    SPINY,
    PLANT,
    POKEY,
    CLOUD,
    SLAB,
    HAMMER,
    BOSS,
    SUN,
    SHORT_BAR,
    LONG_BAR,
    LAVA,
    CANNON,
    MUSHROOM,
    FLOWER,
    STAR,
    COIN,
    FIRE,
    FLAME,
    AXE,
    BULLET,
    EGG
};
enum { EMPTY, GROUND, STONE, BRICK, BONUS, POWER, PIPE, USED, ITEM, SECRET, GOLD, HIDDEN };
enum { MAX_WIDTH = 202, HEIGHT = 16, LIMIT = 10800, ACTORS = 288, CARDS = 13, SLOTS = 10, STEP = 126 };
enum { DEPLOY = THROW, LEAVE = RECALL, PAN = 1 << 12 };
typedef struct {
    const char *name, *hint;
    int price;
} Card;
static const Card cards[CARDS] = {{"Goomba", "Walk and jump", 1},
                                  {"Spiny", "Walk with spikes", 1},
                                  {"Piranha Plant", "Click to emerge and bite", 1},
                                  {"Pokey", "Three spiked segments", 2},
                                  {"Lakitu", "Click to drop a Spiny", 3},
                                  {"Thwomp", "Click to slam, then rise", 3},
                                  {"Hammer Bros.", "Click for a hammer burst", 5},
                                  {"Bowser", "Jump and breathe fire", 10},
                                  {"Angry Sun", "Fly with WASD", 10},
                                  {"Firebar 3", "Three rotating flames", 1},
                                  {"Firebar 6", "Six rotating flames", 2},
                                  {"Lava Bubble", "Erupts every 1-3 seconds", 2},
                                  {"Bullet Bill", "Fires every 2-5 seconds", 5}};
typedef struct {
    float x, y;
} Point;
typedef struct {
    float x, y;
    bool jump, hold, run, duck, action;
} Input;
typedef struct {
    int kind, owner, face, power, health, phase, burst;
    Point p, v, anchor;
    int active, safe, star, cool, until, expires, edge, buffer;
    bool dead, ground, duck;
} Actor;
typedef struct {
    int hero, body, coins, kills, deaths, tie, respawn;
    float far;
    int think, since, hold, wait;
} Player;
typedef struct {
    float pan, x, y, zoom, vx, vy, vz, lastX;
    int tray, edgeTick;
    int selected, feedback, message;
    bool dragging, map;
} View;
typedef struct {
    int n, heroes, tick, stage, width, team, finish, finishTick;
    unsigned char tiles[HEIGHT][MAX_WIDTH];
    Point start, flag;
    Player player[LC_PLAYERS];
    Actor actors[ACTORS];
    int count;
    View view;
} Siege;

static bool hero(int k) { return k <= BLUE; }
static bool enemy(int k) { return k >= GOOMBA && k <= CANNON; }
static bool jumpable(int k) { return hero(k) || k == GOOMBA || k == HAMMER || k == BOSS; }
static int flames(int k) { return k == SHORT_BAR ? 3 : k == LONG_BAR ? 6 : 0; }
static Point size(int k) {
    switch (k) {
    case POKEY:
        return (Point){.85f, 3};
    case BOSS:
        return (Point){1.65f, 2};
    case SLAB:
        return (Point){1.8f, 2};
    case SUN:
        return (Point){1.8f, 1.8f};
    case CLOUD:
        return (Point){1.3f, 1.4f};
    case PLANT:
        return (Point){.95f, 1.8f};
    case HAMMER:
        return (Point){.8f, 1.5f};
    case FIRE:
    case FLAME:
    case AXE:
        return (Point){.4f, .4f};
    case BULLET:
        return (Point){.85f, .65f};
    default:
        return (Point){.85f, .85f};
    }
}
static Point body(const Actor *a) {
    return hero(a->kind) ? (Point){.72f, a->power && !a->duck ? 1.78f : .88f} : size(a->kind);
}
static bool overlap(Point a, Point sa, Point b, Point sb) {
    return fabsf(a.x - b.x) < (sa.x + sb.x) * .5f && a.y < b.y + sb.y && b.y < a.y + sa.y;
}
static float gap(Point p, Point q) { return hypotf(p.x - q.x, p.y - q.y); }
static int tile(const Siege *g, int x, int y) {
    if (x < 0 || x >= g->width) {
        return STONE;
    }
    return y < 0 || y >= HEIGHT ? EMPTY : g->tiles[y][x];
}
static bool wall(int t) { return t != EMPTY && t != GOLD && t != HIDDEN; }
static bool solid(const Siege *g, int x, int y) { return wall(tile(g, x, y)); }
static bool clear(const Siege *g, Point p, Point s) {
    for (int x = floorf(p.x - s.x * .5f + .001f); x <= floorf(p.x + s.x * .5f - .001f); x++) {
        for (int y = floorf(p.y + .001f); y <= floorf(p.y + s.y - .001f); y++) {
            if (solid(g, x, y)) {
                return false;
            }
        }
    }
    return true;
}
static void level(Siege *g, int stage) {
    g->stage = stage;
    g->width = strlen(stages[stage][0]);
    const unsigned char code[256] = {
        ['X'] = GROUND, ['#'] = STONE, ['S'] = BRICK, ['Q'] = BONUS, ['!'] = BONUS,
        ['C'] = BONUS,  ['@'] = POWER, ['?'] = POWER, ['U'] = ITEM,  ['L'] = SECRET,
        ['1'] = HIDDEN, ['t'] = PIPE,  ['T'] = PIPE,  ['D'] = USED,  ['o'] = GOLD};
    for (int y = 0; y < HEIGHT; y++) {
        for (int x = 0; x < g->width; x++) {
            unsigned char c = stages[stage][y][x];
            if (c == 'M') {
                g->start = (Point){x + .5f, y};
            }
            if (c == 'F') {
                g->flag = (Point){x + .5f, y};
            }
            g->tiles[y][x] = code[c];
        }
    }
}
static Actor *actor(Siege *g, int seat) {
    int key = g->player[seat].body;
    return key ? g->actors + key - 1 : NULL;
}
static Actor *add(Siege *g, int k, int seat, Point p) {
    if (g->count >= ACTORS) {
        return NULL;
    }
    Actor *a = g->actors + g->count++;
    *a = (Actor){.kind = k,
                 .owner = seat,
                 .face = hero(k) ? 1 : -1,
                 .health = k == BOSS    ? 5
                           : k == POKEY ? 3
                                        : 1,
                 .p = p,
                 .anchor = p};
    return a;
}
static bool controlled(const Siege *g, const Actor *a) {
    return a->owner >= 0 && g->player[a->owner].body == (int)(a - g->actors) + 1;
}
static void remove_actor(Siege *g, Actor *a) {
    a->dead = true;
    if (controlled(g, a)) {
        g->player[a->owner].body = 0;
    }
}
static void compact(Siege *g) {
    int n = 0;
    for (int i = 0; i < g->count; i++) {
        Actor *a = g->actors + i;
        if (a->dead) {
            continue;
        }
        if (controlled(g, a)) {
            g->player[a->owner].body = n + 1;
        }
        g->actors[n++] = *a;
    }
    g->count = n;
}
static void respawn(Siege *g, int seat) {
    Player *p = g->player + seat;
    Actor *a = add(g, p->hero, seat, (Point){g->start.x + p->hero * .85f, g->start.y});
    if (!a) {
        return;
    }
    a->safe = g->tick + 120;
    p->body = g->count;
    p->respawn = p->hold = p->wait = 0;
}
static int owned(const Siege *g, int owner, int lo, int hi) {
    int n = 0;
    for (int i = 0; i < g->count; i++) {
        const Actor *a = g->actors + i;
        if (!a->dead && (owner < 0 || owner == a->owner) && a->kind >= lo && a->kind <= hi) {
            n++;
        }
    }
    return n;
}
static Actor *nearest(Siege *g, Point p) {
    Actor *best = NULL;
    for (int i = 0; i < g->n; i++) {
        Actor *a = actor(g, i);
        if (a && hero(a->kind) && (!best || gap(a->p, p) < gap(best->p, p))) {
            best = a;
        }
    }
    return best;
}
static int interval(LcRound *r, int k) {
    return k == LAVA ? 60 + lc_rand(r, 121) : k == CANNON ? 120 + lc_rand(r, 181) : 0;
}
enum { OK, BUSY, POOR, FULL, PROTECTED, BLOCKED, SUPPORT, CLOSE, OCCUPIED };
static const char *feedback[] = {"Deployed!",
                                 "Press Q to leave your current enemy",
                                 "Not enough coins",
                                 "Enemy limit reached",
                                 "Choose a tile beyond the protected start",
                                 "Blocked tile",
                                 "Place on solid ground",
                                 "Too close to a hero",
                                 "Occupied tile"};
static Point snap(int k, Point p) {
    return (Point){floorf(p.x) + .5f, k == CLOUD ? HEIGHT + 1 : floorf(p.y)};
}
static int allowed(const Siege *g, int seat, int k, Point pos) {
    const Player *p = g->player + seat;
    if (g->team || p->hero >= 0 || p->body || !enemy(k)) {
        return BUSY;
    }
    if (p->coins < cards[k - GOOMBA].price) {
        return POOR;
    }
    if (g->count >= ACTORS || owned(g, -1, GOOMBA, CANNON) >= 72 || owned(g, seat, GOOMBA, CANNON) >= 10) {
        return FULL;
    }
    Point s = size(k);
    if (!isfinite(pos.x + pos.y) || pos.x < 12 || pos.x > g->flag.x - 2 || pos.y < 2 ||
        pos.y + s.y > HEIGHT + 4) {
        return PROTECTED;
    }
    if (!clear(g, pos, s)) {
        return BLOCKED;
    }
    if ((k == PLANT || k == CANNON || k == LAVA) && clear(g, (Point){pos.x, pos.y - .05f}, s)) {
        return SUPPORT;
    }
    float radius = k == LONG_BAR ? 4.8f : k == SHORT_BAR ? 2.7f : 3.f;
    for (int j = 0; j < g->count; j++) {
        const Actor *a = g->actors + j;
        if (a->dead || a->kind >= MUSHROOM) {
            continue;
        }
        Point b = body(a);
        if (hero(a->kind) && hypotf(a->p.x - pos.x, a->p.y - pos.y + (b.y - s.y) * .5f) < radius) {
            return CLOSE;
        }
        if (overlap(a->p, b, pos, s)) {
            return OCCUPIED;
        }
    }
    return OK;
}
static int deploy(Siege *g, LcRound *r, int seat, int k, Point p) {
    p = snap(k, p);
    int error = allowed(g, seat, k, p);
    if (error) {
        return error;
    }
    Actor *a = add(g, k, seat, p);
    if (!a) {
        return FULL;
    }
    Player *player = g->player + seat;
    player->coins -= cards[k - GOOMBA].price;
    a->active = g->tick + (k >= SHORT_BAR ? 60 : 0);
    a->cool = a->active + interval(r, k);
    if (k < SHORT_BAR) {
        player->body = g->count;
        player->since = g->tick;
    }
    return OK;
}
