#pragma once
// Evaluate possible launch times with the real motor. Forecasts never award
// coins, break blocks or mutate the opponent's units.
static float predict(Siege *g, const Actor *a, int delay, int hold, const Actor *danger) {
    Actor q = *a;
    float best = 0;
    for (int t = 0; t < 106; t++) {
        Input in = {.x = 1, .run = true, .jump = t == delay, .hold = t >= delay && t < delay + hold};
        run(g, NULL, &q, in);
        if (q.p.y < .5f) {
            return -100 + t * .005f;
        }
        if (danger && q.p.x > danger->p.x - .8f + t * danger->v.x / 60 &&
            q.p.x < danger->p.x + .8f + t * danger->v.x / 60 && q.p.y < danger->p.y + body(danger).y &&
            q.p.y + body(&q).y > danger->p.y) {
            return -50 + t * .01f;
        }
        if (q.ground) {
            best = q.p.x - a->p.x;
        }
    }
    return (q.p.x - a->p.x) + .2f * best + .09f * fminf(q.p.y, 9) + .04f * q.v.x;
}
static Input runner(Siege *g, int seat) {
    Player *p = g->player + seat;
    Actor *a = actor(g, seat);
    Input in = {.x = 1, .run = true, .action = true, .hold = g->tick < p->hold};
    if (!a || !a->ground || g->tick < p->wait) {
        return in;
    }
    const Actor *danger = NULL;
    float d = 8;
    if (a->star <= g->tick && a->safe <= g->tick) {
        for (int j = 0; j < g->count; j++) {
            const Actor *b = g->actors + j;
            float dx = b->p.x - a->p.x;
            if (!b->dead && b->active <= g->tick + 30 && dx > 0 && dx < d && b->p.y < a->p.y + 3 &&
                (enemy(b->kind) || b->kind > FIRE)) {
                danger = b;
                d = dx;
            }
        }
    }
    float best = predict(g, a, -1, 0, danger);
    int delay = -1, hold = 0;
    for (int k = 0; k <= 54; k += 3) {
        for (int length = 14; length <= 44; length += 30) {
            float score = predict(g, a, k, length, danger) - k * .018f;
            if (score > best + .01f) {
                best = score;
                delay = k;
                hold = length;
            }
        }
    }
    if (delay >= 0 && (delay < 3 || fabsf(a->v.x) < .05f)) {
        in.jump = in.hold = true;
        p->hold = g->tick + hold;
    }
    p->wait = g->tick + (delay > 0 && delay < 6 ? delay : 6);
    return in;
}
static Input guard(Siege *g, LcRound *r, int i) {
    Player *p = g->player + i;
    Actor *a = actor(g, i);
    // Each bot guards one stretch of the stage. Do not pursue newly
    // spawned heroes or pile every enemy into the first screen.
    float post = 14 + (g->flag.x - 24) * (p->tie - g->heroes + .5f) / (g->n - g->heroes);
    if (!a) {
        if (p->think > g->tick || !p->coins) {
            return (Input){0};
        }
        p->think = g->tick + 24;
        Actor *lead = NULL;
        for (int j = 0; j < g->n; j++) {
            Actor *q = actor(g, j);
            if (q && hero(q->kind) && (!lead || lead->p.x < q->p.x)) {
                lead = q;
            }
        }
        if (!lead || lead->p.x < post - 28 || lead->p.x > post + 6) {
            return (Input){0};
        }
        for (int j = 0; j < 12; j++) {
            int k = GOOMBA + lc_rand(r, CARDS);
            if ((k >= SHORT_BAR && owned(g, i, SHORT_BAR, CANNON)) || (k == SUN && lc_rand(r, 3))) {
                continue;
            }
            float x = fmaxf(post - 5 + lc_rand(r, 10), lead->p.x + 5);
            int y = 2;
            while (y < 12 && solid(g, (int)x, y)) {
                y++;
            }
            if (k == SLAB) {
                y += 5;
            }
            if (flames(k)) {
                y += lc_rand(r, 3);
            }
            if (!deploy(g, r, i, k, (Point){x, y})) {
                p->think = g->tick + 510 + lc_rand(r, 350);
                break;
            }
        }
        return (Input){0};
    }
    Actor *target = nearest(g, a->p);
    if (!target) {
        return (Input){0};
    }
    float dx = target->p.x - a->p.x;
    if (g->tick > p->since + 660 && (fabsf(dx) > 12 || a->kind == PLANT || a->kind == SLAB)) {
        remove_actor(g, a);
        return (Input){0};
    }
    if (fabsf(dx) > 11 || (dx < 0 && a->p.x < post - 7) || (dx > 0 && a->p.x > post + 8)) {
        return (Input){0};
    }
    Input in = {.x = dx < 0 ? -1 : 1, .y = target->p.y < a->p.y ? -1 : 1, .hold = true};
    in.jump = a->ground && (!a->v.x || (fabsf(dx) < 4 && target->p.y > a->p.y + 1));
    in.action = fabsf(dx) < (a->kind == SLAB || a->kind == PLANT ? 3 : 10);
    return in;
}
