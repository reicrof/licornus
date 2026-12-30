#pragma once
// Submit in order of importance. Keep volume animation on the recorded scene clock.
static inline bool lc_volume(LcScene *s, LcVolume v) {
    LcVec p = v.at, d = v.size;
    if (!s || s->volumes >= sizeof s->volume / sizeof *s->volume || (unsigned)v.kind > LC_SHAFT ||
        !(d.x > 0 && d.y > 0 && (d.z > 0 || (v.kind == LC_SHAFT && d.z == 0))) ||
        !(v.density >= 0 && v.scatter >= 0 && v.density + v.scatter > 0) ||
        !isfinite(p.x + p.y + p.z + d.x + d.y + d.z + v.density + v.scatter)) {
        return false;
    }
    s->volume[s->volumes++] = v;
    return true;
}
static inline void lc_halo(LcScene *s, LcVec at, LcVec radii, unsigned color, float energy) {
    lc_volume(s, (LcVolume){LC_GLOW, at, radii, color, energy, 0});
}
static inline void lc_sunbeam(LcScene *s, LcVec opening, float height, float width, float strength) {
    lc_volume(s, (LcVolume){LC_SHAFT, opening, {width, height, 0}, 0, 0, strength});
}
// Suspended dust and embers. Sample from a local seed without advancing game RNG.
static inline void lc_motes(LcScene *s, LcVec center, LcVec extent, unsigned tick, unsigned color,
                            float radius, float rise) {
    unsigned seed = 84619u * tick + color;
    LcVec p = center;
    p.x += extent.x * (lc_draw(&seed, 2001) * .001f - 1);
    p.y += extent.y * (lc_draw(&seed, 2001) * .001f - 1);
    p.z += extent.z * (lc_draw(&seed, 2001) * .001f - 1);
    lc_emit(s, p, color, seed,
            (LcParticles){.count = 1,
                          .life = 1.65f,
                          .radius = radius,
                          .endRadius = radius * .16f,
                          .velocity = {.09f, rise, .04f},
                          .spread = .14f,
                          .opacity = .75f});
}
// A light pool and a soft source for collectibles, weapon beacons and lit controls.
static inline void lc_beacon(LcScene *s, LcVec at, unsigned rgb, float radius, float power) {
    if (!(radius > 0 && power > 0)) {
        return;
    }
    LcVec tint = {(rgb >> 16 & 255) / 255.f, (rgb >> 8 & 255) / 255.f, (rgb & 255) / 255.f};
    lc_point_light(
        s, (LcPointLight){
               .at = at, .color = tint, .intensity = power * radius * radius, .radius = radius * 3});
    lc_halo(s, at, (LcVec){radius, radius, radius}, rgb, power * .22f / radius);
}

// A warm overhead key, cool rim and a pool of reflected color below a floating stage.
static inline void lc_stage_lighting(LcScene *s, float radius, unsigned tick, unsigned accent) {
    lc_sunlight(s, (LcVec){-.3f, -1, .23f}, (LcVec){1.12f, .94f, .79f}, (LcVec){.42f, .43f, .53f});
    lc_bloom(s, .22f, 1.14f);
    lc_point_light(s, (LcPointLight){.at = {-radius, 2.6f, -radius},
                                     .color = {.26f, .59f, 1},
                                     .intensity = radius * radius * 1.65f,
                                     .radius = radius * 3});
    lc_halo(s, (LcVec){0, -2, 0}, (LcVec){radius * 3.3f, 2.6f, radius * 3.3f}, accent, .062f);
    lc_sunbeam(s, (LcVec){1.8f, 7, -1.38f}, 8, radius * 1.18f, .021f);
    lc_motes(s, (LcVec){0, 1, 0}, (LcVec){radius * 1.5f, 2, radius * 1.5f}, tick, 0xffdbab, .014f, .12f);
}
