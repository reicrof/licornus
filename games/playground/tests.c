#include <assert.h>
#define LC_ENTRY rules
#include "game.c"

static void advance(Playground *game, LcRound *r) {
    step(game, r);
    r->time = ++r->tick * r->dt;
    r->pressed = 0;
    r->laser.hit = false;
}

int main(void) {
    LcRound r = {
        .capabilities = LC_CHARACTER_ALL, .count = 1, .dt = 1.f / 60, .winner = -1, .practice = true};
    Playground game = {0};
    LcCharacter *p = game.players;
    LcScene frame = {0};
    initialize(&game, &r, &(LcPregameContext){0});
    r.held = BOOST;
    advance(&game, &r);
    draw(&game, &r, &frame);
    assert(p->distance > 0 && frame.floorMarks && !strcmp(frame.actor[0].clip, "run"));
    r.pressed = ACTION;
    advance(&game, &r);
    assert(p->y > 0);
    r.pressed = RECALL;
    advance(&game, &r);
    assert(p->down && !p->y && !p->moving);
    float stop = p->distance;
    for (unsigned t = 0; t < 60; t++) {
        advance(&game, &r);
    }
    assert(p->distance == stop && p->down);
    r.pressed = ACTION;
    advance(&game, &r);
    assert(!p->down && p->rise > r.time);
    frame = (LcScene){0};
    draw(&game, &r, &frame);
    assert(frame.recovering == 1 && !frame.falling);
    for (unsigned t = 0; t < (unsigned)ceilf(LC_RECOVERY_SECONDS / r.dt) + 5; t++) {
        advance(&game, &r);
    }
    assert(p->distance > stop && !p->y);
    r.laser.hit = true;
    r.laser.region = LC_RIGHT_LEG;
    r.laser.at = lc_body_point(p, LC_RIGHT_LEG);
    advance(&game, &r);
    assert(p->down && lc_crawling(p));
    assert(!lc_character_cut(p, LC_RIGHT_LEG, r.laser.at, r.laser.from));
    frame = (LcScene){0};
    draw(&game, &r, &frame);
    assert(frame.falling == 1 && frame.hidden[0] == (1u << LC_RIGHT_LEG));
    assert(frame.separation[0].regions == frame.hidden[0]);

    for (int t = 0; t < 60; t++) {
        advance(&game, &r);
    }
    r.pressed = ACTION;
    advance(&game, &r);
    float recoverAt = p->distance;
    for (int t = 0; t < (int)ceilf(LC_RECOVERY_SECONDS / r.dt) + 16; ++t) {
        advance(&game, &r);
    }
    frame = (LcScene){0};
    draw(&game, &r, &frame);
    assert(!frame.actorPitch[0] && !strcmp(frame.actor[0].clip, "crawl") && !frame.falling);
    assert(p->distance > recoverAt && frame.hidden[0] == (1u << LC_RIGHT_LEG));
    // Tackle the first walking bot from the starting position.
    r = (LcRound){.capabilities = LC_CHARACTER_ALL,
                  .count = 2,
                  .dt = 1.f / 60,
                  .held = BOOST,
                  .pressed = SPRINT,
                  .winner = -1};
    initialize(&game, &r, &(LcPregameContext){0});
    for (unsigned t = 0; t < 28; t++) {
        advance(&game, &r);
    }
    assert(p[1].down && !p->down && p->sprint > r.time && !p->missing);
    frame = (LcScene){0};
    draw(&game, &r, &frame);
    assert(!strcmp(frame.actor[0].clip, "tackle") && frame.falling == 2);

    // A restricted character ignores attacks, jumps and damage.
    *p = lc_character_spawn((LcVec){0}, LC_MOVE);
    LcRoster team = {.body = {p, p + 1}};
    LcIntent all = {.jump = true, .sprint = true, .shove = true, .d = 1};
    r.pressed = RECALL;
    team.input[0] = all;
    lc_characters_step(&team, &r);
    assert(p->distance > 0 && !p->down && !p->sprint && !p->y && !p->impact);
    assert(!lc_character_cut(p, LC_HEAD, (LcVec){0}, (LcVec){0}));
    assert(r.winner == -1);
}
