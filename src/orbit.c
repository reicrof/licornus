#include "host.h"
#include "camera_placement.h"

void orbit_begin(Orbit *v, int button, float x, float y) {
    v->lastX = x;
    v->lastY = y;
    v->button = button;
}
void orbit_move(Orbit *v, float x, float y, bool verticalOnly) {
    float dx = x - v->lastX, dy = y - v->lastY;
    if (v->button == 3) {
        if (!verticalOnly) {
            v->x = lc_clamp(v->x - dx * .0044f * v->zoom, -3, 3);
        }
        v->y = lc_clamp(v->y + dy * .0044f * v->zoom, -2, 2);
    } else if (v->button == 1) {
        v->yaw += dx * .009f;
        v->pitch = lc_clamp(v->pitch - dy * .006f, -LC_PI * .5f + .001f, .55f);
    }
    v->lastX = x;
    v->lastY = y;
}
void orbit_zoom(Orbit *v, float wheel) { v->zoom = lc_clamp(v->zoom * powf(.87f, wheel), .16f, 2.5f); }
// Keep the orbit pivot in world space. Limit elevation at the current zoom
// so the near plane stays above the floor, even when tracking a fallen body.
void orbit_view(Orbit *v, LcScene *scene, fw_vec3_t target, float distance, float offset, float fov) {
    const float clearance = .12f;
    float height = place_camera(scene, (LcVec){target.x, target.y + v->y, target.z},
                                v->x + offset * v->zoom, distance * v->zoom, v->yaw,
                                fmaxf(v->pitch, -LC_PI * .5f + .001f), fov, true, clearance);
    // Consume overshoot. The first pixel of reverse drag must move the camera.
    if (v->button == 1) {
        v->pitch = scene->pitch;
    }
    if (v->button == 3) {
        v->y = height - target.y;
    }
}
