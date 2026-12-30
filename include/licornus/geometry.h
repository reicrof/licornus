#pragma once
// Pure XZ math. A model faces +Z at yaw zero. Course distance is -Z.
typedef struct {
    float x, z;
} LcXZ;
static inline LcXZ lc_add(LcXZ a, LcXZ b) { return (LcXZ){a.x + b.x, a.z + b.z}; }
static inline LcXZ lc_sub(LcXZ a, LcXZ b) { return (LcXZ){a.x - b.x, a.z - b.z}; }
static inline LcXZ lc_mul(LcXZ a, float s) { return (LcXZ){a.x * s, a.z * s}; }
static inline float lc_dot(LcXZ a, LcXZ b) { return a.x * b.x + a.z * b.z; }
static inline float lc_cross(LcXZ a, LcXZ b) { return a.x * b.z - a.z * b.x; }
static inline float lc_length(LcXZ a) { return sqrtf(lc_dot(a, a)); }
static inline float lc_dist(LcXZ a, LcXZ b) { return lc_length(lc_sub(a, b)); }
static inline LcXZ lc_direction(LcXZ a) {
    float len = lc_length(a);
    return len > .0001f ? lc_mul(a, 1 / len) : (LcXZ){0};
}
static inline LcXZ lc_limit(LcXZ v, float maximum) {
    if (!(maximum > 0)) {
        return (LcXZ){0};
    }
    float len = lc_length(v);
    return len > maximum ? lc_mul(v, maximum / len) : v;
}
static inline LcXZ lc_forward(float a) { return (LcXZ){sinf(a), cosf(a)}; }
static inline float lc_bearing(LcXZ a) { return atan2f(a.x, a.z); }
static inline LcXZ lc_reflect(LcXZ a, LcXZ normal) {
    return lc_sub(a, lc_mul(normal, 2 * lc_dot(a, normal)));
}

// Relative displacement over one tick. Return the nearest approach and optionally its time.
static inline float lc_sweep(LcXZ start, LcXZ travel, float *fraction) {
    float t = lc_clamp(-lc_dot(start, travel) / fmaxf(.00001f, lc_dot(travel, travel)), 0, 1);
    if (fraction) {
        *fraction = t;
    }
    return lc_length(lc_add(start, lc_mul(travel, t)));
}
static inline float lc_smooth(float t) {
    t = lc_clamp(t, 0, 1);
    return t * t * (3 - 2 * t);
}
