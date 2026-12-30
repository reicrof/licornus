// Course coordinates increase toward the guard, drawn at world Z = -guardDistance.
static bool blocked(const Race *c, LcVec a, LcVec b) {
    if (fabsf(a.z - b.z) < .0001f) {
        return false;
    }
    for (unsigned j = 0; j < c->wallCount; j++) {
        const Wall *w = &c->walls[j];
        float t = (w->at.d + a.z) / (a.z - b.z);
        if (w->broken || t <= 0 || t >= 1) {
            continue;
        }
        float y = a.y + (b.y - a.y) * t, x = a.x + (b.x - a.x) * t;
        if (y < w->height && (w->material != BOARD || y >= 1.2f) && fabsf(x - w->at.x) < w->width * .5f) {
            return true;
        }
    }
    return false;
}

static bool hidden_shove(const LcRoster *team, const LcRound *r, unsigned i) {
    unsigned j = lc_shove_target(team, r, i);
    if (j >= r->count) {
        return false;
    }
    const LcCharacter *p = team->body[i], *q = team->body[j];
    return q->distance > p->distance &&
           fabsf(p->x * (guardDistance - q->distance) / (guardDistance - p->distance) - q->x) < .32f;
}

static float wave_radius(const Race *c, unsigned index, float now) {
    float age = now - c->impact - index * 1.2f;
    // The leading edge slows from 42 m/s to 18 m/s over the course.
    if (age <= 0 || age > 125.f / 24 * logf(42.f / 18)) {
        return 0;
    }
    return 125.f * 42 / 24 * (1 - expf(-24 * age / 125));
}
// A wall absorbs the intercepted arc permanently. Query its state at
// crossing time, so an explosion later in the round cannot restore the arc.
static bool wave_blocked(const Race *c, unsigned k, float x, float d) {
    float dz = guardDistance - d;
    if (dz <= 0) {
        return false;
    }
    for (unsigned j = 0; j < c->wallCount; j++) {
        const Wall *w = c->walls + j;
        if (w->at.d <= d || w->material == BOARD) {
            continue;
        }
        float depth = guardDistance - w->at.d;
        float hit = x * depth / dz;
        if (fabsf(hit - w->at.x) > w->width * .5f) {
            continue;
        }
        if (!w->broken || wave_radius(c, k, w->broken) >= hypotf(hit, depth)) {
            return true;
        }
    }
    return false;
}
static void attacks(Race *c, LcRound *r) {
    if (c->fuse > r->time) {
        int beep = (int)ceilf((c->fuse - r->time) * 4);
        if (beep != c->nextBeep && (beep <= 4 || !(beep % 2))) {
            lc_sound(r, "beep");
        }
        c->nextBeep = beep;
    }
    if (c->feint > 0 && lc_crossed(r->time, c->feint + .43f, r->dt)) {
        lc_cue(&c->audio.out, c->feintRight ? "feint_right" : "feint", LC_VOICE, 0);
    }
    for (unsigned k = 0; k < c->waves; k++) {
        if (wave_radius(c, k, r->time) > 0 && !wave_radius(c, k, r->time - r->dt)) {
            lc_sound(r, "pound");
        }
    }
}
static void signal_step(Race *c, LcRound *r) {
    attacks(c, r);
    if (c->signal == FADE && c->thrown && lc_crossed(r->time, c->until - .2f, r->dt)) {
        lc_sound(r, "off");
    }
    if (r->time < c->until) {
        return;
    }
    c->signal = (c->signal + 1) % 6;
    float durations[] = {1.5f + lc_rand(r, 2001) * .001f, .65f, .2f,
                         1.4f + lc_rand(r, 1601) * .001f, .2f,  .8f};
    c->since = r->time;
    c->until = r->time + durations[c->signal];
    for (unsigned i = 1; i < r->count; i++) {
        c->runner[i].react = r->time + .10f + .001f * lc_rand(r, 765);
    }
    if (c->signal == TURN || c->signal == RETURN) {
        c->clockwise = lc_draw(&c->audio.seed, 2) != 0;
    }
    if (c->signal == RETURN) {
        c->flip = lc_draw(&c->audio.seed, 4) == 0;
        if (c->flip) {
            lc_cue(&c->audio.out, "flip", LC_VOICE, 0);
        }
    }
    if (c->signal == CHARGE) {
        lc_sound(r, "charge");
        c->audio.redDeaths = 0;
        announce_light(&c->audio, true, 0);
        c->audio.redCallEnd = r->time + 1.1f;
    }
    if (c->signal == RED) {
        lc_sound(r, "armed");
    }
    if (c->signal == FADE) {
        c->attack = lc_rand(r, 2) ? THROW_BOMB : NONE;
        if (c->attack == THROW_BOMB) {
            c->launch = r->time + 1.16f * .37023926f;
            c->thrown = false;
            for (unsigned j = 0; j < r->count; j++) {
                Runner *p = &c->runner[c->target++ % r->count];
                if (p->respawn) {
                    continue;
                }
                c->bomb = (Point){p->body.x, fminf(108, p->body.distance + 5)};
                c->thrown = true;
                c->until += 1.16f;
                if (lc_draw(&c->audio.seed, 4) == 0) {
                    lc_cue(&c->audio.out, "taunt", LC_VOICE, 0);
                }
                break;
            }
        }
    }
    if (c->signal == FADE && !c->thrown) {
        lc_sound(r, "off");
    }
    if (c->signal == GREEN) {
        announce_light(&c->audio, false, 0);
        c->waves = 0;
        c->feint = 0;
        if (c->attack == THROW_BOMB && c->thrown) {
            c->fuse = r->time + fuseSeconds;
            c->thrown = false;
        }
        unsigned pick = lc_rand(r, 1000);
        c->attack = pick < 250 ? POUND : pick < 525 ? FEINT : NONE;
        if (c->attack == POUND) {
            c->impact = c->until + .75f;
            c->waves = 2 + lc_rand(r, 4);
            c->until = c->impact + (c->waves - 1) * 1.2f + 125.f / 24 * logf(42.f / 18) + .6f;
            for (unsigned i = 0; i < r->count; i++) {
                c->runner[i].wave = 0;
            }
        } else if (c->attack == FEINT) {
            c->feintRight = lc_draw(&c->audio.seed, 2) != 0;
            c->feint = c->until;
            c->until = c->feint + .86f + .8f + .001f * lc_rand(r, 801);
        }
    }
}
