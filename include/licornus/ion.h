#pragma once
// Ion equipment shared by arena and vehicle games. Keep charge at release until the hand opens.
static inline float lc_ion_charge(float charge, float dt) { return lc_clamp(charge + dt / 5, 0, 1); }
static inline float lc_ion_launch(float charge) { return 18 + 45 * lc_clamp(charge, 0, 1); }
static inline float lc_ion_battery(float battery, bool guarding, float dt) {
    return lc_clamp(battery + (guarding ? -1.f / 6 : .1f) * dt, 0, 1);
}
static inline void lc_ion_disc(LcScene *s, LcVec at, float angle, float scale, uint32_t color) {
    lc_prop(s, "disc0", at.x, at.y, at.z, angle, scale, 0xeeefff);
    lc_prop(s, "disc1", at.x, at.y, at.z, angle, scale, color);
}
