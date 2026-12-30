#include "secondary_cage.h"
#include "secondary_shape.h"
#include <string.h>
#include <stdlib.h>

static bool surface_guard(SecondaryCage *);

static float length3(fw_vec3_t p) { return sqrtf(fw_dot(p, p)); }
static fw_vec3_t axis(unsigned i) {
    return i == 0 ? fw_vec3(1, 0, 0) : i == 1 ? fw_vec3(0, 1, 0) : fw_vec3(0, 0, 1);
}
static fw_vec3_t unit(fw_vec3_t p) {
    float n = length3(p);
    return n > 1e-10f ? fw_scale(p, 1 / n) : fw_vec3(0, 0, 0);
}
static float tetra(fw_vec3_t a, fw_vec3_t b, fw_vec3_t c, fw_vec3_t d) {
    return fw_dot(fw_sub(b, a), fw_cross(fw_sub(c, a), fw_sub(d, a))) / 6;
}
static void connect(SecondaryCage *c, unsigned a, unsigned b) {
    for (unsigned i = 0; i < c->rig.distance_count; ++i) {
        if ((c->link[i].a == a && c->link[i].b == b) || (c->link[i].a == b && c->link[i].b == a)) {
            return;
        }
    }
    bool layer = a / 4 == b / 4;
    c->link[c->rig.distance_count++] =
        (fw_secondary_distance_t){a, b, length3(fw_sub(c->rest[a], c->rest[b])), layer ? .0006f : .02f};
}
static fw_vec3_t neutral_point(const SecondaryCage *c, const fw_deform_vertex_t *v, float size,
                               float *scale) {
    if (c->female) {
        *scale = 1;
        return v->position;
    }
    float influence = 0;
    fw_vec3_t anchor = {0};
    for (unsigned k = 0; k < 4; ++k) {
        unsigned j = v->joints[k];
        if (c->helper_cluster[j] >= 0) {
            influence += v->weights[k];
            anchor = fw_add(anchor, fw_scale(c->helper_anchor[j], v->weights[k]));
        }
    }
    *scale = 1 + (size - 1) * influence;
    return fw_sub(fw_scale(v->position, *scale), fw_scale(anchor, size - 1));
}
static float ramp(float lo, float hi, float value, float *derivative) {
    float t = (value - lo) / (hi - lo);
    if (t <= 0 || t >= 1) {
        *derivative = 0;
        return t <= 0 ? 0 : 1;
    }
    *derivative = 6 * t * (1 - t) / (hi - lo);
    return t * t * (3 - 2 * t);
}
// Skin helper weights were authored before the size sculpt. Their steep
// transitions can pinch a rounded cup, so bind a smooth support envelope in
// the actual neutral surface and include its derivative in the normal/strain map.
static void surface_influence(const SecondaryCage *c, fw_vec3_t p, SecondaryCageBinding *b) {
    if (c->female) {
        float profile[6];
        secondary_shape_chest_profile(c->size, profile);
        float h = p.y >= profile[1] ? profile[3] : profile[4];
        float dz, front = ramp(.08f, .14f, p.z, &dz);
        for (unsigned cluster = 0; cluster < 2; ++cluster) {
            float center = cluster ? profile[0] : -profile[0];
            float u = (p.x - center) / profile[2], v = (p.y - profile[1]) / h;
            float r2 = u * u + v * v;
            if (r2 >= 1) {
                b->influence[cluster] = 0;
                b->influence_gradient[cluster] = fw_vec3(0, 0, 0);
                continue;
            }
            float t = 1 - r2;
            b->influence[cluster] = front * t * t;
            b->influence_gradient[cluster] =
                fw_vec3(-4 * u * t * front / profile[2], -4 * v * t * front / h, dz * t * t);
        }
        return;
    }
    float spread = 1, dy, dz, dx, du;
    float center = c->female ? 1.105f : .745f;
    float y = center + (p.y - center) / spread, x = p.x / spread;
    float lower = ramp(c->female ? .86f : .58f, c->female ? 1.02f : .69f, y, &dy);
    float upper = 1 - ramp(c->female ? 1.19f : .79f, c->female ? 1.37f : .90f, y, &du);
    float front = ramp(.10f, c->female ? .18f : .17f, p.z, &dz);
    float side = 1 - ramp(c->female ? .17f : .065f, c->female ? .26f : .145f, fabsf(x), &dx);
    float mask = lower * upper * front * side;
    fw_vec3_t gradient = {-dx * (x < 0 ? -1 : 1) / spread * lower * upper * front,
                          (dy * upper - lower * du) / spread * front * side, dz * lower * upper * side};
    float blend_rate = 0, blend = c->female ? ramp(-.025f, .025f, p.x, &blend_rate) : 0;
    b->influence[0] = mask * (1 - blend);
    b->influence_gradient[0] = fw_sub(fw_scale(gradient, 1 - blend), fw_vec3(mask * blend_rate, 0, 0));
    b->influence[1] = mask * blend;
    b->influence_gradient[1] = fw_add(fw_scale(gradient, blend), fw_vec3(mask * blend_rate, 0, 0));
}
// Fit the female rings directly to the current morphed surface. The male
// lattice uses its 100% surface followed by the existing growth map.
static float front_surface(const SecondaryCage *c, float x, float y, float fallback) {
    float sum = 0, weight = 0, radius = .014f;
    for (unsigned i = 0; i < c->surface_count; ++i) {
        fw_vec3_t p, normal;
        const unsigned char *row = c->reference_body + 8 + 52u * i;
        if (c->female) {
            p = c->surface_rest[i];
            normal = c->surface[i].normal;
        } else {
            memcpy(&p, row, 12);
            memcpy(&normal, row + 12, 12);
        }
        if (normal.z < .2f || p.z < .04f) {
            continue;
        }
        float d = (p.x - x) * (p.x - x) + (p.y - y) * (p.y - y);
        if (d > 9 * radius * radius) {
            continue;
        }
        float w = expf(-d / (radius * radius)) * normal.z;
        sum += w * p.z;
        weight += w;
    }
    return weight > 1e-6f ? sum / weight : fallback;
}
static void geometry(SecondaryCage *c, float size) {
    c->size = size;
    for (unsigned i = 0; i < c->surface_count; ++i) {
        float scale;
        c->surface_rest[i] = neutral_point(c, &c->surface[i], size, &scale);
    }
    c->rig = (fw_secondary_rig_t){.particles = c->particle,
                                  .distances = c->link,
                                  .volumes = c->volume,
                                  .count = c->clusters * c->per_cluster,
                                  .substeps = 6,
                                  .iterations = 8};
    for (unsigned cluster = 0; cluster < c->clusters; ++cluster) {
        fw_cage_t *field = &c->field[cluster];
        *field = (fw_cage_t){.count = {2, 2, 3}};
        unsigned base = cluster * c->per_cluster;
        // Male length is the pelvis-to-tip axis, not the vertical outline of
        // the trousers. Cross-sections are perpendicular to that rest axis.
        fw_vec3_t root = {0, .775f, .075f};
        fw_vec3_t tip = {0, .735f, front_surface(c, 0, .735f, .215f) + .004f};
        fw_vec3_t length_axis = unit(fw_sub(tip, root));
        fw_vec3_t cross_up = unit(fw_cross(length_axis, fw_vec3(1, 0, 0)));
        for (unsigned ring = 0; ring < 3; ++ring) {
            for (unsigned y = 0; y < 2; ++y) {
                for (unsigned x = 0; x < 2; ++x) {
                    fw_vec3_t p;
                    if (c->female) {
                        float profile[6];
                        secondary_shape_chest_profile(size, profile);
                        const float width[] = {.85f, .60f, .25f}, height[] = {.80f, .55f, .25f};
                        float center = cluster ? profile[0] : -profile[0];
                        float radius_y = .5f * (profile[3] + profile[4]);
                        p.x = center + (x ? 1 : -1) * profile[2] * width[ring];
                        p.y = profile[1] + .012f * (2 - ring) + (y ? 1 : -1) * radius_y * height[ring];
                        float front = front_surface(c, p.x, p.y, .128f + profile[5]);
                        p.z =
                            ring == 0 ? fminf(front - .012f, .080f) : front + (ring == 2 ? .004f : -.006f);
                    } else {
                        const float width[] = {.043f, .051f, .029f}, height[] = {.074f, .070f, .039f};
                        p = fw_add(root, fw_scale(fw_sub(tip, root), ring * .5f));
                        p.x += (x ? 1 : -1) * width[ring];
                        p = fw_add(p, fw_scale(cross_up, (y ? 1 : -1) * height[ring]));
                    }
                    if (!c->female) {
                        float from[3] = {p.x, p.y, p.z}, to[3];
                        secondary_shape_resize_male_point(size, from, to);
                        p = fw_vec3(to[0], to[1], to[2]);
                    }
                    c->rest[base + x + 2 * y + 4 * ring] = p;
                }
            }
        }
        if (!c->female) {
            fw_vec3_t span = {0};
            for (unsigned i = 0; i < 4; ++i) {
                span = fw_add(span, fw_sub(c->rest[base + 8 + i], c->rest[base + i]));
            }
            c->length_axis = unit(span);
        }
        // Bounds are diagnostic only. Vertex bindings use all fitted points.
        fw_vec3_t lo = c->rest[base], hi = lo;
        for (unsigned i = 1; i < 12; ++i) {
            fw_vec3_t p = c->rest[base + i];
            lo = fw_vec3(fminf(lo.x, p.x), fminf(lo.y, p.y), fminf(lo.z, p.z));
            hi = fw_vec3(fmaxf(hi.x, p.x), fmaxf(hi.y, p.y), fmaxf(hi.z, p.z));
        }
        field->origin = lo;
        field->extent = fw_sub(hi, lo);
        static const unsigned tets[6][4] = {{0, 1, 3, 7}, {0, 3, 2, 7}, {0, 2, 6, 7},
                                            {0, 6, 4, 7}, {0, 4, 5, 7}, {0, 5, 1, 7}};
        for (unsigned ring = 0; ring < 2; ++ring) {
            for (unsigned t = 0; t < 6; ++t) {
                fw_secondary_volume_t *v = &c->volume[c->rig.volume_count++];
                for (unsigned k = 0; k < 4; ++k) {
                    v->particle[k] = base + 4 * ring + tets[t][k];
                }
                v->volume = tetra(c->rest[v->particle[0]], c->rest[v->particle[1]], c->rest[v->particle[2]],
                                  c->rest[v->particle[3]]);
                v->compliance = (c->female ? 1e-11f : 1e-10f) * size * size * size;
                for (unsigned a = 0; a < 4; ++a) {
                    for (unsigned b = a + 1; b < 4; ++b) {
                        connect(c, v->particle[a], v->particle[b]);
                    }
                }
            }
        }
    }
    secondary_cage_reset(c);
}
void secondary_cage_reset(SecondaryCage *c) {
    c->state = (fw_secondary_state_t){0};
    c->peak = 0;
    c->min_volume = 1;
    c->strain = 1;
    for (unsigned i = 0; i < c->surface_count; ++i) {
        c->surface_weight[i] = 1;
    }
    for (unsigned i = 0; i < 2; ++i) {
        memset(c->field[i].offset, 0, sizeof c->field[i].offset);
    }
}
bool secondary_cage_init(SecondaryCage *c, const fw_rig_t *rig, fw_alloc_t *scratch, bool female) {
    *c = (SecondaryCage){
        .female = female, .evaluate_surface = true, .clusters = female ? 2 : 1, .per_cluster = 12,
        .profile = getenv("LC_SECONDARY_PROFILE") != NULL};
    c->joints = fw_rig_joint_count(rig);
    int attach = fw_rig_joint(rig, female ? "Chest" : "Hips");
    if (c->joints > 64 || attach < 0) {
        return false;
    }
    c->attachment = (unsigned)attach;
    fw_pose_t *rest = fw_pose_sample(rig, (fw_model_instance_t){.scale = 1}, scratch);
    if (!rest) {
        return false;
    }
    for (unsigned i = 0; i < c->joints; ++i) {
        fw_joint_pose_t p;
        if (!fw_pose_joint_world(rest, i, &p) || fabsf(p.orientation[3]) < .99999f ||
            length3(fw_sub(p.scale, fw_vec3(1, 1, 1))) > .0001f) {
            return false; // These authored garments use a translation-only bind rig.
        }
        c->joint_rest[i] = p.position;
        c->helper_cluster[i] = -1;
        const char *name = fw_rig_joint_name(rig, i);
        const char *prefix = female ? "Secondary.Chest." : "Secondary.Pelvis.";
        if (name && !strncmp(name, prefix, strlen(prefix))) {
            unsigned cluster = female && strstr(name, ".R.");
            const char *anchor =
                female ? (cluster ? "Secondary.Chest.R.0" : "Secondary.Chest.L.0") : "Secondary.Pelvis.0";
            int joint = fw_rig_joint(rig, anchor);
            fw_joint_pose_t attachment;
            if (joint < 0 || !fw_pose_joint_world(rest, joint, &attachment)) {
                return false;
            }
            c->helper_cluster[i] = (int)cluster;
            c->helper_anchor[i] = attachment.position;
        }
    }
    geometry(c, 1);
    return true;
}

