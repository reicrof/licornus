// Normalized lane coordinates are also used to draw the gates.
static const float rx = .018f, ry = .023f, finish = 1.25f;
static float gate(int k) { return .4f + .2f * k; }
static float opening(const Date *d, int k, float now) {
    return d->gap[k] + .07f * sinf(now * .75f + k * 1.7f);
}
static void swim(const Date *d, Suitor *s, float now, float dx, float dy) {
    s->x = lc_clamp(s->x + dx, 0, finish);
    for (int k = 0; k < GATES; ++k) {
        float left = gate(k) - rx, right = gate(k) + .035f + rx;
        if (s->x <= left || s->x >= right) {
            continue;
        }
        float center = opening(d, k, now);
        if (fabsf(s->y - center) > .09f - ry) {
            s->x = s->x < (left + right) * .5f ? left : right;
        } else {
            s->y = lc_clamp(s->y + dy, center - .09f + ry, center + .09f - ry);
            return;
        }
    }
    s->y = lc_clamp(s->y + dy, ry, 1 - ry);
}
static LcXZ steer(const Date *d, const LcRound *r, unsigned i) {
    if (!i) {
        return (LcXZ){!!(r->held & RIGHT) - !!(r->held & LEFT), !!(r->held & GUARD) - !!(r->held & BOOST)};
    }
    const Suitor *s = &d->seat[i];
    if (r->time < s->decide) {
        return (LcXZ){0};
    }
    for (int k = 0; k < GATES; ++k) {
        if (s->x >= gate(k) + .035f + rx) {
            continue;
        }
        float delta = opening(d, k, r->time) - s->y;
        return (LcXZ){1, lc_clamp(delta * 16, -1, 1)};
    }
    return (LcXZ){1, 0};
}
static void race_tick(Date *d, LcRound *r) {
    for (unsigned i = 0; i < r->count; ++i) {
        Suitor *s = &d->seat[i];
        LcXZ aim = steer(d, r, i);
        bool boost = (aim.x || aim.z) && (i ? s->stamina > .08f || s->x > 1.05f : !!(r->held & ACTION));
        float power = boost ? 1.3f + .7f * s->stamina : 1;
        float rate = s->interest <= -50 ? .25f : 1 + .005f * fmaxf(0, s->interest);
        swim(d, s, r->time, aim.x * .09f * power * rate * r->dt, aim.z * .18f * r->dt);
        s->stamina = lc_clamp(s->stamina + r->dt * (boost ? -.84f : .22f), 0, 1);
    }
    for (unsigned i = 0; i < r->count; ++i) {
        for (unsigned j = 0; j < i; ++j) {
            Suitor *a = &d->seat[i], *b = &d->seat[j];
            LcXZ delta = {(a->x - b->x) / (2 * rx), (a->y - b->y) / (2 * ry)};
            float dist = lc_length(delta);
            if (dist >= 1) {
                continue;
            }
            LcXZ u = dist > .001f ? lc_direction(delta) : (LcXZ){0, -1};
            float amount = (1 - dist) * fminf(1, r->dt * 8);
            swim(d, a, r->time, u.x * rx * amount, u.z * ry * amount);
            swim(d, b, r->time, -u.x * rx * amount, -u.z * ry * amount);
        }
    }
    for (unsigned i = 0; i < r->count; ++i) {
        if (d->seat[i].x >= finish) {
            d->finisher = i;
            d->photoTime = r->time;
            r->music = LC_MUSIC_SILENT;
            lc_sound(r, d->variant == 3 ? "altfinish" : "finish");
            break;
        }
    }
}
