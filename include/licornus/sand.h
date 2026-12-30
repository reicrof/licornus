#pragma once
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

// Supply confirmed contact endpoints in world XZ. Keep one zero-initialized
// cursor per moving object. A point stamp needs no cursor. Merge short
// collinear steps so one sliding object cannot evict every other track.
static inline void lc_sand_track(const LcSand *sand, LcSandTracks *tracks, unsigned *cursor, unsigned tick,
                                 LcSandTrackKind kind, LcXZ from, LcXZ to) {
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
                     .ax = (int16_t)lroundf(100 * a.x),
                     .az = (int16_t)lroundf(100 * a.z),
                     .bx = (int16_t)lroundf(100 * b.x),
                     .bz = (int16_t)lroundf(100 * b.z)};
    if (cursor && *cursor && tracks->sequence - *cursor < LC_SAND_TRACKS) {
        LcSandTrack *old = &tracks->ring[(*cursor - 1) % LC_SAND_TRACKS];
        if (old->kind == t.kind && (uint16_t)(tick - old->tick) <= 6 && old->bx == t.ax &&
            old->bz == t.az) {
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
