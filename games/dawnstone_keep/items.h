// One carried reward per runner. Item randomness never advances the light timer.
static void place_prizes(Race *c, unsigned seed) {
    c->itemSeed = seed ^ 0x174a8cu;
    for (int i = 0; i < PRIZES; i++) {
        Point at;
        for (int attempt = 0; attempt < 64; attempt++) {
            at = (Point){-23 + lc_draw(&c->itemSeed, 4601) * .01f,
                         12 + i * 9 + lc_draw(&c->itemSeed, 601) * .01f};
            bool free = true;
            for (unsigned j = 0; j < c->wallCount; j++) {
                Wall *w = c->walls + j;
                if (fabsf(w->at.x - at.x) < w->width * .5f + 1.4f && fabsf(w->at.d - at.d) < 2) {
                    free = false;
                }
            }
            for (int j = 0; j < ROCKS; j++) {
                if (hypotf(at.x - c->rock[j].x, at.d - c->rock[j].d) < 1.4f) {
                    free = false;
                }
            }
            if (free) {
                break;
            }
        }
        c->prizes[i].at = at;
    }
}

static enum Reward reward(Race *c, unsigned player, unsigned count) {
    unsigned ahead = 0;
    for (unsigned j = 0; j < count; j++) {
        ahead += c->runner[j].body.distance > c->runner[player].body.distance + .01f;
    }
    if (ahead >= (count + 1) / 2 && lc_draw(&c->itemSeed, 100) < 5) {
        return BLUE;
    }
    if (lc_draw(&c->itemSeed, 100) < 15) {
        return WOOFER;
    }
    unsigned chance = count > 1 ? 30 + 50 * ahead / (count - 1) : 50;
    return lc_draw(&c->itemSeed, 100) < chance ? SHELL : PEEL;
}

static int leader_target(const Race *c, const LcRound *r, unsigned owner) {
    int best = -1;
    for (unsigned i = 0; i < r->count; i++) {
        const Runner *q = c->runner + i;
        if (i != owner && !q->respawn && (q->outside || q->body.distance > 6.45f) &&
            (best < 0 || q->body.distance > c->runner[best].body.distance)) {
            best = (int)i;
        }
    }
    return best;
}

static Point throw_direction(const Race *c, const LcRound *r, unsigned i) {
    const Runner *p = c->runner + i;
    if (p->held == SHELL) {
        if (!i) {
            LcXZ aim = lc_forward(r->aimX);
            return (Point){aim.x, aim.z};
        }
        int target = leader_target(c, r, i);
        if (target >= 0) {
            const Runner *q = c->runner + target;
            float x = q->body.x - p->body.x, d = q->body.distance - p->body.distance, len = hypotf(x, d);
            if (len > .01f) {
                LcXZ aim = lc_direction((LcXZ){x, -d});
                return (Point){aim.x, -aim.z};
            }
        }
    }
    LcXZ facing = lc_forward(p->body.yaw);
    return (Point){facing.x, -facing.z};
}

static void use_reward(Race *c, LcRound *r, unsigned i) {
    Runner *p = c->runner + i;
    for (unsigned j = 0; j < OBJECTS; j++) {
        Object *o = c->objects + j;
        if (o->kind) {
            continue;
        }
        int target = p->held == BLUE ? leader_target(c, r, i) : 0;
        if (target < 0) {
            return;
        }
        Point facing = p->aim;
        float offset = p->held == PEEL ? -.65f : p->held == SHELL ? .5f : 0;
        *o = (Object){.owner = i,
                      .kind = p->held,
                      .since = r->time,
                      .dir = facing,
                      .at = {p->body.x + offset * facing.x, p->body.distance + offset * facing.d}};
        const char *sound[] = {"", "shell", "banana", "woofer", "blue"};
        if (!i || o->kind >= WOOFER) {
            lc_sound(r, sound[o->kind]);
        }
        if (o->kind == BLUE) {
            o->target = (unsigned)target;
        }
        p->held = EMPTY;
        return;
    }
}

enum Side { CLEAR, SIDE_X, SIDE_D };
static enum Side separate_wall(const Wall *w, float *x, float *d, float radius, float depth) {
    float dx = *x - w->at.x, dd = *d - w->at.d, width = w->width * .5f + radius;
    if (w->broken || fabsf(dx) >= width || fabsf(dd) >= depth) {
        return CLEAR;
    }
    if (width - fabsf(dx) < depth - fabsf(dd)) {
        *x = w->at.x + copysignf(width, dx);
        return SIDE_X;
    }
    *d = w->at.d + copysignf(depth, dd);
    return SIDE_D;
}

