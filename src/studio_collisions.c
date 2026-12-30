#include "studio.h"

// Read solver shapes for live bodies. For an animation, ask the same engine
// to fit the same binding to the sampled pose without advancing simulation.
static void collect(Studio *s, fw_ragdoll_scene_t *world, fw_ragdoll_id_t id) {
    unsigned room = ARRAY(s->shapes) - s->shapeCount;
    if (!room || !id.value) {
        return;
    }
    unsigned n = fw_ragdoll_shapes(world, id, s->shapes + s->shapeCount, room);
    s->shapeCount += n < room ? n : room;
}

void studio_shapes(App *a) {
    Studio *s = a->studio;
    if (s->colliders && s->pose && !s->actor.id.value && !s->rise.active && !s->dolls.count &&
        s->shapeCount && s->time == s->shapeTime) {
        return;
    }
    s->shapeTime = s->time;
    s->shapeCount = s->attached = 0;
    if (!s->colliders || !s->pose) {
        return;
    }
    if (s->actor.id.value) {
        collect(s, s->dolls.world, s->actor.id);
    } else if (studio_bind_physics(s, a->avatar->rig)) {
        if (!s->shapePreview) {
            s->shapePreview = fw_ragdoll_create((fw_ragdoll_config_t){.capacity = 1});
        }
        fw_ragdoll_spawn_t spawn = {.rig = s->actor.form->binding, .pose = s->pose, .dt = FW_TICK_DT};
        fw_ragdoll_id_t id;
        if (s->shapePreview && fw_ragdoll_spawn(s->shapePreview, &spawn, &id) == FW_RAGDOLL_OK) {
            collect(s, s->shapePreview, id);
            fw_ragdoll_remove(s->shapePreview, id);
        }
    }
    s->attached = s->shapeCount;
    for (unsigned i = 0; i < s->dolls.count; i++) {
        collect(s, s->dolls.world, s->dolls.limb[i].id);
    }
}

typedef struct {
    App *a;
    const fw_view_t *view;
    float factor;
    unsigned color;
} Wire;

static void edge(const Wire *w, fw_vec3_t from, fw_vec3_t to) {
    App *a = w->a;
    fw_vec3_t p, q;
    if (!fw_view_project(w->view, from, &p) || !fw_view_project(w->view, to, &q)) {
        return;
    }
    float scale = a->ui.scale;
    fw_ui_line(&a->ui, (p.x / scale - a->xoff) / w->factor, (p.y / scale - a->yoff) / w->factor,
               (q.x / scale - a->xoff) / w->factor, (q.y / scale - a->yoff) / w->factor, 1.45f, w->color);
}

static void arc(const Wire *w, fw_vec3_t center, fw_vec3_t u, fw_vec3_t v, int steps) {
    fw_vec3_t prev = fw_add(center, u);
    for (int i = 1; i <= steps; ++i) {
        float angle = LC_PI * i / 8;
        fw_vec3_t next = fw_add(center, fw_add(fw_scale(u, cosf(angle)), fw_scale(v, sinf(angle))));
        edge(w, prev, next);
        prev = next;
    }
}

static void outline(const Wire *w, const fw_shape_t *s) {
    if (s->type == FW_COLLIDER_BOX) {
        fw_vec3_t corner[8];
        float extent[3] = {s->size.x, s->size.y, s->size.z};
        for (unsigned n = 0; n < 8; n++) {
            corner[n] = s->center;
            for (unsigned j = 0; j < 3; j++) {
                corner[n] =
                    fw_add(corner[n], fw_scale(s->axes[j], (n & (1u << j) ? .5f : -.5f) * extent[j]));
            }
            for (unsigned bit = 1; bit < 8; bit *= 2) {
                if (n & bit) {
                    edge(w, corner[n], corner[n ^ bit]);
                }
            }
        }
    } else if (s->type == FW_COLLIDER_CAPSULE) {
        float r = s->capsule.radius;
        fw_vec3_t half = fw_scale(s->axes[1], s->capsule.height * .5f - r);
        fw_vec3_t a = fw_add(s->center, half), b = fw_sub(s->center, half);
        fw_vec3_t x = fw_scale(s->axes[0], r), z = fw_scale(s->axes[2], r);
        arc(w, a, x, z, 16);
        arc(w, b, x, z, 16);
        for (int j = 0; j < 2; ++j) {
            fw_vec3_t u = j ? x : z;
            edge(w, fw_add(a, u), fw_add(b, u));
            edge(w, fw_sub(a, u), fw_sub(b, u));
            arc(w, a, u, fw_scale(s->axes[1], r), 8);
            arc(w, b, u, fw_scale(s->axes[1], -r), 8);
        }
    } else if (s->type == FW_COLLIDER_SPHERE) {
        float r = s->radius;
        fw_vec3_t axes[3] = {{r, 0, 0}, {0, r, 0}, {0, 0, r}};
        for (int i = 0; i < 3; i++) {
            arc(w, s->center, axes[i], axes[(i + 1) % 3], 16);
        }
    }
}

void studio_wireframe(App *a, const fw_view_t *view, float factor) {
    const Studio *s = a->studio;
    if (!s->colliders || !a->avatars) {
        return;
    }
    Wire w = {a, view, factor, 0};
    for (unsigned i = 0; i < s->shapeCount; i++) {
        w.color = i < s->attached ? 0x54ffdaef : 0xffbe58ff;
        outline(&w, &s->shapes[i].shape);
    }
}
