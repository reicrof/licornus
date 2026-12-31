// Body-space samples keep the rules independent of visual animation and replay playback.
// Limbs share indices with the SDK skin regions. A torso hit never removes a branch.
enum { TORSO = LC_REGION_COUNT };
static unsigned exposed(const Race *c, const Runner *p) {
    unsigned mask = 0;
    LcVec eye = {0, 3.615f, -guardDistance};
    for (unsigned j = 0; j <= TORSO; j++) {
        if (!(p->body.missing & (1u << j)) && !blocked(c, eye, lc_body_point(&p->body, j))) {
            mask |= 1u << j;
        }
    }
    return mask;
}

static float drain(const Runner *p) {
    float rate = 5.f * p->torsoHits + p->headHits;
    for (unsigned j = 0; j < LC_HEAD; j++) {
        if (p->body.missing & (1u << j)) {
            rate += 2.5f;
        }
    }
    return rate;
}

static void separate(Runner *p, LcRegion part, LcVec at, LcVec from) {
    if (lc_character_cut(&p->body, part, at, from) && lc_no_arms(&p->body)) {
        p->held = EMPTY;
    }
}

static void wounded(Race *c, LcRound *r, unsigned i, bool laser, LcVec at, bool fatal) {
    Runner *p = c->runner + i;
    p->hit = at;
    p->hitTick = lc_event_tick(r);
    p->hitUntil = r->time + .27f;
    p->laser = laser;
    p->safeUntil = r->time + 1;
    if (fatal) {
        caught(c, r, i, laser);
    } else {
        penalty_audio(&c->audio, r, laser, false);
        trip(c, p, r);
        lc_highlight(r, i, laser ? "Under fire" : "Blast survivor", 32);
    }
}

static bool shoot(Race *c, LcRound *r, unsigned i) {
    Runner *p = c->runner + i;
    unsigned mask = exposed(c, p);
    if (!mask || r->time < p->safeUntil || p->respawn) {
        return false;
    }
    float distance = hypotf(p->body.x, guardDistance - p->body.distance);
    float headWeight = 1 + 4 * lc_clamp((30 - distance) / 28, 0, 1);
    float total = 0;
    for (unsigned j = 0; j <= TORSO; j++) {
        if (mask & (1u << j)) {
            total += j == LC_HEAD ? headWeight : 1;
        }
    }
    float choice = lc_draw(&c->shotSeed, 65536) * (total / 65536);
    for (unsigned j = 0; j <= TORSO; j++) {
        if (!(mask & (1u << j))) {
            continue;
        }
        choice -= j == LC_HEAD ? headWeight : 1;
        if (choice >= 0) {
            continue;
        }
        LcVec hit = lc_body_point(&p->body, j);
        if (j == TORSO) {
            p->torsoHits++;
        } else {
            separate(p, (LcRegion)j, hit, (LcVec){0, 3.615f, -guardDistance});
        }
        wounded(c, r, i, true, hit, j == LC_HEAD);
        return true;
    }
    return false;
}

// Resolve the whole blast against the intact cover and the pre-hit posture.
// A glancing hit can injure the head or torso without engulfing the runner.
static void blast_hit(Race *c, LcRound *r, unsigned i) {
    Runner *p = c->runner + i;
    LcVec from = {c->bomb.x, .35f, -c->bomb.d}, at = {0};
    unsigned cut = 0;
    bool touched = false, fatal = false;
    LcVec points[TORSO + 1];
    for (unsigned j = 0; j <= TORSO; j++) {
        if (p->body.missing & (1u << j)) {
            continue;
        }
        LcVec v = points[j] = lc_body_point(&p->body, j);
        float dist = hypotf(hypotf(v.x - from.x, v.z - from.z), v.y - from.y);
        float radius = j == TORSO ? .33f : j == LC_HEAD ? .24f : .14f;
        if (dist > blastRadius + radius || blocked(c, from, v)) {
            continue;
        }
        touched = true;
        at = v;
        if (j < LC_HEAD) {
            cut |= 1u << j;
        } else if (dist + radius <= blastRadius) {
            fatal = true;
        } else if (j == LC_HEAD) {
            p->headHits++;
        } else {
            p->torsoHits++;
        }
    }
    if (!touched) {
        return;
    }
    for (unsigned j = 0; j < LC_HEAD; j++) {
        if (cut & (1u << j)) {
            separate(p, (LcRegion)j, points[j], from);
        }
    }
    wounded(c, r, i, false, at, fatal);
}
