#pragma once
#include <licornus/game.h>

// Place the orbit around the offset target. Return the constrained pivot height
// so an editor can consume drag overshoot without affecting a gameplay profile.
static inline float place_camera(LcScene *s, LcVec pivot, float shoulder, float distance, float yaw,
                                 float pitch, float fov, bool floor, float minimum) {
    if (floor) {
        pivot.y = fmaxf(minimum, pivot.y);
        if (distance > 0) {
            pitch = fminf(pitch, asinf(lc_clamp((pivot.y - minimum) / distance, 0, 1)));
        }
    }
    pivot.x += shoulder * cosf(yaw);
    pivot.z += shoulder * sinf(yaw);
    lc_orbit(s, pivot, yaw, pitch, distance, fov);
    return pivot.y;
}
