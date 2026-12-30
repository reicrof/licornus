#include <assert.h>
#include "game.c"
int main(void) {
    Ball rolling = {0};
    respawn(&rolling, &(Course){0});
    float quarter = ball_radius * LC_PI * .5f;
    roll(&rolling, (LcXZ){0, -quarter});
    assert(rolling.up.z < -.999f);
    roll(&rolling, (LcXZ){0, -quarter});
    assert(rolling.up.y < -.999f);
    roll(&rolling, (LcXZ){0, 2 * quarter});
    roll(&rolling, (LcXZ){quarter, 0});
    assert(rolling.up.x > .999f);
    unsigned finishes = 0;
    for (unsigned n = 2; n <= 12; ++n) {
        Race game = {0};
        LcRound r = {.count = n, .winner = -1, .dt = 1.f / 60, .seed = 1234 + n};
        initialize(&game, &r, NULL);
        Course *c = &game.course;
        Maze *m = &c->maze;
        assert(m->sectors >= 6 && m->sectors % n == 0 && m->rows >= 7 && m->rows <= 15);
        assert(c->count < 560 && fabsf(remaining(m, c->spawn) - m->distance[m->start]) < .001f);
        for (int i = 0; i < m->rows * COLUMNS; i++) {
            int next = m->next[i];
            assert(i == EXIT ? next == -1
                             : next >= 0 && open_edge(m, i, next) && m->distance[next] < m->distance[i]);
        }
        assert(closest(&game, n) == 0);
        for (int side = 0; side < 2; side++) {
            float boundary = (side ? 2.5f : -.5f) * m->angle;
            float at = radius(m, m->start);
            Ball test = {.at = polar(boundary + (side ? -.1f : .1f) / at, at)};
            LcXZ push;
            assert(collide(&test, c, &push));
            assert(fabsf(lc_cross(test.at, polar(boundary, 1))) >= .749f);
        }
        LcScene scene = {0};
        draw(&game, &r, &scene);
        assert(scene.plotSectors == (unsigned)m->sectors && scene.plot.count == c->count &&
               scene.plot.count * scene.plotSectors <= LC_RADIAL_LIMIT && scene.props == n + 1 &&
               scene.boxes < LC_BOXES);
        for (; r.tick < 3610 && r.winner == -1; ++r.tick) {
            r.time = r.tick * r.dt;
            r.sound[0] = 0;
            step(&game, &r);
        }
        assert(r.winner >= 0);
        finishes += r.time < 60;
        printf("%u players: %d rows, %u chords, %.1f s, seat %d\n", n, m->rows, c->count, r.time, r.winner);
    }
    assert(finishes >= 8);
    Race game = {0};
    LcRound r = {.count = 4, .practice = true, .winner = -1, .dt = 1.f / 60};
    initialize(&game, &r, NULL);
    Ball *b = game.ball;
    assert(game.course.count == 10);
    r.held = LEFT;
    for (int k = 0; k < 500 && !b->respawn; k++) {
        r.time = k * r.dt;
        step(&game, &r);
        assert(lc_length(b->velocity) <= 7.01f);
    }
    assert(b->respawn > 0 && b->shattered && b->hits == 3);
    r.time = b->respawn;
    r.held = 0;
    step(&game, &r);
    assert(b->hits == 0 && lc_dist(b->at, game.course.spawn) == 0);
    b->hits = 2;
    for (int k = 0; k < 301; ++k) {
        r.time += r.dt;
        step(&game, &r);
    }
    assert(b->hits == 1);
    b->at = game.course.goal;
    step(&game, &r);
    assert(r.winner == 0 && r.rank && !r.badges);
    Race timeout = {0};
    r = (LcRound){.count = 2, .winner = -1, .dt = 1.f / 60, .time = 60};
    initialize(&timeout, &r, NULL);
    timeout.ball[1].at = (LcXZ){1, 0};
    step(&timeout, &r);
    assert(r.winner == 1);
    return 0;
}
