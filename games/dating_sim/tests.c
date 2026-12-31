#include "game.c"
#include <assert.h>
int main(void) {
    for (unsigned seed = 1; seed < 128; seed++) {
        Date d = {0};
        LcRound r = {.count = 12, .seed = seed, .winner = -1, .dt = 1.f / 60};
        initialize(&d, &r, NULL);
        for (int p = 0; p < 12; p++) {
            Suitor *s = d.seat + p;
            unsigned seen = 0;
            for (int i = 0; i < QUESTIONS; i++) {
                seen |= 1u << s->deck[i];
            }
            assert(seen == (1u << QUESTIONS) - 1);
            assert((mask(s->topics) | mask(s->topics + 4)) == 255);
            assert((mask(s->topics) & d.likes) && (mask(s->topics + 4) & d.likes));
        }
        Suitor *s = d.seat;
        int wrong = 0;
        while (d.likes & (1u << topic(s, wrong))) {
            ++wrong;
        }
        LcRect hit = choice_rect(wrong);
        r.pointer = (LcPointer){
            .x = (hit.x + hit.w / 2) / 1280.f, .y = (hit.y + hit.h / 2) / 720.f, .inside = true};
        assert(hover(r.pointer) == wrong);
        LcScene board = {0};
        draw(&d, &r, &board);
        assert(board.canvas.count < 256 && board.canvas.images && board.canvas.used < 2048);
        r.pressed = THROW;
        step(&d, &r);
        assert(s->interest == -20 && s->lock == 2);
        r.time = 1.99f;
        step(&d, &r);
        assert(s->serial == 0);
        r.time = 2;
        step(&d, &r);
        assert(s->serial == 1 && !s->lock);
        for (int tries = 0; tries < 7 && !d.racing; tries++) {
            int good = 0;
            while (!(d.likes & (1u << topic(s, good)))) {
                ++good;
            }
            r.pressed = KEY_ONE << good;
            step(&d, &r);
            if (tries == 0) {
                assert(s->interest == -10);
            }
            if (tries == 1) {
                assert(s->interest == 5);
            }
        }
        assert(d.racing && s->interest == 100 && r.music == 6);
        s->x = gate(0) - rx;
        s->y = .05f;
        swim(&d, s, 0, .003f, 0);
        assert(s->x <= gate(0) - rx);
        s->y = d.gap[0];
        swim(&d, s, 0, .003f, 0);
        assert(s->x > gate(0) - rx);
        s->x = finish - .001f;
        r.held = RIGHT | ACTION;
        step(&d, &r);
        assert(d.finisher == 0 && r.winner == -1 && s->stamina < 1);
        LcScene scene = {0};
        draw(&d, &r, &scene);
        assert(scene.canvas.count < 256 && scene.canvas.images);
        r.time += 2.25f;
        step(&d, &r);
        assert(!r.winner && (r.badges & 1));
    }
    puts("Date deck, choice mapping, penalties, streaks, gates and photo finish passed");
}
