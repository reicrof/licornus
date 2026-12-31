#pragma once
// For scene.sandEvents, publish only one fixed tick of contact commands.
// A repeat draw reads the same commands until step runs again.
static inline void lc_sand_begin(LcSand *sand, LcSandTracks *tracks) {
    *sand = (LcSand){.center = sand->center, .width = sand->width};
    if (tracks) {
        *tracks = (LcSandTracks){0};
    }
}

// Submit contact sources and the last blast. The client accumulates long
// trails. A zero recovery selects the normal sand material and short queue.
static inline void lc_sand_surface(LcScene *scene, const LcSand *sand, unsigned tick, float recovery,
                                   const LcSandBlast *blast) {
    if (!sand || !scene || !(sand->width > 0 && sand->width <= 500)) {
        return;
    }
    scene->sand = *sand;
    scene->sand.tick = tick;
    LcSandHistory *h = &scene->sandHistory;
    if (recovery > 0 && recovery <= 600) {
        h->recovery = recovery;
    }
    if (blast && blast->radius > 0 && blast->radius <= 64 && blast->tick <= tick &&
        isfinite(blast->at.x + blast->at.y + blast->at.z)) {
        h->blast[0] = *blast;
    }
}

// Also used by older SDK 6 packages that publish an assembled journal.
static inline void lc_sand_record(LcSandHistory *h, const LcSand *s, float seconds) {
    if (!h || !s || !(seconds > 0 && seconds <= 600)) {
        return;
    }
    if (h->sequence > s->sequence || s->sequence - h->sequence > LC_CONTACTS) {
        h->count = 0;
        h->sequence = s->sequence > LC_CONTACTS ? s->sequence - LC_CONTACTS : 0;
    }
    h->recovery = seconds;
    while (h->sequence < s->sequence) {
        unsigned n = h->sequence++;
        h->contacts[n % LC_LONG_CONTACTS] = s->contacts[n % LC_CONTACTS];
        if (h->count < LC_LONG_CONTACTS) {
            ++h->count;
        }
    }
}
static inline void lc_sand_blast(LcSandHistory *h, unsigned tick, LcVec at, float radius) {
    if (!h || !(radius > 0 && radius <= 64) || !isfinite(at.x + at.y + at.z)) {
        return;
    }
    h->blast[1] = h->blast[0];
    h->blast[0] = (LcSandBlast){at, radius, tick};
}

// Distance-driven alternating plants. A lift or teleport breaks the stride.
typedef struct {
    float distance;
    bool right;
} LcGait;

static inline void lc_sand_step(LcSand *sand, LcGait *foot, unsigned tick, LcXZ from, LcXZ to,
                                bool grounded) {
    if (!sand->width) {
        return;
    }
    float d = lc_dist(from, to);
    if (!grounded || d > .85f) {
        *foot = (LcGait){0};
        return;
    }
    foot->distance += d;
    if (foot->distance < .89f || d < .0001f) {
        return;
    }
    foot->distance -= .89f;
    LcXZ dir = lc_direction(lc_sub(to, from));
    float side = (foot->right = !foot->right) ? .145f : -.145f;
    LcXZ at = {to.x + side * dir.z, to.z - side * dir.x};
    lc_imprint(sand, tick, lc_xyz(at, sand->center.y), lc_bearing(dir) + side * .51f, false);
}

// Merge short collinear steps. Solver contacts have a persistent local
// cursor. A game can just identify the source within its one-tick batch.
static inline void lc_sand_append(LcSandTracks *tracks, unsigned *cursor, LcSandTrack t) {
    unsigned found = 0;
    if (!cursor && t.source) {
        for (unsigned i = 0; i < tracks->sequence && i < LC_SAND_TRACKS; ++i) {
            unsigned n = tracks->sequence - i;
            if (tracks->ring[(n - 1) % LC_SAND_TRACKS].source == t.source) {
                found = n;
                break;
            }
        }
        cursor = &found;
    }
    if (cursor && *cursor && tracks->sequence - *cursor < LC_SAND_TRACKS) {
        LcSandTrack *old = &tracks->ring[(*cursor - 1) % LC_SAND_TRACKS];
        if (old->kind == t.kind && (uint16_t)(t.tick - old->tick) <= 6 && old->bx == t.ax &&
            old->bz == t.az) {
            LcXZ a = {.01f * t.ax, .01f * t.az}, b = {.01f * t.bx, .01f * t.bz};
            LcXZ start = {.01f * old->ax, .01f * old->az};
            LcXZ dir = lc_direction(lc_sub(b, start)), path = lc_sub(a, start);
            // Compare incoming and outgoing travel before collapsing the
            // segment. A bounce can return exactly to the first point.
            if (lc_dist(start, b) <= 2 && lc_dot(path, lc_sub(b, a)) >= 0 &&
                fabsf(lc_cross(dir, path)) < .018f) {
                old->bx = t.bx;
                old->bz = t.bz;
                old->tick = t.tick;
                return;
            }
        }
    }
    tracks->ring[tracks->sequence++ % LC_SAND_TRACKS] = t;
    if (cursor) {
        *cursor = tracks->sequence;
    }
}

static inline void lc_sand_segment(const LcSand *sand, LcSandTracks *tracks, unsigned *cursor,
                                   uint8_t source, unsigned tick, LcSandTrackKind kind, LcXZ from,
                                   LcXZ to) {
    LcXZ center = {sand->center.x, sand->center.z};
    LcXZ a = lc_sub(from, center), b = lc_sub(to, center);
    float edge = sand->width * .5f;
    if ((unsigned)kind > LC_TRACK_SKID ||
        !(edge > 0 && edge <= 250 && fabsf(a.x) <= edge && fabsf(a.z) <= edge && fabsf(b.x) <= edge &&
          fabsf(b.z) <= edge && lc_dist(a, b) <= 4)) {
        return;
    }
    LcSandTrack t = {.tick = (uint16_t)tick,
                     .kind = (uint8_t)kind,
                     .source = source,
                     .ax = (int16_t)lroundf(100 * a.x),
                     .az = (int16_t)lroundf(100 * a.z),
                     .bx = (int16_t)lroundf(100 * b.x),
                     .bz = (int16_t)lroundf(100 * b.z)};
    lc_sand_append(tracks, cursor, t);
}

// Supply confirmed contact endpoints in world XZ. A nonzero source slot
// identifies one sliding object across ticks. Zero keeps strokes separate.
static inline void lc_sand_stroke(const LcSand *sand, LcSandTracks *tracks, uint8_t source, unsigned tick,
                                  LcSandTrackKind kind, LcXZ from, LcXZ to) {
    lc_sand_segment(sand, tracks, NULL, source, tick, kind, from, to);
}

// Cursor-based producer for the local solver and older packages.
static inline void lc_sand_track(const LcSand *sand, LcSandTracks *tracks, unsigned *cursor, unsigned tick,
                                 LcSandTrackKind kind, LcXZ from, LcXZ to) {
    lc_sand_segment(sand, tracks, cursor, 0, tick, kind, from, to);
}
