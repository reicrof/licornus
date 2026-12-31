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
// Shortest distance between closed line segments, including zero-length inputs.
static inline float lc_segment_gap(LcXZ a, LcXZ b, LcXZ c, LcXZ d) {
    LcXZ u = lc_sub(b, a), v = lc_sub(d, c), w = lc_sub(c, a);
    float det = lc_cross(u, v);
    if (fabsf(det) > 1.e-8f) {
        float s = lc_cross(w, v) / det, t = lc_cross(w, u) / det;
        if (s >= 0 && s <= 1 && t >= 0 && t <= 1) {
            return 0;
        }
    }
    return fminf(fminf(lc_sweep(w, v, NULL), lc_sweep(lc_sub(c, b), v, NULL)),
                 fminf(lc_sweep(lc_sub(a, c), u, NULL), lc_sweep(lc_sub(a, d), u, NULL)));
}
// Move a disk out of an axis-aligned box in local XZ coordinates.
static inline bool lc_push_disk(LcXZ *local, float radius, LcXZ half) {
    LcXZ nearest = {lc_clamp(local->x, -half.x, half.x), lc_clamp(local->z, -half.z, half.z)};
    LcXZ normal = lc_sub(*local, nearest);
    float d2 = lc_dot(normal, normal);
    if (d2 >= radius * radius) {
        return false;
    }
    if (d2 > 1e-10f) {
        *local = lc_add(nearest, lc_mul(normal, radius / sqrtf(d2)));
    } else if (half.x - fabsf(local->x) < half.z - fabsf(local->z)) {
        local->x = copysignf(half.x + radius, local->x);
    } else {
        local->z = copysignf(half.z + radius, local->z);
    }
    return true;
}
// Fraction at which a displacement leaves a circular arena. One is an unobstructed move.
static inline float lc_disk_exit(LcXZ at, LcXZ delta, float radius) {
    float c = lc_dot(at, at) - radius * radius;
    if (c > 0) {
        return 0;
    }
    LcXZ end = lc_add(at, delta);
    if (lc_dot(end, end) <= radius * radius) {
        return 1;
    }
    float a = lc_dot(delta, delta), b = lc_dot(at, delta);
    return a > 1e-12f ? lc_clamp((sqrtf(fmaxf(0, b * b - a * c)) - b) / a, 0, 1) : 1;
}
static inline unsigned lc_mix(unsigned a, unsigned b, float t) {
    t = lc_clamp(t, 0, 1);
    unsigned color = 0;
    for (int shift = 0; shift < 24; shift += 8) {
        float x = (a >> shift) & 255, y = (b >> shift) & 255;
        color |= (unsigned)(x + (y - x) * t + .5f) << shift;
    }
    return color;
}
static inline float lc_approach(float current, float target, float change) {
    return current + lc_clamp(target - current, -change, change);
}
static inline float lc_wrap_angle(float radians) { return atan2f(sinf(radians), cosf(radians)); }
static inline float lc_turn_toward(float heading, float target, float change) {
    return lc_wrap_angle(heading + lc_clamp(lc_wrap_angle(target - heading), -change, change));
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
static inline LcVec lc_vlerp(LcVec a, LcVec b, float t) { return lc_vadd(a, lc_vmul(lc_vsub(b, a), t)); }
// Cubic Hermite segment. Tangents are velocities per unit of track time.
static inline LcVec lc_hermite(LcVec a, LcVec b, LcVec va, LcVec vb, float duration, float t) {
    LcVec base = lc_vlerp(a, b, lc_smooth(t));
    return lc_vadd(base, lc_vmul(lc_vlerp(va, lc_vmul(vb, -1), t), duration * t * (1 - t)));
}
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

// Vertical capsule with sphere centres low and high above its base.
static inline float lc_cast_capsule(LcVec delta, LcVec travel, float radius, float low, float high) {
    float t = lc_cast_cylinder(delta, travel, radius, low, high);
    LcVec a = delta, b = delta;
    a.y -= low;
    b.y -= high;
    return fminf(t, fminf(lc_cast_sphere(a, travel, radius), lc_cast_sphere(b, travel, radius)));
}
static inline LcVec lc_vcross(LcVec a, LcVec b) {
    return (LcVec){a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
static inline LcVec lc_ray(LcVec forward, float verticalFov, float aspect, LcPointer pointer) {
    forward = lc_vunit(forward);
    LcVec right = lc_vunit((LcVec){-forward.z, 0, forward.x});
    if (!right.x && !right.z) {
        right = (LcVec){1, 0, 0};
    }
    LcVec up = lc_vcross(right, forward);
    float tangent = tanf(verticalFov * .5f);
    return lc_vunit(lc_vadd(forward, lc_vadd(lc_vmul(right, (2 * pointer.x - 1) * tangent * aspect),
                                             lc_vmul(up, (1 - 2 * pointer.y) * tangent))));
}
// Project a point onto the logical 16:9 canvas of a perspective or orthographic scene.
static inline bool lc_project(const LcScene *s, LcVec point, float *x, float *y) {
    if (!s || !x || !y || !(s->orthoHeight > 0 || (s->fov > 0 && s->fov < LC_PI))) {
        return false;
    }
    LcVec v = lc_vsub(point, s->eye), forward = lc_aim(s->yaw, s->pitch);
    LcVec right = {cosf(s->yaw), 0, sinf(s->yaw)};
    float distance = lc_vdot(v, forward);
    if (!(distance > .00001f)) {
        return false;
    }
    float factor = s->orthoHeight > 0 ? 720.f / s->orthoHeight : 360.f / (distance * tanf(s->fov * .5f));
    *x = 640 + lc_vdot(v, right) * factor;
    *y = 360 - lc_vdot(v, lc_vcross(right, forward)) * factor;
    return *x >= 0 && *x < 1280 && *y >= 0 && *y < 720;
}
// Downward pointer ray against the ground at y=0. Supply a stable horizon aim.
static inline LcVec lc_ground_hit(LcVec eye, LcVec ray, LcVec fallback) {
    return ray.y < -.00001f && eye.y >= 0 ? lc_vadd(eye, lc_vmul(ray, -eye.y / ray.y)) : fallback;
}
// First contact with a rounded box. Split at the six slab planes. Inside
// each interval the closest feature stays fixed and the distance is quadratic.
static inline float lc_cast_rounded_box(LcVec p, LcVec v, LcVec half, float radius) {
    float x[] = {p.x, p.y, p.z}, d[] = {v.x, v.y, v.z}, h[] = {half.x, half.y, half.z};
    float split[8] = {0, 1};
    int count = 2;
    for (int i = 0; i < 3; i++) {
        if (fabsf(x[i]) > h[i] + radius + fabsf(d[i])) {
            return 2;
        }
        if (fabsf(d[i]) < 1e-8f) {
            continue;
        }
        for (int sign = -1; sign <= 1; sign += 2) {
            float t = (sign * h[i] - x[i]) / d[i];
            if (t <= 0 || t >= 1) {
                continue;
            }
            int k = count++;
            while (k && split[k - 1] > t) {
                split[k] = split[k - 1];
                k--;
            }
            split[k] = t;
        }
    }
    for (int j = 1; j < count; j++) {
        float a = split[j - 1], b = split[j], mid = (a + b) * .5f, q[3] = {0}, w[3] = {0};
        for (int i = 0; i < 3; i++) {
            float at = x[i] + mid * d[i];
            if (fabsf(at) > h[i]) {
                q[i] = x[i] + a * d[i] - copysignf(h[i], at);
                w[i] = (b - a) * d[i];
            }
        }
        float f = lc_cast_sphere((LcVec){q[0], q[1], q[2]}, (LcVec){w[0], w[1], w[2]}, radius);
        if (f <= 1) {
            return a + f * (b - a);
        }
    }
    return 2;
}

// Swept sphere against a two-sided triangle, including rounded edges and vertices.
static inline float lc_cast_triangle(LcVec start, LcVec v, float radius, LcVec a, LcVec b, LcVec c) {
    LcVec normal = lc_vunit(lc_vcross(lc_vsub(b, a), lc_vsub(c, a)));
    float gap = lc_vdot(normal, lc_vsub(start, a)), speed = lc_vdot(normal, v);
    if (fabsf(gap) > radius + fabsf(speed)) {
        return 2;
    }
    float t = fabsf(gap) <= radius ? 0 : fabsf(speed) > 1e-8f ? (copysignf(radius, gap) - gap) / speed : 2;
    LcVec point = lc_vadd(start, lc_vmul(v, t)), corners[] = {a, b, c, a};
    bool inside = t >= 0 && t <= 1 && lc_vdot(normal, normal) > .5f;
    float best = 2;
    for (int i = 0; i < 3; i++) {
        LcVec e = lc_vsub(corners[i + 1], corners[i]), p = lc_vsub(start, corners[i]);
        inside = inside && lc_vdot(lc_vcross(e, lc_vsub(point, corners[i])), normal) >= -1e-6f;
        if (radius <= 0) {
            continue;
        }
        best = fminf(best, lc_cast_sphere(p, v, radius));
        float length = lc_vdot(e, e);
        if (length < 1e-10f) {
            continue;
        }
        float u = lc_vdot(p, e) / length, d = lc_vdot(v, e) / length;
        float f = lc_cast_sphere(lc_vsub(p, lc_vmul(e, u)), lc_vsub(v, lc_vmul(e, d)), radius);
        if (u + f * d >= 0 && u + f * d <= 1) {
            best = fminf(best, f);
        }
    }
    return inside ? fminf(t, best) : best;
}
