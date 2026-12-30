// Units follow the Unity lane. The 500 m course is 40 units long.
typedef enum { REST, DRINK, RUN, WALK } Action;
typedef enum { CLEAR, STOP_BURP, STOP_SICK, BURPING, SICK } Penalty;
typedef struct {
    float progress, speed, deficit, drunk, stomach, nausea, empty, remaining;
    Penalty penalty;
    bool stopping;
    unsigned vomits;
} Runner;
static float run_speed(const Runner *p) { return 6 + (44 - p->deficit) * p->drunk; }
static float move(Runner *p, float target, float dt) {
    float start = p->speed;
    if (!target && !p->stopping && start < 15) {
        start = 0;
    }
    float rate = target > start ? 25 : 50;
    float transition = fminf(dt, fabsf(target - start) / rate);
    p->speed = start + lc_clamp(target - start, -rate * dt, rate * dt);
    p->stopping = !target && p->speed > 0;
    float distance = (start + p->speed) * .5f * transition + target * (dt - transition);
    p->progress = fminf(40, p->progress + distance / 45);
    return transition;
}
static void digest(Runner *p, float dt) {
    p->stomach = fmaxf(0, p->stomach - .05f * dt);
    p->nausea = fmaxf(0, p->nausea - .18f * dt);
}
static void restore(Runner *p, float dt) { p->deficit = fmaxf(0, p->deficit - .5f * dt); }
static void recover(Runner *p, float dt) {
    float paused = fminf(p->remaining, dt);
    digest(p, paused);
    restore(p, dt - paused);
    p->remaining -= paused;
    if (!p->remaining) {
        p->penalty = CLEAR;
    }
}
static void brake(Runner *p, float dt) {
    p->empty = 0;
    float used = move(p, 0, dt);
    restore(p, used);
    if (p->speed > 0) {
        return;
    }
    p->nausea = 0;
    if (p->penalty == STOP_SICK) {
        p->drunk = fmaxf(0, p->drunk - .5f * p->stomach);
        p->stomach = 0;
        p->vomits++;
        p->deficit = fminf(44, p->deficit + 10);
        p->penalty = SICK;
        p->remaining = 4.5f;
    } else {
        p->penalty = BURPING;
        p->remaining = 1;
    }
    recover(p, dt - used);
}
static void nausea(Runner *p, float amount) {
    p->nausea = fminf(1, p->nausea + amount);
    if (p->nausea >= 1 && !p->penalty) {
        p->penalty = p->stomach < .07f ? STOP_BURP : STOP_SICK;
    }
}
static float sympathy(float dx, float ahead) {
    if (ahead > 0 && ahead <= 5.2f && fabsf(dx) <= ahead) {
        return .3f;
    }
    return dx * dx + ahead * ahead <= 4 ? .1f : 0;
}
static bool empty(const Runner *p) { return !p->stomach && p->nausea > .6f; }
static void advance(Runner *p, Action action, float dt) {
    if (p->remaining) {
        recover(p, dt);
        return;
    }
    if (p->penalty) {
        brake(p, dt);
        return;
    }
    bool wasEmpty = empty(p);
    if (action == RUN) {
        float rate = (.35f + .09f * p->vomits) * p->stomach + .01f * p->vomits;
        float limit = rate > 0 ? (1 - p->nausea) / rate : INFINITY;
        float ran = fminf(limit, dt);
        move(p, run_speed(p), ran);
        restore(p, ran);
        p->stomach = fmaxf(0, p->stomach - .03f * ran);
        nausea(p, limit <= dt ? 1 : rate * ran);
        if (p->penalty) {
            brake(p, dt - ran);
        }
    } else {
        float braking = move(p, action == WALK ? 6 : 0, dt);
        restore(p, dt);
        float drinking = action == DRINK ? fminf(dt - braking, (1 - p->drunk) * 8) : 0;
        digest(p, dt - drinking);
        p->drunk = fminf(1, p->drunk + drinking / 8);
        p->stomach = fminf(1, p->stomach + drinking / 8);
        p->nausea = fmaxf(0, p->nausea - .18f * drinking);
    }
    if (!p->penalty && wasEmpty && empty(p)) {
        p->empty += dt;
        if (p->empty > 17) {
            p->penalty = STOP_BURP;
            brake(p, 0);
        }
    } else {
        p->empty = 0;
    }
}
static bool finished(const Runner *p) { return p->progress >= 40 && p->drunk >= 1 && !p->penalty; }
