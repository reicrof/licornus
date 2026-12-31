#include "game.c"
#include <assert.h>
int main(void) {
    enum { LAST_PLAYER = LC_PLAYERS - 1 };
    Tag remote = {0};
    LcRound online = {.count = LC_PLAYERS, .routedInputs = true, .humans = (1u << LC_PLAYERS) - 1,
                      .dt = 1.f / 60, .capabilities = LC_MOVE, .winner = -1};
    initialize(&remote, &online, &(LcPregameContext){0});
    float before = remote.body[LAST_PLAYER].distance;
    online.inputs[LAST_PLAYER] = (LcInput){.active = true, .held = BOOST};
    step(&remote, &online);
    assert(remote.body[LAST_PLAYER].distance > before);
    assert(!remote.body[0].moving && remote.body[LAST_PLAYER].moving);
    const unsigned counts[] = {2, 12, LC_PLAYERS};
    for (unsigned sample = 0; sample < sizeof counts / sizeof *counts; ++sample) {
        unsigned n = counts[sample];
        Tag g = {0};
        LcRound r = {
            .winner = -1, .count = n, .dt = 1.f / 60, .capabilities = LC_MOVE | LC_TACKLE | LC_SHOVE};
        initialize(&g, &r, &(LcPregameContext){0});
        step(&g, &r);
        g.body[1].x = 0;
        g.body[1].distance = g.body[0].distance + 1;
        r.pressed = SPRINT;
        r.held = BOOST;
        for (r.tick = 1; r.tick <= 1810 && r.winner == -1; ++r.tick) {
            r.time = r.tick * r.dt;
            step(&g, &r);
            r.pressed = r.held = 0;
            if (r.tick == 30) {
                assert(g.it == 1 && (r.badges & 1));
            }
            for (unsigned j = 0; j < n; ++j) {
                assert(!g.body[j].down);
            }
        }
        assert(r.winner >= 0 && r.rank > 1);
        for (unsigned j = 0; j < n; ++j) {
            assert(g.ticks[r.winner] <= g.ticks[j]);
        }
    }
}