static bool advance_shell(const Race *c, Object *o, float dt) {
    Point next = {o->at.x + o->dir.x * 14 * dt, o->at.d + o->dir.d * 14 * dt};
    bool bounced = false;
    LcXZ velocity = {o->dir.x, -o->dir.d};
    if (fabsf(next.x) > 29.65f) {
        velocity = lc_reflect(velocity, (LcXZ){1, 0});
        next.x = lc_clamp(next.x, -29.65f, 29.65f);
        bounced = true;
    }
    if (next.d < .35f || next.d > FINISH - .35f) {
        velocity = lc_reflect(velocity, (LcXZ){0, 1});
        next.d = lc_clamp(next.d, .35f, FINISH - .35f);
        bounced = true;
    }
    o->dir = (Point){velocity.x, -velocity.z};
    for (unsigned k = 0; k < c->wallCount; k++) {
        const Wall *w = c->walls + k;
        if (w->material == BOARD) {
            continue;
        }
        enum Side side = separate_wall(w, &next.x, &next.d, .35f, .7f);
        if (side == CLEAR) {
            continue;
        }
        if (side == SIDE_X) {
            o->dir.x = copysignf(fabsf(o->dir.x), next.x - w->at.x);
        } else {
            o->dir.d = copysignf(fabsf(o->dir.d), next.d - w->at.d);
        }
        bounced = true;
    }
    o->at = next;
    return bounced;
}

static void seek_leader(Race *c, Object *o, LcRound *r) {
    Runner *q = c->runner + o->target;
    if (q->respawn) {
        o->kind = EMPTY;
        return;
    }
    float x = q->body.x - o->at.x, d = q->body.distance - o->at.d;
    float gap = hypotf(x, d);
    if (!o->dive && gap > 44 * r->dt) {
        if (r->time - o->since >= .175f) {
            o->at.x += x * 44 * r->dt / gap;
            o->at.d += d * 44 * r->dt / gap;
        }
        return;
    }
    if (!o->dive) {
        o->dive = r->time + .6f;
        lc_sound(r, "warning");
    }
    if (r->time < o->dive) {
        o->at = (Point){q->body.x, q->body.distance};
        return;
    }
    if (r->time - r->dt < o->dive) {
        lc_sound(r, "dive");
    }
    if (r->time < o->dive + .125f) {
        return;
    }
    lc_sound(r, "boom");
    lc_imprint(&c->sand, r->tick, (LcVec){o->at.x, 0, -o->at.d}, 0, true);
    for (unsigned j = 0; j < r->count; j++) {
        Runner *p = c->runner + j;
        if (!p->respawn && p->body.distance > 6.45f &&
            hypotf(p->body.x - o->at.x, p->body.distance - o->at.d) < 3) {
            trip(c, p, r);
            lc_highlight(r, o->owner, "Blue shell strike", 58);
        }
    }
    o->kind = EMPTY;
}

static void items(Race *c, LcRound *r) {
    if (!c->itemSeed) {
        return;
    }
    for (unsigned i = 0; i < r->count; i++) {
        Runner *p = c->runner + i;
        if (p->respawn || p->body.down || p->body.rise > r->time || p->body.sprint > r->time ||
            !lc_character_can(&p->body, LC_THROW)) {
            p->releaseAt = 0;
            continue;
        }
        if (p->releaseAt) {
            if (r->time >= p->releaseAt) {
                p->releaseAt = 0;
                if (p->held) {
                    use_reward(c, r, i);
                }
            }
            continue;
        }
        if (p->recovery > r->time) {
            continue;
        }
        if (p->held) {
            bool use = i ? c->signal == GREEN && r->time >= p->useAt : p->useItem;
            if (use && (p->held != BLUE || leader_target(c, r, i) >= 0)) {
                p->aim = throw_direction(c, r, i);
                p->releaseAt = r->time + .15f;
                p->recovery = r->time + .45f;
            }
            continue;
        }
        for (int k = 0; k < PRIZES; k++) {
            Prize *b = c->prizes + k;
            if (r->time < b->until || hypotf(b->at.x - p->body.x, b->at.d - p->body.distance) > .9f) {
                continue;
            }
            p->held = reward(c, i, r->count);
            p->useAt = r->time + .55f;
            b->until = r->time + 10;
            b->pickupTick = lc_event_tick(r);
            if (!i) {
                lc_sound(r, "pickup");
            }
            break;
        }
    }
    for (unsigned i = 0; i < OBJECTS; i++) {
        Object *o = c->objects + i;
        if (!o->kind) {
            continue;
        }
        float age = r->time - o->since;
        if (o->kind == BLUE) {
            seek_leader(c, o, r);
            continue;
        }
        if ((o->kind == WOOFER && age > 4.8f) || age > 30) {
            o->kind = EMPTY;
            continue;
        }
        Point prior = o->at;
        bool bounced = o->kind == SHELL && advance_shell(c, o, r->dt);
        if (o->kind == SHELL) {
            lc_sand_track(&c->sand, &c->tracks, &o->trail, r->tick, LC_TRACK_SLIDE,
                          (LcXZ){prior.x, -prior.d}, (LcXZ){o->at.x, -o->at.d});
        }
        if (bounced) {
            if (++o->bounces > 5) {
                o->kind = EMPTY;
                continue;
            }
            if (hypotf(c->runner[0].body.x - o->at.x, c->runner[0].body.distance - o->at.d) < 12) {
                lc_sound(r, "bounce");
            }
        }
        for (unsigned j = 0; j < r->count; j++) {
            Runner *p = c->runner + j;
            float gap = hypotf(o->at.x - p->body.x, o->at.d - p->body.distance);
            if (j == o->owner && !o->clear) {
                if (gap > 1) {
                    o->clear = true;
                }
                continue;
            }
            if (p->body.down || p->respawn || p->body.distance <= 6.45f) {
                continue;
            }
            if (o->kind == SHELL) {
                gap = lc_sweep((LcXZ){prior.x - p->body.x, p->body.distance - prior.d},
                               (LcXZ){o->at.x - prior.x, prior.d - o->at.d}, NULL);
            }
            if (o->kind == WOOFER) {
                if (j == o->owner || (o->hit & (1u << j)) || fabsf(gap - age * 26) > .58f) {
                    continue;
                }
                o->hit |= 1u << j;
                if (p->body.y > .35f) {
                    continue;
                }
            } else if (gap > .8f || p->body.y > (o->kind == PEEL ? .21f : .65f)) {
                continue;
            }
            trip(c, p, r);
            lc_highlight(r, o->owner,
                         o->kind == WOOFER ? "Bass drop"
                         : o->kind == PEEL ? "Banana slip"
                                           : "Shell strike",
                         49);
            if (o->kind != WOOFER) {
                lc_sound(r, o->kind == SHELL ? "break" : "slip");
                o->kind = EMPTY;
                break;
            }
        }
    }
}