bool secondary_cage_step(SecondaryCage *c, const fw_pose_t *pose, const fw_secondary_capsule_t *capsules,
                         unsigned nc, float dt, float size, float gravity, float side, unsigned support) {
    if (size != c->size) {
        geometry(c, size);
    }
    c->gravity = gravity;
    c->side = side;
    c->support = support;
    fw_joint_pose_t attachment;
    if (!fw_pose_joint_world(pose, c->attachment, &attachment)) {
        return false;
    }
    c->attachment_position = attachment.position;
    memcpy(c->orientation, attachment.orientation, sizeof c->orientation);
    for (unsigned i = 0; i < 4; ++i) {
        c->inverse[i] = i < 3 ? -c->orientation[i] : c->orientation[i];
    }
    for (unsigned j = 0; j < c->joints; ++j) {
        SecondaryFrame *frame = &c->frame[j];
        fw_vec3_t local = fw_scale(c->joint_rest[j], -1);
        if (!fw_pose_point_world(pose, j, local, &frame->origin)) {
            return false;
        }
        for (unsigned a = 0; a < 3; ++a) {
            fw_vec3_t p;
            if (!fw_pose_point_world(pose, j, fw_add(local, axis(a)), &p)) {
                return false;
            }
            frame->axis[a] = fw_sub(p, frame->origin);
        }
    }
    for (unsigned i = 0; i < c->rig.count; ++i) {
        unsigned local = i % c->per_cluster;
        unsigned ring = local / 4;
        bool pinned = ring == 0;
        float reference_mass = c->female ? .055f : .035f;
        // Spread breast mass over both free rings. The end remains heavier,
        // without concentrating nearly three quarters of the mass at its tip.
        float mass = reference_mass * size * size * size *
                     (c->female ? (ring == 2 ? 2.2f : 1.6f) : (ring == 2 ? 3.f : 1));
        float f = support == 0 ? (c->female ? 3.f : 2.8f) : support == 1 ? 5.2f : 18;
        // Keep the goal spring stiffness independent of particle mass. Scaling
        // compliance with mass would cancel the heavier end's extra weight.
        float stiffness = 1 / (reference_mass * powf(2 * LC_PI * f, 2) * size);
        c->particle[i] = (fw_secondary_particle_t){
            .inverse_mass = pinned ? 0 : 1 / mass,
            .compliance = {stiffness * side, stiffness, stiffness * .7f},
            .travel = {size * .14f * side, size * (ring == 2 ? .17f : .10f), size * .12f},
            .damping = support == 0 ? (ring == 2 ? 4.f : 5.5f) : 14,
            .radius = .006f * size};
        if (!fw_pose_point_world(pose, c->attachment, fw_sub(c->rest[i], c->joint_rest[c->attachment]),
                                 &c->target[i].position)) {
            return false;
        }
        memcpy(c->target[i].orientation, c->orientation, sizeof c->orientation);
    }
    for (unsigned i = 0; i < c->rig.distance_count; ++i) {
        fw_secondary_distance_t *l = &c->link[i];
        l->compliance = (l->a / 4 == l->b / 4               ? (c->female ? .00035f : .008f)
                         : (l->a % 12 < 4 || l->b % 12 < 4) ? (c->female ? .012f : .02f)
                                                            : (c->female ? .006f : .04f)) *
                        (support == 0   ? 1
                         : support == 1 ? .3f
                                        : .01f) /
                        size;
    }
    c->rig.gravity = fw_vec3(0, -4 * gravity, 0);
    fw_secondary_capsule_t collision[3];
    if (nc > ARRAY(collision)) {
        return false;
    }
    for (unsigned i = 0; i < nc; ++i) {
        collision[i] = capsules[i];
        // The male base is pinned inside the garment; both free cross-sections
        // can contact the thighs as the lengthwise cage swings.
        collision[i].particles =
            (c->female ? i == 0 : i > 0) ? (c->female ? ((1u << c->rig.count) - 1) : 0xff0u) : 0x80000000u;
    }
    if (!c->state.count && !fw_secondary_reset(&c->state, c->target, c->rig.count)) {
        return false;
    }
    uint64_t started = c->profile ? SDL_GetTicksNS() : 0;
    if (!fw_secondary_step(&c->rig, &c->state, c->target, collision, nc, dt)) {
        return false;
    }
    c->solve_ns = c->profile ? SDL_GetTicksNS() - started : 0;
    for (unsigned i = 0; i < c->rig.count; ++i) {
        fw_vec3_t delta = fw_quat_rotate(c->inverse, fw_secondary_offset(&c->state, i, 1));
        c->field[i / c->per_cluster].offset[i % c->per_cluster] = delta;
        c->peak = fmaxf(c->peak, length3(delta));
    }
    for (unsigned i = 0; i < c->rig.volume_count; ++i) {
        const fw_secondary_volume_t *v = &c->volume[i];
        float ratio = tetra(c->state.position[v->particle[0]], c->state.position[v->particle[1]],
                            c->state.position[v->particle[2]], c->state.position[v->particle[3]]) /
                      v->volume;
        if (!isfinite(ratio) || ratio <= 0) {
            return false;
        }
        c->min_volume = fminf(c->min_volume, ratio);
    }
    c->end_mass_ratio = c->particle[4].inverse_mass / c->particle[8].inverse_mass;
    c->middle_drop = c->end_drop = 0;
    c->minimum_middle_drop = INFINITY;
    c->root_drift = 0;
    c->free_points = 0;
    c->moving_mass = 0;
    for (unsigned i = 0; i < c->rig.count; ++i) {
        c->free_points += c->particle[i].inverse_mass > 0;
        if (c->particle[i].inverse_mass > 0) {
            c->moving_mass += 1 / c->particle[i].inverse_mass;
        }
    }
    for (unsigned cluster = 0; cluster < c->clusters; ++cluster) {
        for (unsigned i = 0; i < 4; ++i) {
            c->middle_drop -= c->field[cluster].offset[4 + i].y / (4 * c->clusters);
            c->end_drop -= c->field[cluster].offset[8 + i].y / (4 * c->clusters);
            c->minimum_middle_drop = fminf(c->minimum_middle_drop, -c->field[cluster].offset[4 + i].y);
            c->root_drift = fmaxf(c->root_drift, length3(c->field[cluster].offset[i]));
        }
    }
    started = c->profile ? SDL_GetTicksNS() : 0;
    bool ok = !c->evaluate_surface || surface_guard(c);
    c->surface_ns = c->profile && c->evaluate_surface ? SDL_GetTicksNS() - started : 0;
    return ok;
}

