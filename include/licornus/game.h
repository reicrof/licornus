#pragma once
// licornus game ABI. All values cross by pointer or as fixed-size C scalars.
// A game owns only its zero-initialized state, never host resources.
#include <stdint.h>
#include <stdbool.h>
#include <math.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#define LC_API 1
#define LC_PLAYERS 12
#define LC_PI 3.14159265f
#define LC_BOXES 768
enum {
    ACTION = 1,
    LEFT = 2,
    RIGHT = 4,
    BOOST = 8,
    GUARD = 16,
    THROW = 32,
    RECALL = 64,
    AIM_LEFT = 128,
    AIM_RIGHT = 256,
    AIM_UP = 512,
    AIM_DOWN = 1024
};
typedef struct {
    float x, y, z;
} LcVec;
typedef struct {
    LcVec at;
    float yaw, scale;
    uint32_t color;
    char name[32];
} LcProp;
typedef struct {
    LcVec at, size;
    float yaw, tilt;
    uint32_t color;
} LcBox;
typedef struct {
    LcVec at;
    float yaw, scale, time;
    char clip[32];
} LcActor;
// A copy of this presentation is all a replay needs. No asset pointers.
typedef struct {
    LcVec eye;
    float yaw, pitch, fov;
    LcActor actor[LC_PLAYERS];
    unsigned props;
    LcProp prop[128];
    unsigned boxes;
    LcBox box[LC_BOXES];
    char hud[96], detail[128];
    float meter;
    bool night, reticle;
    LcVec logoAt;
    float logoSize;
    // Tail extension preserves the original SDK 1 offsets used by existing packages.
    char face[LC_PLAYERS][32];
} LcScene;
typedef struct {
    unsigned count, tick, seed, held, pressed, released;
    float dt, time, aimX, aimY;
    uint32_t color[LC_PLAYERS], metal[2], logo;
    bool practice;
    int winner; // -1 running, -2 draw
    int rank, hero;
    unsigned badges;
    char event[56], sound[48];
} LcRound;
typedef struct {
    uint32_t api, size;
    const char *id, *badge, *description;
    uint32_t state_size;
    bool mouse_aim;
    void (*step)(void *, LcRound *);
    void (*draw)(const void *, const LcRound *, LcScene *);
    void (*preview)(const LcRound *, LcScene *);
} LcGame;
typedef struct {
    unsigned api, size;
    bool (*has)(const char *id, const char *type);
    unsigned sceneSize;
} LcHost;
typedef const LcGame *(*LcEntry)(const LcHost *);
#ifdef LC_PACKAGE
#ifdef _WIN32
#define LC_PUBLIC __declspec(dllexport)
#else
#define LC_PUBLIC __attribute__((visibility("default")))
#endif
#define LC_ENTRY licornus_game
#else
#define LC_PUBLIC
#endif
#define LC_GAME(...)                                                                                       \
    LC_PUBLIC const LcGame *LC_ENTRY(const LcHost *h) {                                                    \
        static const LcGame def = {.api = LC_API, .size = sizeof(LcGame), __VA_ARGS__};                    \
        return h && h->api == LC_API && h->size >= sizeof(*h) && h->sceneSize >= sizeof(LcScene) ? &def    \
                                                                                                 : NULL;   \
    }
static inline void lc_win(LcRound *r, int p) {
    if (r->winner == -1) {
        r->winner = p;
    }
}
static inline void lc_badge(LcRound *r, unsigned p) {
    if (p < r->count) {
        r->badges |= 1u << p;
    }
}
static inline void lc_highlight(LcRound *r, int p, const char *name, int rank) {
    if (rank > r->rank) {
        r->rank = rank;
        r->hero = p;
        snprintf(r->event, sizeof r->event, "%s", name);
    }
}
static inline void lc_sound(LcRound *r, const char *id) { snprintf(r->sound, sizeof r->sound, "%s", id); }
static inline unsigned lc_rand(LcRound *r, unsigned n) {
    r->seed = 1664525 * r->seed + 1013904223;
    return n ? (unsigned)(((uint64_t)r->seed * n) >> 32) : 0;
}
static inline float lc_clamp(float x, float lo, float hi) { return fmaxf(lo, fminf(hi, x)); }
static inline void lc_camera(LcScene *s, float x, float y, float z, float yaw, float pitch, float fov) {
    s->eye = (LcVec){x, y, z};
    s->yaw = yaw;
    s->pitch = pitch;
    s->fov = fov;
}
static inline LcBox *lc_box(LcScene *s, float x, float y, float z, float w, float h, float d,
                            uint32_t color) {
    if (s->boxes >= LC_BOXES) {
        return NULL;
    }
    LcBox *b = &s->box[s->boxes++];
    *b = (LcBox){{x, y, z}, {w, h, d}, 0, 0, color};
    return b;
}
static inline void lc_beam(LcScene *s, float ax, float az, float bx, float bz, float y, float width,
                           float height, uint32_t color) {
    float dx = bx - ax, dz = bz - az;
    LcBox *b = lc_box(s, (ax + bx) * .5f, y, (az + bz) * .5f, width, height, hypotf(dx, dz) + width, color);
    if (b) {
        b->yaw = atan2f(dx, dz);
    }
}
static inline bool lc_prop(LcScene *s, const char *name, float x, float y, float z, float yaw, float scale,
                           unsigned color) {
    if (s->props >= 128 || !name || strlen(name) >= 32 || !(scale > 0)) {
        return false;
    }
    LcProp *p = &s->prop[s->props++];
    *p = (LcProp){.at = {x, y, z}, .yaw = yaw, .scale = scale, .color = color};
    strcpy(p->name, name);
    return true;
}
static inline void lc_actor(LcScene *s, unsigned p, float x, float y, float z, float yaw, const char *clip,
                            float t) {
    if (!s || p >= LC_PLAYERS || !clip || strlen(clip) >= 32) {
        return;
    }
    s->actor[p] = (LcActor){.at = {x, y, z}, .scale = 1, .yaw = yaw, .time = t};
    snprintf(s->actor[p].clip, 32, "%s", clip);
}
static inline void lc_face(LcScene *s, unsigned player, const char *expression) {
    if (s && player < LC_PLAYERS) {
        snprintf(s->face[player], sizeof s->face[player], "%s",
                 expression && strlen(expression) < 32 ? expression : "");
    }
}
// These HUD slots share the host's typography and colors in practice and play.
static inline void lc_heading(LcScene *s, const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    vsnprintf(s->hud, sizeof s->hud, fmt, args);
    va_end(args);
}
static inline void lc_detail(LcScene *s, const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    vsnprintf(s->detail, sizeof s->detail, fmt, args);
    va_end(args);
}
static inline void lc_meter(LcScene *s, float f) { s->meter = lc_clamp(f, 0, 1); }
