#pragma once
#include <licornus/game.h>

// Vertical origin of the shared humanoid torso, in metres above the feet.
#define STANDING_HIP_HEIGHT .98f

// Last published torso position in world space, shared by the next
// controller tick and the camera. Only the vertical camera motion is filtered.
typedef struct {
    LcVec anchor, hips;
    float lift;
    bool active;
} FallMotion;

void step_with_falls(const LcGame *, void *, LcRound *, const FallMotion *);
void draw_with_falls(const LcGame *, const void *, const LcRound *, LcScene *, const FallMotion *);
void step_practice_with_falls(const LcPractice *, void *, const LcPregameContext *, const LcInput *, float,
                              const FallMotion *);
void draw_practice_with_falls(const LcPractice *, const void *, const LcPregameContext *, LcScene *,
                              LcPresentationOverlay *, const FallMotion *);
void step_presentation_with_falls(const LcCinematic *, void *, const LcPregameContext *,
                                  const LcPresentationTime *, const FallMotion *);
void draw_presentation_with_falls(const LcCinematic *, const void *, const LcPregameContext *,
                                  const LcPresentationTime *, LcScene *, LcPresentationOverlay *,
                                  const FallMotion *);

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