static bool vertex_sample(const SecondaryCage *c, const fw_deform_vertex_t *v, fw_cage_sample_t *sample) {
    for (unsigned k = 0; k < 4; ++k) {
        if (v->joints[k] >= c->joints || !isfinite(v->weights[k]) || v->weights[k] < 0) {
            return false;
        }
    }
    *sample = (fw_cage_sample_t){0};
    if (v->index >= c->surface_count) {
        return true;
    }
    const SecondaryCageBinding *binding = &c->surface_binding[v->index];
    for (unsigned cluster = 0; cluster < c->clusters; ++cluster) {
        if (!binding->influence[cluster]) {
            continue;
        }
        fw_cage_sample_t part;
        if (!fw_cage_sample_bound(&binding->cage[cluster], c->field[cluster].offset, &part)) {
            return false;
        }
        float weight = binding->influence[cluster] * c->strain;
        sample->offset = fw_add(sample->offset, fw_scale(part.offset, weight));
        fw_vec3_t g = binding->influence_gradient[cluster];
        float gradient[] = {g.x, g.y, g.z};
        for (unsigned a = 0; a < 3; ++a) {
            fw_vec3_t derivative =
                fw_add(fw_scale(part.gradient[a], weight), fw_scale(part.offset, gradient[a] * c->strain));
            sample->gradient[a] = fw_add(sample->gradient[a], fw_scale(derivative, binding->bind_scale));
        }
    }
    if (c->mapped && v->index < c->surface_count) {
        float weight = c->surface_weight[v->index];
        sample->offset = fw_scale(sample->offset, weight);
        for (unsigned a = 0; a < 3; ++a) {
            sample->gradient[a] = fw_scale(sample->gradient[a], weight);
        }
    }
    return true;
}
bool secondary_cage_displacement(const SecondaryCage *c, const fw_deform_vertex_t *v, fw_vec3_t *delta) {
    fw_cage_sample_t sample;
    if (!vertex_sample(c, v, &sample)) {
        return false;
    }
    *delta = fw_quat_rotate(c->orientation, sample.offset);
    return true;
}
bool secondary_cage_deform(void *context, const fw_deform_vertex_t *v, fw_vec3_t *position,
                           fw_vec3_t *normal) {
    const SecondaryCage *c = context;
    fw_cage_sample_t sample;
    if (!vertex_sample(c, v, &sample)) {
        return false;
    }
    if (fw_dot(sample.offset, sample.offset) + fw_dot(sample.gradient[0], sample.gradient[0]) +
            fw_dot(sample.gradient[1], sample.gradient[1]) +
            fw_dot(sample.gradient[2], sample.gradient[2]) <
        1e-20f) {
        return true;
    }
    fw_vec3_t a[3] = {{0}}, b[3];
    for (unsigned k = 0; k < 4; ++k) {
        if (v->joints[k] >= c->joints) {
            return false;
        }
        for (unsigned d = 0; d < 3; ++d) {
            a[d] = fw_add(a[d], fw_scale(c->frame[v->joints[k]].axis[d], v->weights[k]));
        }
    }
    float det = fw_dot(a[0], fw_cross(a[1], a[2]));
    if (!(det > 1e-8f)) {
        return false;
    }
    fw_vec3_t delta = fw_quat_rotate(c->orientation, sample.offset);
    fw_vec3_t local = fw_vec3(fw_dot(delta, fw_cross(a[1], a[2])), fw_dot(delta, fw_cross(a[2], a[0])),
                              fw_dot(delta, fw_cross(a[0], a[1])));
    *position = fw_add(v->position, fw_scale(local, 1 / det));
    for (unsigned d = 0; d < 3; ++d) {
        b[d] = fw_add(a[d], fw_quat_rotate(c->orientation, sample.gradient[d]));
    }
    float deformed = fw_dot(b[0], fw_cross(b[1], b[2]));
    if (!(deformed > det * .05f)) {
        return false;
    }
    fw_vec3_t n = fw_add(
        fw_scale(fw_cross(b[1], b[2]), v->normal.x),
        fw_add(fw_scale(fw_cross(b[2], b[0]), v->normal.y), fw_scale(fw_cross(b[0], b[1]), v->normal.z)));
    *normal = unit(fw_vec3(fw_dot(a[0], n), fw_dot(a[1], n), fw_dot(a[2], n)));
    return true;
}

