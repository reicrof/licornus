#include <licornus/game.h>

enum { DURATION = 30, EDGE = 9 };
typedef struct {
    LcCharacter body[LC_PLAYERS];
    unsigned it, ticks[LC_PLAYERS];
    float safeUntil;
} Tag;

static LcIntent bot(const Tag *g, unsigned i, unsigned count) {
    const LcCharacter *p = g->body + i;
    bool chasing = i == g->it;
    float nearest = 100;
    LcIntent in = {0};
    for (unsigned j = 0; j < count; ++j) {
        if (i == j || (!chasing && j != g->it)) {
            continue;
        }
        float x = g->body[j].x - p->x, d = g->body[j].distance - p->distance;
        float gap = hypotf(x, d);
        if (gap < nearest) {
            nearest = gap;
            in = (LcIntent){.x = chasing ? x : -x,
                            .d = chasing ? d : -d,
                            .shove = chasing && gap < 1.65f,
                            .sprint = chasing && gap > 5};
        }
    }
    if (!chasing) {
        if (fabsf(p->x) > EDGE - 1) {
            in.x = -p->x * .4f;
        }
        if (fabsf(p->distance) > EDGE - 1) {
            in.d = -p->distance * .4f;
        }
    }
    return in;
}

static void initialize(void *data, LcRound *r, const LcPregameContext *context) {
    const LcSettings *settings = &context->settings;
    (void)settings;
    Tag *g = data;
    for (unsigned i = 0; i < r->count; ++i) {
        float a = i * 2 * LC_PI / r->count;
        g->body[i] = lc_character_spawn((LcVec){5 * sinf(a), 0, 5 * cosf(a)}, r->capabilities);
    }
}

static void step(void *data, LcRound *r) {
    Tag *g = data;
    LcRoster team = {0};
    for (unsigned i = 0; i < r->count; ++i) {
        team.body[i] = &g->body[i];
    }
    ++g->ticks[g->it];
    for (unsigned i = 0; i < r->count; ++i) {
        g->body[i].speed = i == g->it ? 6 : 5;
        team.input[i] = i ? bot(g, i, r->count) : lc_player_intent(lc_input(r));
    }
    LcTouches hit;
    lc_characters_touch(&team, r, r->time < g->safeUntil ? 0 : ~(1u << g->it), &hit);
    unsigned touched = hit.shove[g->it] | hit.tackle[g->it];
    unsigned best = 0;
    for (unsigned i = 0; i < r->count; ++i) {
        LcCharacter *p = team.body[i];
        p->x = lc_clamp(p->x, -EDGE, EDGE);
        p->distance = lc_clamp(p->distance, -EDGE, EDGE);
        if (touched & (1u << i)) {
            lc_highlight(r, g->it, "Tagged!", 60 + (int)r->time);
            lc_badge(r, g->it);
            g->it = i;
            g->safeUntil = r->time + 1.5f;
            touched = 0;
        }
        if (g->ticks[i] < g->ticks[best]) {
            best = i;
        }
    }
    if (r->time + r->dt >= DURATION) {
        lc_highlight(r, best, "Great escape", 1);
        lc_win(r, best);
    }
}

static void draw(const void *data, const LcRound *r, LcScene *s) {
    const Tag *g = data;
    lc_floor(s, EDGE * 2 + 2);
    s->nameplates = true;
    for (unsigned i = 0; i < r->count; ++i) {
        lc_character_draw(g->body + i, i, r, s);
    }
    const LcCharacter *p = g->body + g->it;
    lc_ring(s, p->x, .035f, -p->distance, .68f, .12f, 0xff3547, 24);
    lc_heading(s, "%s    %02d", g->it ? "Stay clear" : "You're It",
               (int)ceilf(fmaxf(0, DURATION - r->time)));
    lc_detail(s, "Your time as It    %.1f s", g->ticks[0] * r->dt);
    lc_character_ability(g->body, r, s);
    LcCameraProfile view = lc_camera_profile(LC_CHASE);
    lc_character_view_profile(s, g->body, 0, r, &view);
}

LC_GAME(.initialize = initialize, .practice = {.mode = LC_GAME_PRACTICE},
        .cinematic = {.policy = LC_NO_CINEMATIC}, .id = "tag", .state_size = sizeof(Tag), .step = step,
        .draw = draw, .badge = "Pass it on", .description = "Tag another player.")
