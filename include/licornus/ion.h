#pragma once
// Ion equipment shared by arena and vehicle games. Keep charge at release until the hand opens.
static inline float lc_ion_charge(float charge, float dt) { return lc_clamp(charge + dt / 5, 0, 1); }
static inline float lc_ion_launch(float charge) { return 18 + 45 * lc_clamp(charge, 0, 1); }
static inline float lc_ion_battery(float battery, bool guarding, float dt) {
    return lc_clamp(battery + (guarding ? -1.f / 6 : .1f) * dt, 0, 1);
}
// Both Ion arenas use real local lights and HDR trim in the same color space.
static inline void lc_ion_light(LcScene *s, LcVec p, uint32_t color, float intensity, float range) {
    LcVec rgb = {((color >> 16) & 255) / 255.f, ((color >> 8) & 255) / 255.f, (color & 255) / 255.f};
    lc_point_light(s, (LcPointLight){.at = p,
                                     .intensity = intensity,
                                     .radius = range,
                                     .color = {rgb.x * rgb.x, rgb.y * rgb.y, rgb.z * rgb.z}});
}
static inline void lc_ion_stage(LcScene *s, float beat) {
    s->blackStage = s->night = s->minimalHud = true;
    lc_bloom(s, .39f + .11f * beat, 1.08f);
    lc_volume(s, (LcVolume){LC_MIST, {0, 1, 0}, {86, 3, 86}, 0x442586, .013f, .001f});
    lc_halo(s, (LcVec){0, .8f, 0}, (LcVec){72, 2.2f, 72}, 0x6022ed, .012f + .004f * beat);
    lc_sunlight(s, (LcVec){-.48f, -1, .28f}, (LcVec){1.06f, 1.15f, 1.48f}, (LcVec){.41f, .44f, .63f});
}
static inline void lc_ion_trim(LcScene *s, const char *name, LcVec p, float yaw, float scale,
                               uint32_t color, float gain) {
    if (lc_prop(s, name, p.x, p.y, p.z, yaw, scale, color)) {
        lc_prop_gain(s, gain);
    }
}
static inline void lc_ion_disc(LcScene *s, LcVec at, float angle, float scale, uint32_t color) {
    lc_prop(s, "disc0", at.x, at.y, at.z, angle, scale, 0xeeefff);
    lc_ion_trim(s, "disc1", at, angle, scale, color, 7);
    lc_halo(s, at, (LcVec){scale, .38f * scale, scale}, color, .61f);
}
static inline unsigned lc_ion_glow(unsigned rgb, float level) {
    unsigned c = 0;
    for (int k = 0; k < 24; k += 8) {
        c |= (unsigned)lc_clamp(((rgb >> k) & 255) * level, 0, 255) << k;
    }
    return c;
}
static inline float lc_ion_decay(float speed, float dt) {
    float glide = powf(speed / 36, 1.65f) - dt / 3;
    return glide > 0 ? 36 * powf(glide, 1 / 1.65f) : 0;
}
static inline LcVec lc_ion_return(LcVec v, LcVec to, float dt) {
    LcVec dir = lc_vunit(to), old = lc_vunit(v);
    float speed = lc_vlength(v);
    if (speed > .00001f) {
        float c = lc_clamp(lc_vdot(dir, old), -1, 1);
        float a = fminf(16 * dt, acosf(c));
        LcVec side = lc_vsub(dir, lc_vmul(old, c));
        if (c < -.99999f) {
            side = fabsf(old.y) < .9f ? (LcVec){old.z, 0, -old.x} : (LcVec){0, -old.z, old.y};
        }
        v = lc_vmul(lc_vadd(lc_vmul(old, cosf(a)), lc_vmul(lc_vunit(side), sinf(a))), speed);
    }
    v = lc_vadd(v, lc_vmul(dir, 30 * dt));
    float len = lc_vlength(v);
    return len > 22 ? lc_vmul(v, 22 / len) : v;
}
// Update the remaining propulsive speed separately from inherited vertical motion.
// Initialize the budget to the launch speed, or -1 to infer it after recall.
static inline LcVec lc_ion_flight(LcVec v, float *budget, float dt) {
    float speed = lc_vlength(v);
    *budget = lc_ion_decay(*budget < 0 ? speed : fminf(speed, *budget), dt);
    float gravity = 1 - lc_smooth((*budget - 2) / 6);
    float old = v.y;
    v = lc_vmul(lc_vunit(v), lc_ion_decay(speed, dt));
    if (old < 0) {
        v.y += (old - v.y) * gravity;
    }
    v.y -= 8 * gravity * dt;
    return v;
}
