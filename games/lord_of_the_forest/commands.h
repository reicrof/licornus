#pragma once
static void bindings(const LcPregameContext *ctx, LcBindings *b) {
    (void)ctx;
    lc_bind_movement(b);
    lc_bind(b, "fly", ACTION, LC_KEY_SPACE, 0);
    lc_bind(b, "peck", THROW, LC_KEY_MOUSE_LEFT, 0);
    lc_bind(b, "spectate", RECALL, LC_KEY_TAB, 0);
}
static int select_seed(const Forest *g, const Bird *b) {
    float nearest = .42f;
    int found = -1;
    LcXZ ground = lc_add(b->at, lc_mul(b->facing, (b->y + .45f) / tanf(g->pitch)));
    LcXZ nut = lc_add(b->at, lc_mul(b->facing, (b->y + .29f) / tanf(g->pitch)));
    for (unsigned k = 0; k < g->cap; k++) {
        Seed s = g->seed[k];
        if (!s.present) {
            continue;
        }
        float d = lc_dist(s.at, ground);
        if (lc_dist(s.at, nut) < .15f) {
            d = 0;
        }
        if (d <= nearest) {
            found = (int)k;
            nearest = d;
        }
    }
    return found;
}
static Command control(Forest *g, const LcRound *r) {
    Bird *b = g->bird;
    Command c = {.seed = -1};
    if (!b->hp || !r->inputActive) {
        g->hold = 0;
        return c;
    }
    g->pitch = lc_clamp(atan2f(3, 4.5f) - r->aimY, LC_PI / 15, 65 * LC_PI / 180);
    c.look = b->facing = (LcXZ){sinf(r->aimX), -cosf(r->aimX)};
    LcIntent motion = lc_character_input(r);
    c.move = lc_limit((LcXZ){motion.x, -motion.d}, 1);
    c.fly = (r->held & ACTION) != 0;
    if (!b->flight || b->slam) {
        g->hold = 0;
        c.click = !b->slam && (r->pressed & THROW) != 0;
    } else {
        if (r->pressed & THROW) {
            g->hold = 1;
        } else if (g->hold && r->held & THROW) {
            g->hold++;
        }
        if (g->hold && r->released & THROW) {
            c.dive = g->hold >= 11;
            c.goal = ground_target(g, b);
            c.click = !c.dive;
            g->hold = 0;
        }
    }
    if (c.click) {
        c.seed = select_seed(g, b);
    }
    return c;
}
// Pick the nearest reachable target. Steer tangent to the first piece of cover.
static Command think(const Forest *g, const LcRound *r, unsigned i) {
    const Bird *b = g->bird + i;
    Command c = {.seed = -1};
    if (r->practice) {
        if (i == 1) {
            c.look = lc_mul(b->at, -1);
            c.click = r->tick % 60 == 0;
        }
        if (i == 2) {
            c.fly = r->tick % 240 < 50;
            c.dive = r->tick % 240 == 49;
            c.goal = b->at;
        }
        return c;
    }
    if (r->tick < 20 + i * 3) {
        return c;
    }
    float nearest = 100;
    const Bird *victim = NULL;
    LcXZ goal = {0};
    for (unsigned j = 0; j < r->count; j++) {
        const Bird *o = g->bird + j;
        if (i == j || !o->hp) {
            continue;
        }
        float d = lc_dist(o->at, b->at);
        if (d < nearest) {
            nearest = d;
            goal = o->at;
            victim = o;
        }
    }
    if (!victim) {
        return c;
    }
    bool flight = b->flight && !b->descending;
    int food = -1;
    if (b->hp < 4 && !flight && nearest > 1.35f) {
        float best = nearest + 1;
        for (unsigned k = 0; k < g->cap; k++) {
            Seed s = g->seed[k];
            float d = lc_dist(s.at, b->at);
            if (s.present && d < best) {
                best = d;
                goal = s.at;
                food = (int)k;
            }
        }
    }
    LcXZ delta = lc_sub(goal, b->at);
    float dist = lc_length(delta);
    c.look = lc_direction(delta);
    c.move = c.look;
    if (food >= 0 && dist < .9f && clear(g, b->at, .275f, goal, .15f, .025f, .025f)) {
        c.move = (LcXZ){0};
        c.click = true;
        c.seed = food;
        return c;
    }
    if (food < 0) {
        c.fly = (flight && b->flight > 65) || (victim->y > .65f && !b->charge && !b->flight) ||
                (!b->flight && !b->charge && dist > 3 && (r->tick + i * 127) % 385 < 14);
        if (flight && b->y > 1 && dist < 4 && victim->y < .65f && can_dive(g, b, goal)) {
            c.dive = true;
            c.goal = goal;
            return c;
        }
        if (dist < .93f) {
            c.move = (LcXZ){0};
        }
        c.click = dist < 1.32f && !b->cool && (r->tick + i * 7) % (6 + i % 6) == 0;
    }
    for (int j = 0; j < COVER; j++) {
        Cover o = g->obstacle[j];
        LcXZ travel = lc_limit(delta, 1.6f);
        if (b->y > o.height + .01f || !blocked(o, b->at, b->y, lc_add(b->at, travel), b->y, .285f, 0)) {
            continue;
        }
        LcXZ d = lc_sub(o.center, b->at);
        float angle = asinf(lc_clamp((o.radius + .31f) / fmaxf(.01f, lc_length(d)), 0, 1));
        c.move = lc_forward(lc_bearing(d) + (lc_cross(d, delta) > 0 ? -angle : angle));
        break;
    }
    return c;
}