static void draw_held_item(const Race *c, const LcRound *r, LcScene *s) {
    const Runner *p = c->runner;
    if (!lc_character_can(&p->body, LC_THROW) || !p->held || p->respawn || p->body.down ||
        p->body.sprint > r->time || p->body.rise > r->time || r->time < 0) {
        return;
    }
    Point facing = p->releaseAt ? p->aim : throw_direction(c, r, 0);
    if (p->held != WOOFER) {
        const char *mesh = p->held == PEEL ? "peel" : p->held == BLUE ? "blue" : "shell";
        float yaw = p->releaseAt ? atan2f(facing.x, -facing.d) : p->body.yaw;
        float reach = p->releaseAt ? lc_clamp(1 - (p->releaseAt - r->time) / .15f, 0, 1) : 0;
        float offset = (p->body.missing & (1u << LC_RIGHT_ARM) ? -.55f : .55f) * (1 - reach);
        float lift = lc_crawling(&p->body) ? .35f : .81f;
        lc_prop(s, mesh, p->body.x + offset * cosf(yaw) + reach * facing.x * .6f,
                p->body.y + lift + .32f * reach,
                -p->body.distance - offset * sinf(yaw) - reach * facing.d * .6f, yaw, .72f, 0xffffff);
    }
    if (p->held == SHELL) {
        return;
    } else if (p->held == BLUE) {
        int target = leader_target(c, r, 0);
        if (target >= 0) {
            const Runner *q = c->runner + target;
            lc_ring(s, q->body.x, .12f, -q->body.distance, .84f, .15f, 0x104de7, 30);
            lc_ring(s, q->body.x, 2.19f + q->body.y, -q->body.distance, .41f, .095f, 0x206cef, 24);
        }
    } else if (p->held == PEEL) {
        lc_ring(s, p->body.x - .65f * facing.x, .08f, -p->body.distance + .65f * facing.d, .39f, .08f,
                0xffb900, 22);
    } else {
        lc_ring(s, p->body.x, .08f, -p->body.distance, 1 + fmodf(r->time * 2, 2), .06f, 0x168ac2, 32);
    }
}

static void draw_items(const Race *c, const LcRound *r, LcScene *s) {
    if (!c->itemSeed) {
        return;
    }
    draw_held_item(c, r, s);
    for (int i = 0; i < PRIZES; i++) {
        const Prize *b = c->prizes + i;
        float x = b->at.x, z = -b->at.d;
        if (r->time < 0 || b->until <= r->time) {
            lc_prop(s, "prize", x, .98f + .12f * sinf(r->time * 3 + i), z, r->time * 1.7f + i, 1, 0xffffff);
        } else if (lc_event_now(r, b->pickupTick)) {
            lc_burst(s, LC_SPARK, x, 1, z, 0xffcc31, r->tick);
        }
    }
    for (int i = 0; i < OBJECTS; i++) {
        const Object *o = c->objects + i;
        if (!o->kind) {
            continue;
        }
        float age = r->time - o->since, x = o->at.x, z = -o->at.d;
        if (o->kind == WOOFER) {
            lc_ring(s, x, .16f, z, 26 * age, .26f, 0x4eceff, 64);
        } else if (o->kind == BLUE) {
            float dive = o->dive ? lc_clamp((r->time - o->dive) / .125f, 0, 1) : 0;
            float y = .35f + 3 * lc_clamp(age / .175f, 0, 1) * (1 - dive);
            lc_prop(s, "blue", x, y, z, age * 10, 1.3f, 0xffffff);
            if (o->dive) {
                lc_ring(s, x, .04f, z, 3, .1f, 0x338bff, 32);
            }
        } else {
            lc_prop(s, o->kind == PEEL ? "peel" : "shell", x, o->kind == PEEL ? .03f : .35f, z, age * 6, 1,
                    0xffffff);
        }
    }
}