typedef struct {
    int x, y, z;
    unsigned index;
} SurfaceKey;
static int surface_key_compare(const void *ap, const void *bp) {
    const SurfaceKey *a = ap, *b = bp;
    if (a->x != b->x) {
        return a->x < b->x ? -1 : 1;
    }
    if (a->y != b->y) {
        return a->y < b->y ? -1 : 1;
    }
    if (a->z != b->z) {
        return a->z < b->z ? -1 : 1;
    }
    return a->index < b->index ? -1 : a->index != b->index;
}
void secondary_cage_release(SecondaryCage *c) {
    free(c->surface);
    free(c->surface_before);
    free(c->surface_delta);
    free(c->surface_weight);
    free(c->surface_group);
    free(c->surface_rest);
    free(c->surface_binding);
    c->surface = NULL;
    c->surface_before = NULL;
    c->surface_delta = NULL;
    c->surface_weight = NULL;
    c->surface_group = NULL;
    c->surface_rest = NULL;
    c->surface_binding = NULL;
    c->surface_count = 0;
    c->mapped = false;
}
bool secondary_cage_bind_surface(SecondaryCage *c, const unsigned char *body, unsigned count,
                                 const unsigned char *indices, unsigned index_count, float size,
                                 const unsigned char *reference_body) {
    secondary_cage_release(c);
    c->reference_body = reference_body;
    c->surface = calloc(count, sizeof *c->surface);
    c->surface_before = malloc(count * sizeof *c->surface_before);
    c->surface_delta = malloc(count * sizeof *c->surface_delta);
    c->surface_weight = malloc(count * sizeof *c->surface_weight);
    c->surface_group = malloc(count * sizeof *c->surface_group);
    c->surface_rest = malloc(count * sizeof *c->surface_rest);
    c->surface_binding = calloc(count, sizeof *c->surface_binding);
    SurfaceKey *keys = malloc(count * sizeof *keys);
    if (!c->surface || !c->surface_before || !c->surface_delta || !c->surface_weight || !c->surface_group ||
        !c->surface_rest || !c->surface_binding || !keys) {
        free(keys);
        secondary_cage_release(c);
        return false;
    }
    c->surface_count = count;
    c->surface_indices = indices;
    c->surface_index_count = index_count;
    for (unsigned i = 0; i < count; ++i) {
        const unsigned char *row = body + 8 + 52u * i;
        fw_deform_vertex_t *v = &c->surface[i];
        v->index = i;
        memcpy(&v->position, row, 12);
        memcpy(&v->normal, row + 12, 12);
        for (unsigned k = 0; k < 4; ++k) {
            v->joints[k] = row[32 + k];
            memcpy(&v->weights[k], row + 36 + 4 * k, 4);
        }
        c->surface_weight[i] = 1;
        keys[i] = (SurfaceKey){lroundf(v->position.x * 1000000), lroundf(v->position.y * 1000000),
                               lroundf(v->position.z * 1000000), i};
    }
    qsort(keys, count, sizeof *keys, surface_key_compare);
    unsigned representative = 0;
    for (unsigned i = 0; i < count; ++i) {
        if (!i || keys[i].x != keys[i - 1].x || keys[i].y != keys[i - 1].y || keys[i].z != keys[i - 1].z) {
            representative = keys[i].index;
        }
        c->surface_group[keys[i].index] = representative;
    }
    free(keys);
    geometry(c, size);
    float error = 0, weight = 0;
    for (unsigned i = 0; i < count; ++i) {
        SecondaryCageBinding *binding = &c->surface_binding[i];
        const fw_deform_vertex_t *v = &c->surface[i];
        float scale;
        fw_vec3_t point = neutral_point(c, v, size, &scale);
        binding->bind_scale = scale;
        surface_influence(c, point, binding);
        for (unsigned cluster = 0; cluster < c->clusters; ++cluster) {
            float w = binding->influence[cluster];
            if (w < .002f) {
                binding->influence[cluster] = 0;
                continue;
            }
            if (!fw_cage_bind(c->rest + cluster * 12, c->field[cluster].count, point,
                              &binding->cage[cluster])) {
                fprintf(stderr, "Cage binding failed at vertex %u cluster %u\n", i, cluster);
                return false;
            }
            error += w * binding->cage[cluster].fit_error;
            weight += w;
        }
    }
    c->binding_error = weight ? error / weight : 0;
    return true;
}
static fw_vec3_t surface_world(const SecondaryCage *c, const fw_deform_vertex_t *v) {
    fw_vec3_t result = {0};
    for (unsigned k = 0; k < 4; ++k) {
        const SecondaryFrame *f = &c->frame[v->joints[k]];
        fw_vec3_t p = fw_add(f->origin, fw_add(fw_scale(f->axis[0], v->position.x),
                                               fw_add(fw_scale(f->axis[1], v->position.y),
                                                      fw_scale(f->axis[2], v->position.z))));
        result = fw_add(result, fw_scale(p, v->weights[k]));
    }
    return result;
}
static bool face_safe(const SecondaryCage *c, const uint32_t ix[3], float scale) {
    if (fw_dot(c->surface_delta[ix[0]], c->surface_delta[ix[0]]) == 0 &&
        fw_dot(c->surface_delta[ix[1]], c->surface_delta[ix[1]]) == 0 &&
        fw_dot(c->surface_delta[ix[2]], c->surface_delta[ix[2]]) == 0) {
        return true;
    }
    fw_vec3_t a = fw_sub(c->surface_before[ix[1]], c->surface_before[ix[0]]);
    fw_vec3_t b = fw_sub(c->surface_before[ix[2]], c->surface_before[ix[0]]);
    fw_vec3_t normal = fw_cross(a, b);
    float area = fw_dot(normal, normal);
    if (area < 1e-20f) {
        return true;
    }
    fw_vec3_t delta[3];
    for (unsigned k = 0; k < 3; ++k) {
        delta[k] = fw_scale(c->surface_delta[ix[k]], c->surface_weight[ix[k]] * scale);
    }
    a = fw_add(a, fw_sub(delta[1], delta[0]));
    b = fw_add(b, fw_sub(delta[2], delta[0]));
    return fw_dot(normal, fw_cross(a, b)) >= .22f * area;
}
static bool surface_guard(SecondaryCage *c) {
    c->mapped = false;
    if (!c->surface_count) {
        return true;
    }
    c->strain = 1;
    float norm = 0;
    for (unsigned i = 0; i < c->surface_count; ++i) {
        c->surface_before[i] = surface_world(c, &c->surface[i]);
        fw_cage_sample_t sample;
        if (!vertex_sample(c, &c->surface[i], &sample)) {
            return false;
        }
        c->surface_delta[i] = fw_quat_rotate(c->orientation, sample.offset);
        float n = 0;
        for (unsigned a = 0; a < 3; ++a) {
            n += fw_dot(sample.gradient[a], sample.gradient[a]);
        }
        norm = fmaxf(norm, sqrtf(n));
        // Re-solve the current smooth field. Carrying unequal old weights
        // into a reversed bounce can introduce a crease that suppresses the
        // whole cup even after the original limiting pose has passed.
        c->surface_weight[i] = 1;
    }
    c->strain = norm > .85f ? .85f / norm : 1;
    for (unsigned i = 0; i < c->surface_count; ++i) {
        c->surface_delta[i] = fw_scale(c->surface_delta[i], c->strain);
    }
    // Reduce only the vertices around a folding attachment face, then spread
    // that reduction over its neighbors. All duplicated seam vertices share a
    // weight. Stay close to the safe boundary instead of halving a triangle's
    // response and creating a new discontinuity against its neighbors.
    for (unsigned pass = 0; pass < 48; ++pass) {
        unsigned fixed = 0;
        if (pass >= 12) {
            for (unsigned i = 0; i < c->surface_count; ++i) {
                c->surface_weight[i] *= .5f;
            }
        }
        for (unsigned i = 0; i < c->surface_index_count; i += 3) {
            uint32_t ix[3];
            memcpy(ix, c->surface_indices + 4u * i, sizeof ix);
            if (!face_safe(c, ix, 1)) {
                float lo = 0, hi = 1;
                for (unsigned j = 0; j < 12; ++j) {
                    float mid = (lo + hi) * .5f;
                    if (face_safe(c, ix, mid)) {
                        lo = mid;
                    } else {
                        hi = mid;
                    }
                }
                for (unsigned j = 0; j < 3; ++j) {
                    c->surface_weight[ix[j]] *= lo * .98f;
                }
                ++fixed;
            }
        }
        for (unsigned i = 0; i < c->surface_index_count; i += 3) {
            uint32_t ix[3];
            memcpy(ix, c->surface_indices + 4u * i, sizeof ix);
            float w =
                fminf(c->surface_weight[ix[0]], fminf(c->surface_weight[ix[1]], c->surface_weight[ix[2]]));
            for (unsigned j = 0; j < 3; ++j) {
                c->surface_weight[ix[j]] = fminf(c->surface_weight[ix[j]], w + .15f);
            }
        }
        for (unsigned i = 0; i < c->surface_count; ++i) {
            c->surface_weight[c->surface_group[i]] =
                fminf(c->surface_weight[c->surface_group[i]], c->surface_weight[i]);
        }
        for (unsigned i = 0; i < c->surface_count; ++i) {
            c->surface_weight[i] = c->surface_weight[c->surface_group[i]];
        }
        if (!fixed) {
            bool safe = true;
            for (unsigned i = 0; i < c->surface_index_count; i += 3) {
                uint32_t ix[3];
                memcpy(ix, c->surface_indices + 4u * i, sizeof ix);
                if (!face_safe(c, ix, 1)) {
                    safe = false;
                    break;
                }
            }
            if (safe) {
                c->limited = 0;
                for (unsigned i = 0; i < c->surface_count; ++i) {
                    c->limited += c->surface_weight[i] < .99f &&
                                  fw_dot(c->surface_delta[i], c->surface_delta[i]) > 1e-10f;
                }
                c->mapped = true;
                return true;
            }
        }
    }
    fprintf(stderr, "Cage attachment guard did not converge\n");
    return false;
}
