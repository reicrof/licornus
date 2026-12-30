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
// Positive yaw carries +Z toward +X, matching lc_forward.
static inline LcXZ lc_rotate(LcXZ p, float yaw) {
    float c = cosf(yaw), s = sinf(yaw);
    return (LcXZ){p.x * c + p.z * s, p.z * c - p.x * s};
}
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

static inline LcXZ lc_xz(LcVec p) { return (LcXZ){p.x, p.z}; }
static inline LcVec lc_xyz(LcXZ p, float y) { return (LcVec){p.x, y, p.z}; }
static inline LcVec lc_vadd(LcVec a, LcVec b) { return (LcVec){a.x + b.x, a.y + b.y, a.z + b.z}; }
static inline LcVec lc_vsub(LcVec a, LcVec b) { return (LcVec){a.x - b.x, a.y - b.y, a.z - b.z}; }
static inline LcVec lc_vmul(LcVec a, float k) { return (LcVec){a.x * k, a.y * k, a.z * k}; }
static inline float lc_vdot(LcVec a, LcVec b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static inline float lc_vlength(LcVec a) { return sqrtf(lc_vdot(a, a)); }
static inline LcVec lc_vunit(LcVec a) {
    float len = lc_vlength(a);
    return len > .000001f ? lc_vmul(a, 1 / len) : (LcVec){0};
}
static inline LcVec lc_vreflect(LcVec a, LcVec n) { return lc_vsub(a, lc_vmul(n, 2 * lc_vdot(a, n))); }
// The camera looks down -Z at yaw 0, unlike a model's +Z forward.
static inline LcVec lc_aim(float yaw, float pitch) {
    return (LcVec){sinf(yaw) * cosf(pitch), sinf(pitch), -cosf(yaw) * cosf(pitch)};
}
// Fraction of this displacement to the first hit, or 2 for a miss. Use relative motion for moving targets.
static inline float lc_cast_sphere(LcVec delta, LcVec travel, float radius) {
    float c = lc_vdot(delta, delta) - radius * radius;
    if (c <= 0) {
        return 0;
    }
    float b = lc_vdot(delta, travel), a = lc_vdot(travel, travel);
    if (b >= 0 || a < 1.e-12f) {
        return 2;
    }
    float h = b * b - a * c;
    if (h < 0) {
        return 2;
    }
    float t = c / (-b + sqrtf(h));
    return t <= 1 ? t : 2;
}
static inline bool lc_clip_slab(float at, float travel, float extent, float *enter, float *leave) {
    if (fabsf(travel) < 1.e-8f) {
        return fabsf(at) <= extent;
    }
    float x = (-extent - at) / travel, y = (extent - at) / travel;
    *enter = fmaxf(*enter, fminf(x, y));
    *leave = fminf(*leave, fmaxf(x, y));
    return *enter <= *leave;
}
static inline float lc_cast_box(LcVec offset, LcVec travel, LcVec half, LcVec *normal) {
    float t = -INFINITY, end = 1;
    if (!lc_clip_slab(offset.x, travel.x, half.x, &t, &end)) {
        return 2;
    }
    LcVec n = {travel.x > 0 ? -1 : 1, 0, 0};
    float last = t;
    if (!lc_clip_slab(offset.y, travel.y, half.y, &t, &end)) {
        return 2;
    }
    if (t > last) {
        n = (LcVec){0, travel.y > 0 ? -1 : 1, 0};
    }
    last = t;
    if (!lc_clip_slab(offset.z, travel.z, half.z, &t, &end) || t < -.00001f) {
        return 2;
    }
    if (t > last) {
        n = (LcVec){0, 0, travel.z > 0 ? -1 : 1};
    }
    if (normal) {
        *normal = n;
    }
    return fmaxf(t, 0);
}
static inline float lc_cast_cylinder(LcVec delta, LcVec travel, float radius, float low, float high) {
    float t = 0, end = 1;
    if (!lc_clip_slab(delta.y - .5f * (low + high), travel.y, .5f * (high - low), &t, &end)) {
        return 2;
    }
    LcVec offset = lc_vadd(delta, lc_vmul(travel, t));
    offset.y = travel.y = 0;
    float fraction = lc_cast_sphere(offset, lc_vmul(travel, end - t), radius);
    return fraction <= 1 ? t + (end - t) * fraction : 2;
}
