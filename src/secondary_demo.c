#include "secondary_demo.h"
#include "face.h"
#include "secondary_shape.h"
#include "secondary_cage.h"
#include "wardrobe_mesh.h"
#include <fieldwork/secondary.h>

typedef struct {
    fw_secondary_particle_t particles[FW_SECONDARY_PARTICLES];
    fw_secondary_distance_t links[FW_SECONDARY_DISTANCES];
    fw_secondary_volume_t volumes[2];
    fw_secondary_rig_t rig;
    fw_secondary_state_t state;
    unsigned joints[FW_SECONDARY_PARTICLES];
    unsigned parents[FW_SECONDARY_PARTICLES];
    unsigned anchors[FW_SECONDARY_PARTICLES];
    float rest_length[FW_SECONDARY_DISTANCES], rest_compliance[FW_SECONDARY_DISTANCES], rest_volume[2],
        size;
    float gravity_scale, side_scale;
    fw_model_instance_t instance;
    const fw_skin_pose_t *skin;
    fw_secondary_target_t target[FW_SECONDARY_PARTICLES];
    float peak, peak_side;
    float landing_peak, landing_cage;
    unsigned char probe_joint[2][4];
    float probe_weight[2][4], surface_peak;
    fw_vec3_t probe_local[2][4], surface_shift;
    fw_deform_vertex_t probe_vertex[2];
    SecondaryCage cage;
} SoftActor;

typedef struct {
    double ms[512];
    unsigned count;
} SecondaryTiming;

struct SecondaryDemo {
    SoftActor actor[4];
    fw_alloc_t *scratch;
    Orbit view;
    fw_ui_widgets_t controls;
    fw_ui_rect_t track[3], reset_button[3], tuning_panel, method_button;
    float size[2], gravity[2], side[2], header_height, canvas_height;
    unsigned active_control;
    bool sidebar;
    SecondaryShape shape[2];
    unsigned char *mesh_body[2];
    Appearance look[2];
    float mesh_size[2];
    float time, jump, speed;
    unsigned ticks, mode, fit, support, limit;
    bool paused, nodes, enabled, close, cage_mode, female_dirty;
    bool profile;
    SecondaryTiming timing[2][4];
};

static void profile_sample(struct SecondaryDemo *d, unsigned fit, unsigned stage, uint64_t ns) {
    if (d->profile && d->ticks >= 30) {
        SecondaryTiming *t = &d->timing[fit][stage];
        t->ms[t->count++ % ARRAY(t->ms)] = ns / 1e6;
    }
}
static int profile_compare(const void *a, const void *b) {
    double x = *(const double *)a, y = *(const double *)b;
    return (x > y) - (x < y);
}
static void profile_report(struct SecondaryDemo *d) {
    const char *labels[] = {"solver", "surface guard", "deform/upload submission", "size rebind"};
    for (unsigned fit = 0; fit < 2; ++fit) {
        for (unsigned stage = 0; stage < ARRAY(labels); ++stage) {
            SecondaryTiming *t = &d->timing[fit][stage];
            unsigned n = t->count < ARRAY(t->ms) ? t->count : ARRAY(t->ms);
            if (n) {
                qsort(t->ms, n, sizeof *t->ms, profile_compare);
                printf("Secondary CPU profile: %s %s %.4f ms median / %.4f ms p95 (%u samples)\n",
                       fit ? "male" : "female", labels[stage], t->ms[n / 2],
                       t->ms[(n - 1) * 95 / 100], n);
            }
        }
    }
}

enum { SIZE, GRAVITY, SIDE, CONTROL_COUNT };
enum {
    SIZE_CONTROL = 1001,
    SIZE_RESET,
    GRAVITY_CONTROL,
    GRAVITY_RESET,
    SIDE_CONTROL,
    SIDE_RESET,
    METHOD_TOGGLE
};
#define SECONDARY_SIZE_MIN .60f
#define SECONDARY_SIZE_MAX 1.50f
#define SECONDARY_GRAVITY_MAX 10.f
static bool test_controls(fw_game_t *g);
static float size_min(unsigned fit) { return fit ? .6f : .3f; }
static float size_max(unsigned fit) { return fit ? 1.5f : 1.f; }
static float bounded_size(unsigned fit, float value) {
    return isfinite(value) ? fmaxf(size_min(fit), fminf(size_max(fit), value)) : 1;
}
static float bounded_tuning(float value, unsigned control) {
    float maximum = control == GRAVITY ? SECONDARY_GRAVITY_MAX : 2;
    return isfinite(value) ? fmaxf(0, fminf(maximum, value)) : 1;
}
static float *control_value(struct SecondaryDemo *d, unsigned control) {
    return control == SIZE ? &d->size[d->fit] : control == GRAVITY ? &d->gravity[d->fit] : &d->side[d->fit];
}
static float control_min(const struct SecondaryDemo *d, unsigned control) {
    return control == SIZE ? size_min(d->fit) : 0;
}
static float control_max(const struct SecondaryDemo *d, unsigned control) {
    return control == SIZE ? size_max(d->fit) : control == GRAVITY ? SECONDARY_GRAVITY_MAX : 2;
}
static void control_set(struct SecondaryDemo *d, unsigned control, float value) {
    *control_value(d, control) =
        control == SIZE ? bounded_size(d->fit, value) : bounded_tuning(value, control);
    d->active_control = control;
}
static bool inside(fw_ui_rect_t r, float x, float y) {
    return x >= r.x && y >= r.y && x < r.x + r.w && y < r.y + r.h;
}

static void layout_controls(struct SecondaryDemo *d, fw_ui_canvas_t *u) {
    d->sidebar = u->width >= 1100;
    d->canvas_height = u->height;
    d->header_height = d->sidebar ? 112 : 224;
    d->tuning_panel = d->sidebar ? (fw_ui_rect_t){u->width - 294, 124, 270, 330}
                                 : (fw_ui_rect_t){16, 116, u->width - 32, 100};
    d->method_button = (fw_ui_rect_t){u->width - 264, 18, 236, 32};
    fw_ui_widgets_begin(&d->controls, u);
    fw_ui_region(&d->controls, METHOD_TOGGLE, d->method_button, 0);
    for (unsigned k = 0; k < CONTROL_COUNT; ++k) {
        float column = d->sidebar ? d->tuning_panel.w : d->tuning_panel.w / CONTROL_COUNT;
        d->track[k] = (fw_ui_rect_t){d->tuning_panel.x + 16 + (d->sidebar ? 0 : k * column),
                                     d->tuning_panel.y + 48 + (d->sidebar ? k * 100 : 0), column - 32, 22};
        fw_ui_rect_t track = d->track[k];
        d->reset_button[k] = (fw_ui_rect_t){track.x + track.w - 58, track.y - 35, 58, 26};
        fw_ui_region(&d->controls, SIZE_CONTROL + 2 * k, (fw_ui_rect_t){track.x, track.y - 7, track.w, 36},
                     0);
    }
}

static float magnitude(fw_vec3_t p) { return sqrtf(fw_dot(p, p)); }
static float spring(float mass, float frequency) { return 1 / (mass * powf(2 * LC_PI * frequency, 2)); }
static void settings(SoftActor *s, bool female, unsigned support) {
    // Preserve the accepted 100% response. Size changes volume/mass, while
    // gravity stays constant and elastic stiffness scales with linear size.
    s->rig.gravity = fw_vec3(0, -4 * s->gravity_scale, 0);
    for (unsigned i = 0; i < s->rig.count; ++i) {
        bool pinned = female ? i % 4 == 0 : i == 0;
        float f = support == 0 ? 2.3f : support == 1 ? 4.3f : 18;
        float reference_mass = female ? .18f : .10f;
        float mass = reference_mass * s->size * s->size * s->size;
        float lateral = !female && support == 0 ? .80f : 1.3f;
        fw_vec3_t travel = support == 0 ? (female ? fw_vec3(.09f, .11f, .10f) : fw_vec3(.13f, .11f, .08f))
                                        : fw_vec3(.025f, .032f, .025f);
        travel.x *= s->side_scale;
        s->particles[i] = (fw_secondary_particle_t){
            .inverse_mass = pinned ? 0 : 1 / mass,
            .compliance = {spring(reference_mass, f * lateral) * s->side_scale / s->size,
                           spring(reference_mass, f) / s->size,
                           spring(reference_mass, f * 1.15f) / s->size},
            .travel = fw_scale(travel, s->size),
            .damping = support == 0   ? (female ? 4.5f : 3.5f)
                       : support == 1 ? 14
                                      : 35,
            .radius = .008f * s->size};
    }
}

static void link_nodes(SoftActor *s, unsigned a, unsigned b, float compliance) {
    s->links[s->rig.distance_count++] = (fw_secondary_distance_t){
        a, b, magnitude(fw_sub(s->target[a].position, s->target[b].position)), compliance};
}

static bool bind_soft(SoftActor *s, const Avatar *v, fw_alloc_t *scratch, char names[13][80], bool female) {
    s->rig = (fw_secondary_rig_t){.particles = s->particles,
                                  .distances = s->links,
                                  .volumes = s->volumes,
                                  .count = female ? 8 : 5,
                                  .substeps = 4,
                                  .iterations = 3};
    for (unsigned i = 0; i < s->rig.count; ++i) {
        int joint = fw_rig_joint(v->rig, names[(female ? 0 : 8) + i]);
        if (joint < 0) {
            return false;
        }
        s->joints[i] = (unsigned)joint;
        s->parents[i] = female ? i / 4 * 4 : (i == 2 ? 1 : 0);
        s->anchors[i] = female ? i / 4 * 4 : 0;
    }
    fw_pose_t *pose = fw_pose_sample(v->rig, (fw_model_instance_t){.scale = 1}, scratch);
    if (!pose || !fw_secondary_targets(pose, s->joints, s->rig.count, s->target)) {
        return false;
    }
    if (female) {
        for (unsigned base = 0; base < 8; base += 4) {
            for (unsigned i = 0; i < 4; ++i) {
                for (unsigned j = i + 1; j < 4; ++j) {
                    link_nodes(s, base + i, base + j, i ? .000025f : .00012f);
                }
            }
            fw_vec3_t a = s->target[base].position;
            float volume = fw_dot(fw_sub(s->target[base + 1].position, a),
                                  fw_cross(fw_sub(s->target[base + 2].position, a),
                                           fw_sub(s->target[base + 3].position, a))) /
                           6;
            s->volumes[s->rig.volume_count++] =
                (fw_secondary_volume_t){{base, base + 1, base + 2, base + 3}, volume, 1e-10f};
        }
    } else {
        link_nodes(s, 0, 1, .00001f);
        link_nodes(s, 1, 2, .00001f);
        link_nodes(s, 0, 3, .0006f);
        link_nodes(s, 0, 4, .0006f);
        link_nodes(s, 3, 4, .0001f);
        link_nodes(s, 1, 3, .0002f);
        link_nodes(s, 1, 4, .0002f);
    }
    for (unsigned i = 0; i < s->rig.distance_count; ++i) {
        s->rest_length[i] = s->links[i].length;
        s->rest_compliance[i] = s->links[i].compliance;
    }
    for (unsigned i = 0; i < s->rig.volume_count; ++i) {
        s->rest_volume[i] = s->volumes[i].volume;
    }
    s->size = 1;
    s->gravity_scale = s->side_scale = 1;
    settings(s, female, 0);
    return true;
}

static void resize_actor(SoftActor *s, bool female, unsigned support, float size) {
    s->size = size;
    for (unsigned i = 0; i < s->rig.distance_count; ++i) {
        s->links[i].length = s->rest_length[i] * size;
        s->links[i].compliance = s->rest_compliance[i] / size;
    }
    for (unsigned i = 0; i < s->rig.volume_count; ++i) {
        s->volumes[i].volume = s->rest_volume[i] * size * size * size;
        s->volumes[i].compliance = 1e-10f * size * size * size;
    }
    settings(s, female, support);
    s->state = (fw_secondary_state_t){0};
    s->peak = s->peak_side = s->surface_peak = 0;
    s->landing_peak = s->landing_cage = 0;
    s->surface_shift = fw_vec3(0, 0, 0);
}

// Track actual cloth points, not just the most mobile helper. These use the
// same four skin weights and corrected bind positions as the rendered mesh.
static bool surface_probes(SoftActor *s, const Avatar *v, const SecondaryShape *shape,
                           const unsigned char *body, bool female, fw_alloc_t *scratch) {
    fw_pose_t *rest = fw_pose_sample(v->rig, (fw_model_instance_t){.scale = 1}, scratch);
    if (!rest) {
        return false;
    }
    for (unsigned p = 0; p < 2; ++p) {
        fw_vec3_t center =
            female ? fw_vec3(p ? .095f : -.095f, 1.095f, .26f) : fw_vec3(0, p ? .710f : .755f, .205f);
        unsigned closest = 0;
        float best = INFINITY;
        for (unsigned i = 0; i < shape->vertices; ++i) {
            fw_vec3_t point;
            memcpy(&point, shape->body + 8 + 52u * i, sizeof point);
            float distance = magnitude(fw_sub(point, center));
            if (distance < best) {
                best = distance;
                closest = i;
            }
        }
        const unsigned char *row = body + 8 + 52u * closest;
        fw_vec3_t point;
        memcpy(&point, row, sizeof point);
        memcpy(s->probe_joint[p], row + 32, 4);
        memcpy(s->probe_weight[p], row + 36, 16);
        fw_deform_vertex_t *vertex = &s->probe_vertex[p];
        vertex->index = closest;
        memcpy(&vertex->position, row, 12);
        memcpy(&vertex->normal, row + 12, 12);
        for (unsigned k = 0; k < 4; ++k) {
            vertex->joints[k] = row[32 + k];
            vertex->weights[k] = s->probe_weight[p][k];
        }
        for (unsigned k = 0; k < 4; ++k) {
            fw_joint_pose_t joint;
            if (!fw_pose_joint_world(rest, s->probe_joint[p][k], &joint)) {
                return false;
            }
            float inverse[] = {-joint.orientation[0], -joint.orientation[1], -joint.orientation[2],
                               joint.orientation[3]};
            fw_vec3_t local = fw_quat_rotate(inverse, fw_sub(point, joint.position));
            s->probe_local[p][k] =
                fw_vec3(local.x / joint.scale.x, local.y / joint.scale.y, local.z / joint.scale.z);
        }
    }
    return true;
}

static bool surface_points(const SoftActor *s, const fw_pose_t *pose, fw_vec3_t out[2]) {
    for (unsigned p = 0; p < 2; ++p) {
        out[p] = fw_vec3(0, 0, 0);
        for (unsigned k = 0; k < 4; ++k) {
            fw_vec3_t point;
            if (!fw_pose_point_world(pose, s->probe_joint[p][k], s->probe_local[p][k], &point)) {
                return false;
            }
            out[p] = fw_add(out[p], fw_scale(point, s->probe_weight[p][k]));
        }
    }
    return true;
}

typedef struct {
    const SecondaryShape *shape;
    const unsigned char *body;
    SecondaryCage *cage;
} ShapeDeformation;
static bool deform_shape(void *context, const fw_deform_vertex_t *rest, fw_vec3_t *p, fw_vec3_t *n) {
    const ShapeDeformation *d = context;
    if (rest->index >= d->shape->vertices) {
        return true; // The head, hair and accessories keep their authored shape.
    }
    fw_deform_vertex_t vertex = *rest;
    const unsigned char *row = d->body + 8 + rest->index * 52u;
    memcpy(&vertex.position, row, 12);
    memcpy(&vertex.normal, row + 12, 12);
    *p = vertex.position;
    *n = vertex.normal;
    return !d->cage || secondary_cage_deform(d->cage, &vertex, p, n);
}

static bool resize_geometry(fw_game_t *g, unsigned fit, float size) {
    App *a = g->state;
    struct SecondaryDemo *d = a->secondary;
    if (d->mesh_size[fit] == size) {
        return true;
    }
    uint64_t started = d->profile ? SDL_GetTicksNS() : 0;
    SecondaryShape *shape = &d->shape[fit];
    Part part = {.n = shape->vertices, .t = shape->indices};
    if (!secondary_shape_sample(shape, size, &part.data)) {
        return false;
    }
    Avatar candidate[2] = {0};
    bool ok = !g->renderer || (!fit && d->mesh_size[fit] != 0);
    if (g->renderer && (fit || !d->mesh_size[fit])) {
        for (unsigned j = 0; j < 2; ++j) {
            unsigned index = fit * 2 + j;
            candidate[j] = a->avatar[index];
            candidate[j].model = NULL;
            candidate[j].motion = NULL;
            candidate[j].rig = NULL;
            for (int k = 0; k < candidate[j].n; ++k) {
                candidate[j].clips[k].binding = (Binding){0};
            }
            size_t bytes = 0;
            void *doc = wardrobe_document(&candidate[j], &d->look[fit], a->colors[index], &part, &bytes);
            if (doc) {
                candidate[j].model =
                    j || !fit ? fw_renderer_decode_deformable_model(g->renderer, doc, bytes, &candidate[j].rig)
                      : fw_renderer_decode_rigged_model(g->renderer, doc, bytes, &candidate[j].rig);
            }
            free(doc);
            if (!candidate[j].model || !(candidate[j].motion = fw_model_motion(candidate[j].model))) {
                goto done;
            }
            for (int k = 0; k < candidate[j].n; ++k) {
                if (!clip_bind(&candidate[j].clips[k].binding, &a->avatar[0].clips[k].clip,
                               candidate[j].rig, candidate[j].motion)) {
                    goto done;
                }
            }
        }
        // Publish both comparisons together, retaining their time and controls.
        for (unsigned j = 0; j < 2; ++j) {
            unsigned index = fit * 2 + j;
            Avatar *v = &a->avatar[index];
            for (int k = 0; k < v->n; ++k) {
                free(v->clips[k].binding.tracks);
            }
            if (v->model && v->model != a->fits[index].model) {
                fw_renderer_release_rigged_model(g->renderer, v->model);
            }
            *v = candidate[j];
            candidate[j] = (Avatar){0};
        }
        ok = true;
    }
done:
    for (unsigned j = 0; j < 2; ++j) {
        for (int k = 0; k < candidate[j].n; ++k) {
            free(candidate[j].clips[k].binding.tracks);
        }
        fw_renderer_release_rigged_model(g->renderer, candidate[j].model);
    }
    if (ok) {
        for (unsigned j = 0; j < 2; ++j) {
            unsigned index = fit * 2 + j;
            if (!surface_probes(&d->actor[index], &a->avatar[index], shape, part.data, fit == 0,
                                d->scratch)) {
                ok = false;
            }
        }
    }
    if (ok && !secondary_cage_bind_surface(&d->actor[2 * fit + 1].cage, part.data, shape->vertices,
                                           shape->body + 8 + 52u * shape->vertices, shape->indices, size,
                                           shape->body)) {
        ok = false;
    }
    if (ok) {
        free(d->mesh_body[fit]);
        d->mesh_body[fit] = part.data;
        d->mesh_size[fit] = size;
        if (!fit) {
            d->female_dirty = true;
        }
    } else {
        free(part.data);
    }
    if (d->profile) {
        profile_sample(d, fit, 3, SDL_GetTicksNS() - started);
    }
    return ok;
}

bool secondary_demo_init(fw_game_t *g) {
    App *a = g->state;
    a->testing = true;
    a->headless = !g->renderer;
    a->current = -1;
    a->screen = LIVE;
    struct SecondaryDemo *d = a->secondary = calloc(1, sizeof *d);
    if (!d) {
        return false;
    }
    d->scratch = fw_alloc_create("secondary demo poses", 64u << 20, 0);
    d->view = (Orbit){.zoom = 1, .pitch = -.04f, .yaw = .12f};
    if (getenv("LC_SECONDARY_YAW")) {
        float yaw = strtof(getenv("LC_SECONDARY_YAW"), NULL);
        if (isfinite(yaw)) {
            d->view.yaw = lc_clamp(yaw, -LC_PI, LC_PI);
        }
    }
    d->speed = 1;
    d->enabled = true;
    d->profile = getenv("LC_SECONDARY_PROFILE") != NULL;
    d->cage_mode = !getenv("LC_SECONDARY_CAGE") || atoi(getenv("LC_SECONDARY_CAGE")) != 0;
    d->mode = 1;
    d->jump = -1;
    d->size[0] = d->size[1] = 1;
    d->gravity[0] = d->gravity[1] = d->side[0] = d->side[1] = 1;
    d->sidebar = true;
    d->canvas_height = 720;
    d->mesh_size[0] = d->mesh_size[1] = 0;
    for (unsigned fit = 0; fit < 2; ++fit) {
        char body[128], sizes[128];
        SET(body, "assets/characters/body0_%u.part", 1 - fit);
        SET(sizes, "assets/characters/body0_%u.sizes", 1 - fit);
        if (!secondary_shape_load(&d->shape[fit], body, sizes) ||
            d->shape[fit].direct_morph != (fit == 0)) {
            fprintf(stderr, "Secondary size surfaces unavailable or stale: %s\n", sizes);
            return false;
        }
    }
    d->header_height = 112;
    if (getenv("LC_SECONDARY_FEMALE_SIZE")) {
        d->size[0] = bounded_size(0, strtof(getenv("LC_SECONDARY_FEMALE_SIZE"), NULL));
    }
    if (getenv("LC_SECONDARY_MALE_SIZE")) {
        d->size[1] = bounded_size(1, strtof(getenv("LC_SECONDARY_MALE_SIZE"), NULL));
    }
    const char *gravity_env[] = {"LC_SECONDARY_FEMALE_GRAVITY", "LC_SECONDARY_MALE_GRAVITY"};
    const char *side_env[] = {"LC_SECONDARY_FEMALE_SIDE", "LC_SECONDARY_MALE_SIDE"};
    for (unsigned fit = 0; fit < 2; ++fit) {
        if (getenv(gravity_env[fit])) {
            d->gravity[fit] = bounded_tuning(strtof(getenv(gravity_env[fit]), NULL), GRAVITY);
        }
        if (getenv(side_env[fit])) {
            d->side[fit] = bounded_tuning(strtof(getenv(side_env[fit]), NULL), SIDE);
        }
    }
    if (a->headless) {
        d->limit = 600;
    }
    if (getenv("LC_SECONDARY_TICKS")) {
        d->limit = (unsigned)atoi(getenv("LC_SECONDARY_TICKS"));
    }
    if (getenv("LC_SECONDARY_BODY")) {
        d->fit = (unsigned)atoi(getenv("LC_SECONDARY_BODY")) % 2;
    }
    if (getenv("LC_SECONDARY_MODE")) {
        d->mode = (unsigned)atoi(getenv("LC_SECONDARY_MODE")) % 5;
    }
    d->nodes = getenv("LC_SECONDARY_NODES") != NULL;
    d->close = !getenv("LC_SECONDARY_CLOSE") || atoi(getenv("LC_SECONDARY_CLOSE")) != 0;
    char names[13][80];
    FILE *file = fopen("assets/characters/secondary.cfg", "r");
    if (!file) {
        return false;
    }
    unsigned count = 0;
    while (count < 13 && fscanf(file, "%79s", names[count]) == 1) {
        ++count;
    }
    fclose(file);
    if (count != 13) {
        return false;
    }
    decals_load(&a->decals);
    Appearance look = {.value = {[BODY] = 1,
                                 [OUTFIT] = 0,
                                 [HAIR] = 21,
                                 [HAT] = 4,
                                 [SKIN] = 1,
                                 [EYES] = 14,
                                 [HAIR_COLOR] = 13,
                                 [FABRIC1] = 10,
                                 [FABRIC2] = 2,
                                 [LEATHER1] = 13,
                                 [LEATHER2] = 9,
                                 [METAL1] = 11,
                                 [METAL2] = 1}};
    const char *clips[] = {"idle", "run", "walk"};
    for (unsigned i = 0; i < 4; ++i) {
        bool female = i < 2;
        look.value[BODY] = female;
        look.value[HAIR] = female ? 21 : 4;
        look.value[FABRIC1] = female ? 10 : 15;
        d->look[i / 2] = look;
        a->avatars = i + 1;
        Avatar *v = a->avatar + i;
        a->colors[i] = female ? 0x44c9c2 : 0xeab66c;
        if (!avatar_load(g, v, NULL, &look, a->colors[i])) {
            return false;
        }
        for (unsigned k = 0; k < ARRAY(clips); ++k) {
            Clip *clip = &a->avatar[0].clips[k].clip;
            if (!i) {
                char path[128];
                SET(path, "assets/animations/%s.clip", clips[k]);
                if (!clip_load(clip, "secondary", clips[k], path)) {
                    return false;
                }
            }
            ++v->n;
            if (!clip_bind(&v->clips[k].binding, clip, v->rig, v->motion)) {
                return false;
            }
        }
        if (!bind_soft(d->actor + i, v, d->scratch, names, female)) {
            return false;
        }
        if (!secondary_cage_init(&d->actor[i].cage, v->rig, d->scratch, female)) {
            return false;
        }
        if (!surface_probes(d->actor + i, v, &d->shape[i / 2], d->shape[i / 2].body, female,
                            d->scratch)) {
            return false;
        }
    }
    puts("Secondary preview: Tab body, 1 run, 2 jump, 3 turn, 4 settle, 5 side-to-side, Space jump, F "
         "support, S slow, P "
         "pause, B cage/original, C close-up, D points, G on/off, R reset, Left/Right selected slider, "
         "Home 100%.");
    unsigned limit = d->limit;
    d->limit = 0;
    if (a->headless && !test_controls(g)) {
        return false;
    }
    unsigned warmup = getenv("LC_SECONDARY_WARMUP") ? (unsigned)atoi(getenv("LC_SECONDARY_WARMUP")) : 0;
    if (warmup > 1200) {
        warmup = 1200;
    }
    for (unsigned i = 0; i <= warmup; ++i) {
        secondary_demo_tick(g, false);
    }
    d->ticks = 0;
    memset(d->timing, 0, sizeof d->timing);
    d->limit = limit;
    return true;
}

static void reset(struct SecondaryDemo *d) {
    for (unsigned i = 0; i < 4; ++i) {
        d->actor[i].state = (fw_secondary_state_t){0};
        secondary_cage_reset(&d->actor[i].cage);
        d->actor[i].peak = d->actor[i].peak_side = d->actor[i].surface_peak = 0;
        d->actor[i].landing_peak = d->actor[i].landing_cage = 0;
    }
}

static bool colliders(const fw_pose_t *pose, const Avatar *v, bool female, fw_secondary_capsule_t out[3]) {
    const char *joints[] = {"Chest", "LeftUpperLeg", "RightUpperLeg"};
    for (unsigned i = 0; i < 3; ++i) {
        int j = fw_rig_joint(v->rig, joints[i]);
        fw_vec3_t a, b;
        fw_vec3_t pa = i ? fw_vec3(0, -.025f, 0) : fw_vec3(0, .015f, -.045f);
        fw_vec3_t pb = i ? fw_vec3(0, -.21f, 0) : fw_vec3(0, .09f, -.045f);
        if (j < 0 || !fw_pose_point_world(pose, j, pa, &a) || !fw_pose_point_world(pose, j, pb, &b)) {
            return false;
        }
        out[i] = (fw_secondary_capsule_t){.a = a,
                                          .b = b,
                                          .radius = i ? .042f : .10f,
                                          .particles = female ? (i ? 0x80000000u : 0xeeu)
                                                              : (i ? 0x1eu : 0x80000000u)};
    }
    return true;
}

static fw_vec3_t cage_world_point(const SecondaryCage *c, const fw_deform_vertex_t *v, fw_vec3_t p,
                                  bool reference) {
    fw_vec3_t result = {0};
    for (unsigned k = 0; k < 4; ++k) {
        const SecondaryFrame *frame = &c->frame[v->joints[k]];
        fw_vec3_t local = p;
        if (reference && !c->female && c->helper_cluster[v->joints[k]] >= 0) {
            local = fw_scale(fw_sub(p, fw_scale(c->helper_anchor[v->joints[k]], 1 - c->size)), 1 / c->size);
        }
        fw_vec3_t point =
            fw_add(frame->origin,
                   fw_add(fw_scale(frame->axis[0], local.x),
                          fw_add(fw_scale(frame->axis[1], local.y), fw_scale(frame->axis[2], local.z))));
        result = fw_add(result, fw_scale(point, v->weights[k]));
    }
    return result;
}
static bool validate_cage_surface(struct SecondaryDemo *d, unsigned fit) {
    const SecondaryShape *shape = &d->shape[fit];
    SecondaryCage *c = &d->actor[2 * fit + 1].cage;
    fw_vec3_t *before = fw_alloc_push_struct_array(d->scratch, fw_vec3_t, shape->vertices);
    fw_vec3_t *after = fw_alloc_push_struct_array(d->scratch, fw_vec3_t, shape->vertices);
    fw_vec3_t *reference = fw_alloc_push_struct_array(d->scratch, fw_vec3_t, shape->vertices);
    for (unsigned i = 0; i < shape->vertices; ++i) {
        const unsigned char *row = d->mesh_body[fit] + 8 + 52u * i;
        fw_deform_vertex_t vertex = {.index = i};
        memcpy(&vertex.position, row, 12);
        memcpy(&vertex.normal, row + 12, 12);
        for (unsigned k = 0; k < 4; ++k) {
            vertex.joints[k] = row[32 + k];
            memcpy(&vertex.weights[k], row + 36 + 4 * k, 4);
        }
        fw_vec3_t p = vertex.position, n = vertex.normal, delta;
        if (!secondary_cage_deform(c, &vertex, &p, &n) || !isfinite(magnitude(p)) ||
            fabsf(magnitude(n) - 1) > .001f || !secondary_cage_displacement(c, &vertex, &delta)) {
            fprintf(stderr, "Cage surface invalid: fit %u vertex %u tick %u\n", fit, i, d->ticks);
            return false;
        }
        before[i] = cage_world_point(c, &vertex, vertex.position, false);
        after[i] = cage_world_point(c, &vertex, p, false);
        fw_vec3_t neutral;
        memcpy(&neutral, shape->body + 8 + 52u * i, 12);
        reference[i] = cage_world_point(c, &vertex, neutral, true);
        if (magnitude(fw_sub(fw_sub(after[i], before[i]), delta)) > 2e-5f) {
            fprintf(stderr, "Cage skin mapping mismatch: fit %u vertex %u\n", fit, i);
            return false;
        }
    }
    const unsigned char *indices = shape->body + 8 + 52u * shape->vertices;
    for (unsigned i = 0; i < shape->indices; i += 3) {
        uint32_t index[3];
        memcpy(index, indices + 4u * i, sizeof index);
        fw_vec3_t a = fw_cross(fw_sub(before[index[1]], before[index[0]]),
                               fw_sub(before[index[2]], before[index[0]]));
        fw_vec3_t b =
            fw_cross(fw_sub(after[index[1]], after[index[0]]), fw_sub(after[index[2]], after[index[0]]));
        float area = magnitude(a);
        fw_vec3_t base = fw_cross(fw_sub(reference[index[1]], reference[index[0]]),
                                  fw_sub(reference[index[2]], reference[index[0]]));
        float base_area = magnitude(base);
        bool core = true;
        for (unsigned corner = 0; corner < 3; ++corner) {
            const unsigned char *row = shape->body + 8 + 52u * index[corner];
            float influence = 0;
            for (unsigned k = 0; k < 4; ++k) {
                float weight;
                memcpy(&weight, row + 36 + 4 * k, 4);
                if (c->helper_cluster[row[32 + k]] >= 0) {
                    influence += weight;
                }
            }
            core = core && influence > .75f;
        }
        // Check the resized volume, excluding articulated garment attachments:
        // arm/leg/spine blends can legitimately compress with the base pose.
        // A resized surface can rotate its normal past 90 degrees without
        // folding. Compare area here; the neutral size sweep checks winding,
        // and the cage check below limits each local physics displacement.
        if (core && base_area > 1e-9f && area < .1f * base_area) {
            fprintf(stderr, "Animated size surface collapse: fit %u triangle %u tick %u size %.2f\n", fit,
                    i / 3, d->ticks, c->size);
            for (unsigned j = 0; j < 3; ++j) {
                fw_vec3_t p;
                memcpy(&p, shape->body + 8 + 52u * index[j], 12);
                fprintf(stderr, "reference vertex %u: %.4f %.4f %.4f\n", index[j], p.x, p.y, p.z);
            }
            return false;
        }
        if (area > 1e-9f && (magnitude(b) < area * .1f || fw_dot(a, b) < -1e-12f)) {
            fprintf(stderr, "Cage surface fold: fit %u triangle %u tick %u\n", fit, i / 3, d->ticks);
            fprintf(stderr, "area ratio %.4f, normal cosine %.4f, strain %.3f\n", magnitude(b) / area,
                    fw_dot(a, b) / (area * magnitude(b)), c->strain);
            for (unsigned j = 0; j < 3; ++j) {
                fprintf(stderr, "v%u (%g,%g,%g) -> (%g,%g,%g)\n", index[j], before[index[j]].x,
                        before[index[j]].y, before[index[j]].z, after[index[j]].x, after[index[j]].y,
                        after[index[j]].z);
            }
            return false;
        }
    }
    return true;
}

void secondary_demo_tick(fw_game_t *g, bool paused) {
    App *a = g->state;
    struct SecondaryDemo *d = a->secondary;
    if (!d) {
        return;
    }
    if (d->limit && getenv("LC_SECONDARY_TOGGLE_SWEEP") && d->ticks && d->ticks % 30 == 0) {
        secondary_demo_input(g, &(fw_game_event_t){.type = FW_GAME_KEY_DOWN, .key = FW_KEY_B});
    }
    if (d->limit && getenv("LC_SECONDARY_SIZE_SWEEP")) {
        // Bounded offscreen exercise of live edits, including GPU replacement
        // and rebinding, at intermediate values between the authored shapes.
        float phase = (float)(d->ticks % 240) / 120;
        d->size[d->fit] =
            size_min(d->fit) + (size_max(d->fit) - size_min(d->fit)) * (phase <= 1 ? phase : 2 - phase);
    }
    float dt = (paused || d->paused) ? 0 : FW_TICK_DT * d->speed;
    d->time += dt;
    if (d->jump >= 0) {
        d->jump += dt;
        if (d->jump > .72f) {
            d->jump = -1;
        }
    }
    float jump = d->jump;
    if (jump < 0 && d->mode == 1) {
        float phase = fmodf(d->time, 3.2f);
        if (phase > 1.2f && phase < 1.92f) {
            jump = phase - 1.2f;
        }
    }
    float height = jump >= 0 ? 4 * .52f * (jump / .72f) * (1 - jump / .72f) : 0;
    float yaw = d->mode == 2 ? .85f * sinf(d->time * 2.8f) : d->mode == 4 ? 0 : .35f;
    unsigned clip = d->mode == 0 ? 1 : 0;
    fw_alloc_reset(d->scratch);
    for (unsigned fit = 0; fit < 2; ++fit) {
        if (!resize_geometry(g, fit, d->size[fit])) {
            fprintf(stderr, "Secondary size surface update failed\n");
            fw_game_exit(g, 2);
            return;
        }
    }
    for (unsigned i = 0; i < 4; ++i) {
        SoftActor *s = d->actor + i;
        bool tuned = s->gravity_scale != d->gravity[i / 2] || s->side_scale != d->side[i / 2];
        s->gravity_scale = d->gravity[i / 2];
        s->side_scale = d->side[i / 2];
        if (s->size != d->size[i / 2]) {
            resize_actor(s, i < 2, d->support, d->size[i / 2]);
        } else if (tuned) {
            settings(s, i < 2, d->support);
        }
        s->instance =
            (fw_model_instance_t){.scale = 1, .position = {(i % 2 ? .58f : -.58f), height, 0}, .yaw = yaw};
        if (d->mode == 0) {
            s->instance.position.x += .055f * sinf(d->time * 3.5f);
        }
        if (d->mode == 4) {
            s->instance.position.x += .14f * sinf(d->time * 5.4f);
        }
        fw_pose_t *pose =
            getenv("LC_SECONDARY_REST")
                ? fw_pose_sample(a->avatar[i].rig, s->instance, d->scratch)
                : clip_pose(&a->avatar[i].clips[clip].binding, d->time, true, s->instance, d->scratch);
        fw_secondary_capsule_t capsules[3];
        if (!pose || !fw_secondary_resize(pose, s->joints, s->anchors, s->rig.count, s->size) ||
            !fw_secondary_targets(pose, s->joints, s->rig.count, s->target) ||
            !colliders(pose, a->avatar + i, i < 2, capsules)) {
            fw_game_exit(g, 2);
            return;
        }
        if (i < 2 && !fw_secondary_resize(pose, s->joints, s->anchors, s->rig.count, 1 / s->size)) {
            fw_game_exit(g, 2);
            return;
        }
        if (!s->state.count && !fw_secondary_reset(&s->state, s->target, s->rig.count)) {
            fw_game_exit(g, 2);
            return;
        }
        if (!fw_secondary_step(&s->rig, &s->state, s->target, capsules, 3, dt)) {
            fw_game_exit(g, 2);
            return;
        }
        s->cage.evaluate_surface = !g->renderer || i / 2 == d->fit;
        if (i % 2 && !secondary_cage_step(&s->cage, pose, capsules, 3, dt, s->size, s->gravity_scale,
                                          s->side_scale, d->support)) {
            fprintf(stderr, "Secondary cage simulation failed: actor %u, tick %u\n", i, d->ticks);
            fw_game_exit(g, 2);
            return;
        }
        if (i % 2) {
            profile_sample(d, i / 2, 0, s->cage.solve_ns);
            if (s->cage.evaluate_surface) {
                profile_sample(d, i / 2, 1, s->cage.surface_ns);
            }
        }
        for (unsigned j = 0; j < s->rig.count; ++j) {
            fw_vec3_t offset = fw_secondary_offset(&s->state, j, 1);
            s->peak = fmaxf(s->peak, magnitude(offset));
            const float *q = s->target[j].orientation;
            float inverse[] = {-q[0], -q[1], -q[2], q[3]};
            s->peak_side = fmaxf(s->peak_side, fabsf(fw_quat_rotate(inverse, offset).x));
        }
        fw_vec3_t before[2], after[2];
        if (!surface_points(s, pose, before)) {
            fw_game_exit(g, 2);
            return;
        }
        if (i % 2 && !d->cage_mode && d->enabled && d->support != 2) {
            // Direct chest morphs can move the skin behind a helper's 100%
            // bind pivot. Swinging about that old pivot reverses gravity's
            // surface response at small sizes. The original point solver still
            // drives its weighted translations; the male rig retains swing.
            bool applied =
                i < 2 ? fw_secondary_apply(pose, s->joints, &s->state, 1, 1)
                      : fw_secondary_apply_swing(pose, s->joints, s->parents, &s->state, .75f, 1, 1);
            if (!applied) {
                fw_game_exit(g, 2);
                return;
            }
        }
        if (!surface_points(s, pose, after)) {
            fw_game_exit(g, 2);
            return;
        }
        bool cage_active = i % 2 && d->cage_mode && d->enabled && d->support != 2;
        if (cage_active) {
            for (unsigned p = 0; p < 2; ++p) {
                fw_vec3_t delta;
                if (!secondary_cage_displacement(&s->cage, &s->probe_vertex[p], &delta)) {
                    fw_game_exit(g, 2);
                    return;
                }
                after[p] = fw_add(before[p], delta);
            }
        }
        if (g->renderer && i / 2 == d->fit &&
            ((i < 2 && d->female_dirty) || (i % 2 && (cage_active || s->cage.active)))) {
            ShapeDeformation deformation = {&d->shape[0], d->mesh_body[0], cage_active ? &s->cage : NULL};
            uint64_t started = d->profile ? SDL_GetTicksNS() : 0;
            if (!fw_renderer_deform_model(g->renderer, a->avatar[i].model,
                                          i < 2 ? deform_shape : cage_active ? secondary_cage_deform : NULL,
                                          i < 2 ? (void *)&deformation : &s->cage)) {
                fprintf(stderr, "Secondary cage surface failed: actor %u, tick %u: %s\n", i, d->ticks,
                        SDL_GetError());
                fw_game_exit(g, 2);
                return;
            }
            if (d->profile && i % 2) {
                profile_sample(d, i / 2, 2, SDL_GetTicksNS() - started);
            }
        }
        s->cage.active = cage_active;
        s->surface_shift = fw_vec3(0, 0, 0);
        const float *q = s->target[0].orientation;
        float inverse[] = {-q[0], -q[1], -q[2], q[3]};
        for (unsigned p = 0; p < 2; ++p) {
            fw_vec3_t delta = fw_sub(after[p], before[p]);
            s->surface_shift = fw_add(s->surface_shift, fw_scale(delta, .5f));
            s->surface_peak = fmaxf(s->surface_peak, fabsf(fw_quat_rotate(inverse, delta).x));
        }
        float phase = fmodf(d->time, 3.2f);
        if (cage_active && d->mode == 1 && phase > 1.92f && phase < 2.6f &&
            fabsf(s->surface_shift.y) > fabsf(s->landing_peak)) {
            s->landing_peak = -s->surface_shift.y;
            s->landing_cage = s->cage.end_drop;
        }
        s->skin = fw_pose_finish(pose, d->scratch);
        if (!s->skin) {
            fw_game_exit(g, 2);
            return;
        }
    }
    if (!d->fit && g->renderer) {
        d->female_dirty = false;
    }
    if (getenv("LC_SECONDARY_VALIDATE") && d->ticks % 24 == 0) {
        for (unsigned fit = 0; fit < 2; ++fit) {
            // Hidden fits advance particles but do not evaluate a protected
            // render surface. Headless checks evaluate and validate both fits.
            if (d->actor[2 * fit + 1].cage.evaluate_surface && !validate_cage_surface(d, fit)) {
                fw_game_exit(g, 2);
                return;
            }
        }
    }
    a->scene = (LcScene){0};
    float framing = d->sidebar ? 156 / fmaxf(1, d->canvas_height) : 0;
    orbit_view(&d->view, &a->scene, fw_vec3(0, 1.02f, 0), 3.75f, framing * 3.1f, .76f);
    a->scene.orthoHeight = 3.1f * d->view.zoom;
    if (d->close) {
        orbit_view(&d->view, &a->scene, fw_vec3(0, (d->fit ? 1.02f : 1.10f) + height, 0), 3.75f,
                   framing * 2.05f, .76f);
        a->scene.orthoHeight = 2.05f * d->view.zoom;
    }
    ++d->ticks;
    if (d->limit && d->ticks >= d->limit) {
        if (d->profile) {
            profile_report(d);
        }
        printf("Secondary preview passed: %u ticks, female %.2f cm, male %.2f cm peak displacement; "
               "sideways female %.2f cm, male %.2f cm; sizes %.0f%% / %.0f%%\n",
               d->ticks, d->actor[1].peak * 100, d->actor[3].peak * 100, d->actor[1].peak_side * 100,
               d->actor[3].peak_side * 100, d->size[0] * 100, d->size[1] * 100);
        printf("Secondary cloth: sideways female %.2f cm, male %.2f cm; sag female %.2f cm, male %.2f cm; "
               "effective gravity %.2f / %.2f m/s2\n",
               d->actor[1].surface_peak * 100, d->actor[3].surface_peak * 100,
               -d->actor[1].surface_shift.y * 100, -d->actor[3].surface_shift.y * 100,
               -d->actor[1].rig.gravity.y, -d->actor[3].rig.gravity.y);
        printf("Secondary tuning: gravity %.0f%% / %.0f%%, side-to-side %.0f%% / %.0f%%\n",
               d->gravity[0] * 100, d->gravity[1] * 100, d->side[0] * 100, d->side[1] * 100);
        printf("Secondary landing response: female %.2f / %.2f cm; male %.2f / %.2f cm surface/cage\n",
               d->actor[1].landing_peak * 100, d->actor[1].landing_cage * 100,
               d->actor[3].landing_peak * 100, d->actor[3].landing_cage * 100);
        printf("Secondary cage: %s, points %u / %u; minimum signed volume %.3f / %.3f; surface strain %.3f "
               "/ %.3f\n",
               d->cage_mode ? "active" : "original", d->actor[1].cage.rig.count, d->actor[3].cage.rig.count,
               d->actor[1].cage.min_volume, d->actor[3].cage.min_volume, d->actor[1].cage.strain,
               d->actor[3].cage.strain);
        printf("Secondary cage binding: fit error %.2f / %.2f mm; end mass %.2fx / %.2fx; middle sag %.2f "
               "/ %.2f cm; end sag %.2f / %.2f cm\n",
               d->actor[1].cage.binding_error * 1000, d->actor[3].cage.binding_error * 1000,
               d->actor[1].cage.end_mass_ratio, d->actor[3].cage.end_mass_ratio,
               d->actor[1].cage.middle_drop * 100, d->actor[3].cage.middle_drop * 100,
               d->actor[1].cage.end_drop * 100, d->actor[3].cage.end_drop * 100);
        printf("Secondary cage layout: free points %u / %u; male axis %.3f %.3f %.3f; minimum middle sag "
               "%.3f / %.3f cm; root drift %.3f / %.3f mm\n",
               d->actor[1].cage.free_points, d->actor[3].cage.free_points, d->actor[3].cage.length_axis.x,
               d->actor[3].cage.length_axis.y, d->actor[3].cage.length_axis.z,
               d->actor[1].cage.minimum_middle_drop * 100, d->actor[3].cage.minimum_middle_drop * 100,
               d->actor[1].cage.root_drift * 1000, d->actor[3].cage.root_drift * 1000);
        printf("Secondary size physics: mass %.1f%% / %.1f%%; gravity %.2f / %.2f m/s2\n",
               100 * d->actor[1].cage.moving_mass / 1.672f, 100 * d->actor[3].cage.moving_mass / .56f,
               -d->actor[1].cage.rig.gravity.y, -d->actor[3].cage.rig.gravity.y);
        fw_game_exit(g, 0);
    }
}

void secondary_demo_input(fw_game_t *g, const fw_game_event_t *e) {
    struct SecondaryDemo *d = ((App *)g->state)->secondary;
    if (!d) {
        return;
    }
    uint64_t captured = d->controls.pressed;
    uint64_t click = fw_ui_widgets_event(&d->controls, e);
    if (e->type == FW_GAME_CLOSE) {
        fw_game_exit(g, 0);
        return;
    }
    if (e->type == FW_GAME_FOCUS_LOST) {
        d->view.button = 0;
        return;
    }
    if (e->type == FW_GAME_KEY_DOWN &&
        (e->key == FW_KEY_LEFT || e->key == FW_KEY_RIGHT || e->key == FW_KEY_HOME)) {
        control_set(d, d->active_control,
                    e->key == FW_KEY_HOME
                        ? 1
                        : *control_value(d, d->active_control) + (e->key == FW_KEY_RIGHT ? .05f : -.05f));
        return;
    }
    uint64_t dragging = captured ? captured : d->controls.pressed;
    if (dragging >= SIZE_CONTROL && dragging <= SIDE_CONTROL && (dragging - SIZE_CONTROL) % 2 == 0 &&
        (e->type == FW_GAME_POINTER_MOVE || e->type == FW_GAME_POINTER_DOWN ||
         e->type == FW_GAME_POINTER_UP)) {
        unsigned control = (unsigned)(dragging - SIZE_CONTROL) / 2;
        float x = e->x / fmaxf(.01f, d->controls.scale);
        control_set(d, control,
                    control_min(d, control) + (control_max(d, control) - control_min(d, control)) *
                                                  fw_ui_slider_fraction(d->track[control], x));
        d->view.button = 0;
        return;
    }
    if (click >= SIZE_RESET && click <= SIDE_RESET && (click - SIZE_RESET) % 2 == 0) {
        control_set(d, (unsigned)(click - SIZE_RESET) / 2, 1);
        return;
    }
    if (click == METHOD_TOGGLE) {
        d->cage_mode = !d->cage_mode;
        d->actor[1].surface_peak = d->actor[3].surface_peak = 0;
        return;
    }
    const fw_ui_item_t *hit = fw_ui_widgets_hit(&d->controls);
    if (e->type == FW_GAME_POINTER_WHEEL && hit && hit->id >= SIZE_CONTROL && hit->id <= SIDE_CONTROL &&
        (hit->id - SIZE_CONTROL) % 2 == 0) {
        unsigned control = (unsigned)(hit->id - SIZE_CONTROL) / 2;
        control_set(d, control, *control_value(d, control) + .05f * e->dy);
        return;
    }
    if ((captured && (e->type == FW_GAME_POINTER_MOVE || e->type == FW_GAME_POINTER_DOWN ||
                      e->type == FW_GAME_POINTER_UP || e->type == FW_GAME_POINTER_WHEEL)) ||
        (hit && e->type == FW_GAME_POINTER_DOWN)) {
        return;
    }
    if (e->type == FW_GAME_POINTER_DOWN || e->type == FW_GAME_POINTER_WHEEL) {
        float x = e->x / fmaxf(.01f, d->controls.scale);
        float y = e->y / fmaxf(.01f, d->controls.scale);
        App *a = g->state;
        if (inside(d->tuning_panel, x, y) || y < d->header_height ||
            (a->ui.height > 0 && y > a->ui.height - 104)) {
            return;
        }
    }
    if (e->type == FW_GAME_POINTER_DOWN) {
        orbit_begin(&d->view, e->button, e->x, e->y);
    }
    if (e->type == FW_GAME_POINTER_UP) {
        d->view.button = 0;
    }
    if (e->type == FW_GAME_POINTER_MOVE && d->view.button) {
        orbit_move(&d->view, e->x, e->y, false);
    }
    if (e->type == FW_GAME_POINTER_WHEEL) {
        orbit_zoom(&d->view, e->dy);
    }
    if (e->type != FW_GAME_KEY_DOWN || e->repeat) {
        return;
    }
    switch (e->key) {
    case FW_KEY_ESCAPE:
        fw_game_exit(g, 0);
        break;
    case FW_KEY_TAB:
        d->controls.pressed = 0;
        d->view.button = 0;
        d->fit ^= 1;
        break;
    case FW_KEY_1:
    case FW_KEY_2:
    case FW_KEY_3:
    case FW_KEY_4:
    case FW_KEY_5:
        d->mode = e->key - FW_KEY_1;
        d->time = 0;
        d->jump = -1;
        reset(d);
        break;
    case FW_KEY_SPACE:
        d->jump = 0;
        break;
    case FW_KEY_P:
        d->paused = !d->paused;
        break;
    case FW_KEY_S:
        d->speed = d->speed == 1 ? .35f : 1;
        break;
    case FW_KEY_B:
        d->cage_mode = !d->cage_mode;
        d->actor[1].surface_peak = d->actor[3].surface_peak = 0;
        break;
    case FW_KEY_C:
        d->close = !d->close;
        break;
    case FW_KEY_D:
        d->nodes = !d->nodes;
        break;
    case FW_KEY_G:
        d->enabled = !d->enabled;
        break;
    case FW_KEY_F:
        d->support = (d->support + 1) % 3;
        for (unsigned i = 0; i < 4; ++i) {
            settings(d->actor + i, i < 2, d->support);
        }
        break;
    case FW_KEY_R:
        d->time = 0;
        d->jump = -1;
        reset(d);
        break;
    default:
        break;
    }
}

static bool test_controls(fw_game_t *g) {
    struct SecondaryDemo *d = ((App *)g->state)->secondary;
    float saved[2] = {d->size[0], d->size[1]}, yaw = d->view.yaw;
    float saved_gravity[2] = {d->gravity[0], d->gravity[1]};
    float saved_side[2] = {d->side[0], d->side[1]};
    unsigned fit = d->fit;
    d->fit = 0;
    d->paused = true;
    fw_ui_canvas_t canvas = {.width = 1280, .height = 720, .scale = 2};
    layout_controls(d, &canvas);
    fw_ui_region(&d->controls, SIZE_RESET, d->reset_button[SIZE], 0);
#define VERIFY_SIZE(condition)                                                                             \
    do {                                                                                                   \
        if (!(condition)) {                                                                                \
            fprintf(stderr, "Secondary controls failed at line %d: %s\n", __LINE__, #condition);           \
            return false;                                                                                  \
        }                                                                                                  \
    } while (0)
    fw_game_event_t e = {.type = FW_GAME_POINTER_DOWN,
                         .button = 1,
                         .x = (d->track[SIZE].x + 10) * canvas.scale,
                         .y = (d->track[SIZE].y + 10) * canvas.scale};
    secondary_demo_input(g, &e);
    VERIFY_SIZE(d->controls.pressed == SIZE_CONTROL);
    e.type = FW_GAME_POINTER_MOVE;
    e.x = (d->track[SIZE].x + d->track[SIZE].w + 200) * canvas.scale;
    e.y = 500 * canvas.scale;
    secondary_demo_input(g, &e);
    VERIFY_SIZE(d->size[0] == 1 && d->view.yaw == yaw && !d->view.button);
    e.type = FW_GAME_POINTER_UP;
    secondary_demo_input(g, &e);
    VERIFY_SIZE(!d->controls.pressed);
    secondary_demo_tick(g, false);
    for (unsigned i = 0; i < 2; ++i) {
        SoftActor *s = &d->actor[i];
        VERIFY_SIZE(s->size == 1 && d->time == 0);
        VERIFY_SIZE(fabsf(magnitude(fw_sub(s->target[1].position, s->target[0].position)) -
                          s->rest_length[0]) < 1e-4f);
        VERIFY_SIZE(fabsf(s->volumes[0].volume - s->rest_volume[0]) < 1e-8f);
    }
    secondary_demo_input(g, &(fw_game_event_t){.type = FW_GAME_KEY_DOWN, .key = FW_KEY_TAB});
    VERIFY_SIZE(d->fit == 1 && d->size[0] == 1);
    canvas = (fw_ui_canvas_t){.width = 800, .height = 720, .scale = 1.5f};
    layout_controls(d, &canvas);
    fw_ui_region(&d->controls, SIZE_RESET, d->reset_button[SIZE], 0);
    VERIFY_SIZE(d->header_height == 224);
    e = (fw_game_event_t){.type = FW_GAME_POINTER_DOWN,
                          .button = 1,
                          .x = (d->track[SIZE].x + 7) * canvas.scale,
                          .y = (d->track[SIZE].y + 10) * canvas.scale};
    secondary_demo_input(g, &e);
    VERIFY_SIZE(fabsf(d->size[1] - SECONDARY_SIZE_MIN) < 1e-6f && d->size[0] == 1);
    secondary_demo_tick(g, false);
    for (unsigned i = 2; i < 4; ++i) {
        SoftActor *s = &d->actor[i];
        VERIFY_SIZE(s->size == SECONDARY_SIZE_MIN && d->time == 0);
        VERIFY_SIZE(fabsf(magnitude(fw_sub(s->target[1].position, s->target[0].position)) -
                          s->rest_length[0] * SECONDARY_SIZE_MIN) < 1e-4f);
    }
    secondary_demo_input(g, &(fw_game_event_t){.type = FW_GAME_FOCUS_LOST});
    e.type = FW_GAME_POINTER_MOVE;
    e.x += 1000;
    secondary_demo_input(g, &e);
    VERIFY_SIZE(fabsf(d->size[1] - SECONDARY_SIZE_MIN) < 1e-6f && !d->controls.pressed && !d->view.button);
    secondary_demo_input(g,
                         &(fw_game_event_t){.type = FW_GAME_KEY_DOWN, .key = FW_KEY_RIGHT, .repeat = true});
    VERIFY_SIZE(fabsf(d->size[1] - (SECONDARY_SIZE_MIN + .05f)) < 1e-6f);
    secondary_demo_input(g, &(fw_game_event_t){.type = FW_GAME_KEY_DOWN, .key = FW_KEY_HOME});
    VERIFY_SIZE(d->size[1] == 1 && d->size[0] == 1);
    secondary_demo_input(g, &(fw_game_event_t){.type = FW_GAME_KEY_DOWN, .key = FW_KEY_TAB});
    e = (fw_game_event_t){.type = FW_GAME_POINTER_DOWN,
                          .button = 1,
                          .x = (d->reset_button[SIZE].x + 20) * canvas.scale,
                          .y = (d->reset_button[SIZE].y + 10) * canvas.scale};
    secondary_demo_input(g, &e);
    e.type = FW_GAME_POINTER_UP;
    secondary_demo_input(g, &e);
    VERIFY_SIZE(d->size[0] == 1 && d->size[1] == 1);
    // Exercise the new lower endpoint through the actual slider hit region.
    e = (fw_game_event_t){.type = FW_GAME_POINTER_DOWN,
                          .button = 1,
                          .x = (d->track[SIZE].x + 7) * canvas.scale,
                          .y = (d->track[SIZE].y + 10) * canvas.scale};
    secondary_demo_input(g, &e);
    e.type = FW_GAME_POINTER_UP;
    secondary_demo_input(g, &e);
    VERIFY_SIZE(fabsf(d->size[0] - .3f) < 1e-6f);
    secondary_demo_tick(g, false);
    VERIFY_SIZE(fabsf(d->actor[1].size - .3f) < 1e-6f);
    // Explicit morph targets keep skinning frames at unit scale; only the
    // independent physics proxy scales with the slider.
    for (unsigned k = 0; k < d->actor[1].rig.count; ++k) {
        const SecondaryFrame *f = &d->actor[1].cage.frame[d->actor[1].joints[k]];
        VERIFY_SIZE(fabsf(magnitude(f->axis[0]) - 1) < 1e-4f);
    }
    secondary_demo_input(g, &(fw_game_event_t){.type = FW_GAME_KEY_DOWN, .key = FW_KEY_HOME});
    d->gravity[0] = d->gravity[1] = d->side[0] = d->side[1] = 1;
    for (unsigned fit = 0; fit < 2; ++fit) {
        d->fit = fit;
        canvas = (fw_ui_canvas_t){.width = fit ? 800 : 1280, .height = 720, .scale = fit ? 1.5f : 2};
        layout_controls(d, &canvas);
        for (unsigned k = 0; k < CONTROL_COUNT; ++k) {
            fw_ui_region(&d->controls, SIZE_RESET + 2 * k, d->reset_button[k], 0);
        }
        for (unsigned k = GRAVITY; k <= SIDE; ++k) {
            fw_ui_rect_t track = d->track[k];
            float other = k == GRAVITY ? d->gravity[fit ^ 1] : d->side[fit ^ 1];
            float zoom = d->view.zoom;
            e = (fw_game_event_t){.type = FW_GAME_POINTER_DOWN,
                                  .button = 1,
                                  .x = (track.x + 7) * canvas.scale,
                                  .y = (track.y + 10) * canvas.scale};
            secondary_demo_input(g, &e);
            VERIFY_SIZE(*control_value(d, k) == 0 && d->controls.pressed == SIZE_CONTROL + 2 * k);
            e.type = FW_GAME_POINTER_MOVE;
            e.x = (track.x + track.w + 100) * canvas.scale;
            e.y = 550 * canvas.scale;
            secondary_demo_input(g, &e);
            VERIFY_SIZE(*control_value(d, k) == control_max(d, k) && !d->view.button && d->view.yaw == yaw);
            e.type = FW_GAME_POINTER_UP;
            secondary_demo_input(g, &e);
            VERIFY_SIZE(!d->controls.pressed);
            e = (fw_game_event_t){.type = FW_GAME_POINTER_MOVE,
                                  .x = (track.x + 30) * canvas.scale,
                                  .y = (track.y + 10) * canvas.scale};
            secondary_demo_input(g, &e);
            e.type = FW_GAME_POINTER_WHEEL;
            e.dy = -1;
            secondary_demo_input(g, &e);
            VERIFY_SIZE(fabsf(*control_value(d, k) - (control_max(d, k) - .05f)) < 1e-6f &&
                        d->view.zoom == zoom);
            secondary_demo_input(g, &(fw_game_event_t){.type = FW_GAME_KEY_DOWN, .key = FW_KEY_HOME});
            VERIFY_SIZE(*control_value(d, k) == 1 && d->size[fit] == 1);
            secondary_demo_input(
                g, &(fw_game_event_t){.type = FW_GAME_KEY_DOWN, .key = FW_KEY_RIGHT, .repeat = true});
            VERIFY_SIZE(fabsf(*control_value(d, k) - 1.05f) < 1e-6f);
            e = (fw_game_event_t){.type = FW_GAME_POINTER_DOWN,
                                  .button = 1,
                                  .x = (d->reset_button[k].x + 20) * canvas.scale,
                                  .y = (d->reset_button[k].y + 10) * canvas.scale};
            secondary_demo_input(g, &e);
            e.type = FW_GAME_POINTER_UP;
            secondary_demo_input(g, &e);
            VERIFY_SIZE(*control_value(d, k) == 1);
            // Leave opposite endpoints on the two fits to verify independence.
            float endpoint = (k == GRAVITY) == (fit == 0) ? control_max(d, k) : 0;
            e = (fw_game_event_t){.type = FW_GAME_POINTER_DOWN,
                                  .button = 1,
                                  .x = (track.x + (endpoint ? track.w - 7 : 7)) * canvas.scale,
                                  .y = (track.y + 10) * canvas.scale};
            secondary_demo_input(g, &e);
            e.type = FW_GAME_POINTER_UP;
            secondary_demo_input(g, &e);
            VERIFY_SIZE(*control_value(d, k) == endpoint);
            VERIFY_SIZE((k == GRAVITY ? d->gravity[fit ^ 1] : d->side[fit ^ 1]) == other);
            secondary_demo_tick(g, false);
            VERIFY_SIZE(d->time == 0);
            for (unsigned j = fit * 2; j < fit * 2 + 2; ++j) {
                SoftActor *s = &d->actor[j];
                VERIFY_SIZE(s->gravity_scale == d->gravity[fit] && s->side_scale == d->side[fit]);
                if (k == GRAVITY) {
                    VERIFY_SIZE(fabsf(s->rig.gravity.y + 4 * endpoint) < 1e-6f);
                } else if (!endpoint) {
                    VERIFY_SIZE(s->particles[1].travel.x == 0 && s->particles[1].compliance.x == 0);
                }
            }
        }
    }
    secondary_demo_input(g, &(fw_game_event_t){.type = FW_GAME_KEY_DOWN, .key = FW_KEY_TAB});
    VERIFY_SIZE(d->fit == 0 && d->gravity[0] == 10 && d->side[0] == 0 && d->gravity[1] == 0 &&
                d->side[1] == 2);
    secondary_demo_input(g, &(fw_game_event_t){.type = FW_GAME_KEY_DOWN, .key = FW_KEY_F});
    VERIFY_SIZE(d->actor[0].gravity_scale == 10 && d->actor[2].side_scale == 2);
    d->support = 0;
    for (unsigned fit = 0; fit < 2; ++fit) {
        d->gravity[fit] = saved_gravity[fit];
        d->side[fit] = saved_side[fit];
    }
    d->size[0] = saved[0];
    d->size[1] = saved[1];
    d->fit = fit;
    d->paused = false;
    d->ticks = 0;
    d->controls = (fw_ui_widgets_t){0};
    d->header_height = 112;
    d->sidebar = true;
    d->canvas_height = 720;
    d->active_control = SIZE;
    for (unsigned i = 0; i < 4; ++i) {
        d->actor[i].gravity_scale = d->gravity[i / 2];
        d->actor[i].side_scale = d->side[i / 2];
        resize_actor(&d->actor[i], i < 2, d->support, d->size[i / 2]);
        secondary_cage_reset(&d->actor[i].cage);
    }
    bool method = d->cage_mode;
    float time = d->time;
    fw_secondary_state_t old = d->actor[1].state, cage = d->actor[1].cage.state;
    secondary_demo_input(g, &(fw_game_event_t){.type = FW_GAME_KEY_DOWN, .key = FW_KEY_B});
    VERIFY_SIZE(d->cage_mode != method && d->time == time);
    VERIFY_SIZE(!memcmp(&old, &d->actor[1].state, sizeof old) &&
                !memcmp(&cage, &d->actor[1].cage.state, sizeof cage));
    secondary_demo_input(g, &(fw_game_event_t){.type = FW_GAME_KEY_DOWN, .key = FW_KEY_B, .repeat = true});
    VERIFY_SIZE(d->cage_mode != method);
    layout_controls(d, &canvas);
    e = (fw_game_event_t){.type = FW_GAME_POINTER_DOWN,
                          .button = 1,
                          .x = (d->method_button.x + 20) * canvas.scale,
                          .y = (d->method_button.y + 16) * canvas.scale};
    secondary_demo_input(g, &e);
    e.type = FW_GAME_POINTER_UP;
    secondary_demo_input(g, &e);
    VERIFY_SIZE(d->cage_mode == method && d->time == time && !d->view.button);
    VERIFY_SIZE(d->size[0] == saved[0] && d->gravity[0] == saved_gravity[0] && d->side[1] == saved_side[1]);
#undef VERIFY_SIZE
    puts("Secondary cage controls passed: key/button comparison preserves time, settings and both "
         "simulations");
    puts("Secondary size controls passed: independent sizes, scaled input, bounds, paused resizing and "
         "reset");
    puts("Secondary tuning controls passed: independent gravity/side sliders, capture, wheel, keyboard, "
         "reset and presets");
    return true;
}

void secondary_demo_scene(const fw_scene_context_t *ctx, fw_scene_draw_t *out) {
    const App *a = ctx->state;
    const struct SecondaryDemo *d = a->secondary;
    if (!d) {
        return;
    }
    fw_environment_t *env = fw_alloc_push_struct(ctx->frame, fw_environment_t);
    *env = fw_scene_daylight();
    env->ambient = fw_vec3(.48f, .50f, .56f);
    env->sun.direction = fw_vec3(-.35f, -1, -.65f);
    env->sun.color = fw_vec3(.75f, .72f, .68f);
    env->sun.cast_shadows = true;
    env->fog_strength = 1;
    env->fog_start = 4;
    env->fog_end = 10;
    env->fog_color = fw_vec3(.035f, .045f, .06f);
    out->environment = env;
    fw_instance_t *floor = fw_alloc_push_struct_array(ctx->frame, fw_instance_t, 2);
    *floor = (fw_instance_t){.center = {0, -.055f, 0}, .size = {30, .1f, 30}, .tint = {.10f, .12f, .15f}};
    floor[1] = (fw_instance_t){.center = {0, 2, -3}, .size = {20, 6, .1f}, .tint = {.055f, .065f, .085f}};
    *fw_scene_rigid_batches(out, ctx->frame, 1) = fw_rigid_boxes(floor, 2);
    static const fw_light_t light[] = {{.type = FW_LIGHT_RECT,
                                        .position = {-1.6f, 2.4f, 2},
                                        .half_right = {.6f, 0, 0},
                                        .half_up = {0, .9f, 0},
                                        .color = {.85f, .92f, 1},
                                        .intensity = 4,
                                        .radius = 7},
                                       {.type = FW_LIGHT_RECT,
                                        .position = {1.6f, 1.5f, -.6f},
                                        .half_right = {.4f, 0, 0},
                                        .half_up = {0, .7f, 0},
                                        .color = {.6f, .9f, 1},
                                        .intensity = 3,
                                        .radius = 6}};
    out->lights = light;
    out->light_count = 2;
    out->models = fw_alloc_push_struct_array(ctx->frame, fw_model_batch_t, AVATAR_BATCHES);
    for (unsigned j = 0; j < 2; ++j) {
        unsigned i = 2 * d->fit + j;
        draw_avatar(a, a->avatar + i, out, ctx->frame, d->actor[i].instance, d->actor[i].skin, NULL,
                    &a->decals, 0);
    }
}

void secondary_demo_overlay(fw_game_t *g, const fw_view_t *view, const fw_scene_draw_t *scene,
                            fw_frame_overlay_t *out) {
    (void)scene;
    App *a = g->state;
    struct SecondaryDemo *d = a->secondary;
    fw_ui_canvas_t *u = &a->ui;
    if (!d) {
        return;
    }
    fw_game_ui_begin_workspace(g, u);
    layout_controls(d, u);
    float w = u->width, h = u->height;
    fw_ui_rect(u, (fw_ui_rect_t){0, 0, w, d->header_height}, 0x0b111de8);
    fw_ui_text(u, 28, 22, FW_UI_HEADING, 27, 0, 0xeaf4ffff, "SECONDARY MOTION");
    char line[180];
    const char *motions[] = {"Run", "Jump & land", "Turn", "Settle", "Side-to-side"};
    const char *support[] = {"Exaggerated", "Supported", "Rigid"};
    SET(line, "%s   /   %s   /   %s   /   %.2fx%s", d->fit ? "Male fit" : "Female fit", motions[d->mode],
        support[d->support], d->speed, d->paused ? "   PAUSED" : "");
    fw_ui_button(&d->controls, METHOD_TOGGLE, d->method_button,
                 d->cage_mode ? "B  Method: CAGE" : "B  Method: ORIGINAL", 0,
                 (fw_ui_tip_t){.title = "Switch deformation method without restarting", .shortcut = "B"});
    fw_ui_text(u, 29, 61, FW_UI_BODY, 17, 0, 0x9fb5ccff, line);
    fw_ui_text(u, 29, 87, FW_UI_BODY, 14, 0, 0x7f93aaff,
               d->nodes && d->cage_mode
                   ? "Amber: attached base    Teal: moving middle    Purple: heavier end"
                   : "Same character. Same movement. Compare the response.");
    fw_ui_rounded_rect(u, d->tuning_panel, 10, 0x0b111df2);
    const char *labels[] = {d->fit ? "Bulge size" : "Breast size", "Gravity", "Side-to-side"};
    const char *tips[] = {"Reset this size", "Reset gravity", "Reset side-to-side motion"};
    for (unsigned k = 0; k < CONTROL_COUNT; ++k) {
        fw_ui_rect_t track = d->track[k];
        float value = *control_value(d, k);
        fw_ui_text(u, track.x, track.y - 29, FW_UI_BODY, 15, 0,
                   k == d->active_control ? 0x6eeee0ff : 0xd3e3f3ff, labels[k]);
        fw_ui_slider(u, track, (value - control_min(d, k)) / (control_max(d, k) - control_min(d, k)));
        fw_ui_text(u, track.x, track.y + 29, FW_UI_BODY, 12, 0, 0x8195adff,
                   k == SIZE ? (d->fit ? "60%" : "30%") : "Off");
        SET(line, "%.0f%%", value * 100);
        float tw = fw_ui_text_width(FW_UI_BODY, 14, 0, line);
        fw_ui_text(u, track.x + (track.w - tw) / 2, track.y + 27, FW_UI_BODY, 14, 0, 0x6eeee0ff, line);
        SET(line, "%.0f%%", control_max(d, k) * 100);
        tw = fw_ui_text_width(FW_UI_BODY, 12, 0, line);
        fw_ui_text(u, track.x + track.w - tw, track.y + 29, FW_UI_BODY, 12, 0, 0x8195adff, line);
        fw_ui_button(&d->controls, SIZE_RESET + 2 * k, d->reset_button[k], "100%", 0,
                     (fw_ui_tip_t){.title = tips[k], .shortcut = "Home"});
    }
    if (d->sidebar) {
        fw_ui_text(u, d->tuning_panel.x + 16, d->tuning_panel.y + d->tuning_panel.h - 25, FW_UI_BODY, 12, 0,
                   0x8195adff, "Arrow keys tune / Home resets");
    }
    fw_ui_rect(u, (fw_ui_rect_t){0, h - 104, w, 104}, 0x0b111df2);
    fw_ui_text(
        u, 28, h - 84, FW_UI_BODY, 16, 0, 0xd3e3f3ff,
        "Tab  Body     1  Run     2  Jump     3  Turn     4  Settle     5  Side-to-side     Space  Jump");
    fw_ui_text(u, 28, h - 57, FW_UI_BODY, 16, 0, 0xa6b9ccff,
               "B  Cage / original     F  Support     S  Slow     P  Pause     G  On/off     D  Points     "
               "R  Reset");
    fw_ui_text(u, 28, h - 30, FW_UI_BODY, 14, 0, 0x8195adff,
               "C  Close-up  /  Drag to orbit  /  Right drag to pan  /  Wheel to zoom  /  Esc to close");
    for (unsigned j = 0; j < 2; ++j) {
        fw_vec3_t p;
        if (fw_view_project(view, fw_vec3(j ? .58f : -.58f, .10f, .22f), &p)) {
            float x = p.x / u->scale, y = d->close ? d->header_height + 9 : p.y / u->scale + 12;
            const char *label = j ? (d->enabled && d->support != 2
                                         ? (d->cage_mode ? "DEFORMATION CAGE" : "ORIGINAL HELPERS")
                                         : "MOTION DISABLED")
                                  : "ANIMATION ONLY";
            float tw = fw_ui_text_width(FW_UI_BODY, 15, 0, label);
            fw_ui_rounded_rect(u, (fw_ui_rect_t){x - tw / 2 - 12, y, tw + 24, 29}, 6, 0x0b111de8);
            fw_ui_text(u, x - tw / 2, y + 7, FW_UI_BODY, 15, 0, j ? 0x6eeee0ff : 0xb4c2d0ff, label);
        }
    }
    if (d->nodes) {
        const SoftActor *s = d->actor + 2 * d->fit + 1;
        const fw_secondary_state_t *state = d->cage_mode ? &s->cage.state : &s->state;
        fw_vec3_t points[FW_SECONDARY_PARTICLES];
        for (unsigned i = 0; i < state->count; ++i) {
            points[i] = state->position[i];
            // Display the field applied to the mesh after its global shape
            // limit, so extreme gravity does not draw an unrelated raw cage.
            if (d->cage_mode) {
                points[i] = fw_add(state->target[i].position,
                                   fw_scale(fw_sub(points[i], state->target[i].position), s->cage.strain));
            }
        }
        if (d->cage_mode) {
            for (unsigned cluster = 0; cluster < s->cage.clusters; ++cluster) {
                fw_vec3_t center[3] = {{0}};
                for (unsigned ring = 0; ring < 3; ++ring) {
                    for (unsigned k = 0; k < 4; ++k) {
                        center[ring] =
                            fw_add(center[ring], fw_scale(points[cluster * 12 + ring * 4 + k], .25f));
                    }
                }
                for (unsigned ring = 0; ring < 2; ++ring) {
                    fw_vec3_t a, b;
                    if (fw_view_project(view, center[ring], &a) &&
                        fw_view_project(view, center[ring + 1], &b)) {
                        fw_ui_line(u, a.x / u->scale, a.y / u->scale, b.x / u->scale, b.y / u->scale, 2,
                                   0xe699ffff);
                    }
                }
            }
        }
        if (d->cage_mode) {
            for (unsigned i = 0; i < s->cage.rig.distance_count; ++i) {
                const fw_secondary_distance_t *link = &s->cage.link[i];
                unsigned a_ring = link->a / 4, b_ring = link->b / 4;
                unsigned a_corner = link->a % 4, b_corner = link->b % 4;
                // Show the two cells clearly; internal tetrahedral braces are
                // solver constraints rather than visible cage edges.
                unsigned edge = a_corner ^ b_corner;
                if (a_ring == b_ring ? edge != 1 && edge != 2 : a_corner != b_corner) {
                    continue;
                }
                fw_vec3_t a, b;
                if (fw_view_project(view, points[link->a], &a) &&
                    fw_view_project(view, points[link->b], &b)) {
                    fw_ui_line(u, a.x / u->scale, a.y / u->scale, b.x / u->scale, b.y / u->scale, 1,
                               0x65f4df88);
                }
            }
        }
        for (unsigned i = 0; i < state->count; ++i) {
            fw_vec3_t a, b;
            if (fw_view_project(view, state->target[i].position, &a) &&
                fw_view_project(view, points[i], &b)) {
                fw_ui_line(u, a.x / u->scale, a.y / u->scale, b.x / u->scale, b.y / u->scale, 2,
                           0xffb966ff);
                fw_ui_rounded_rect(u, (fw_ui_rect_t){b.x / u->scale - 3, b.y / u->scale - 3, 6, 6}, 3,
                                   d->cage_mode && !s->cage.particle[i].inverse_mass ? 0xffb966ff
                                   : d->cage_mode && i % 12 >= 8                     ? 0xe699ffff
                                                                                     : 0x65f4dfff);
            }
        }
    }
    fw_ui_widgets_end(&d->controls);
    out->ui = u;
    if (getenv("LC_SECONDARY_CAPTURE") && d->ticks % 2 == 0) {
        fw_renderer_capture_next(g->renderer, true);
    }
}

void secondary_demo_presented(fw_game_t *g, fw_frame_info_t info) {
    App *a = g->state;
    struct SecondaryDemo *d = a->secondary;
    const char *folder = getenv("LC_SECONDARY_CAPTURE");
    if (!folder || !d || d->ticks % 2 || !info.width || !info.height) {
        return;
    }
    size_t bytes = 4 * (size_t)info.width * info.height;
    unsigned char *pixels = malloc(bytes);
    if (pixels && fw_renderer_read_capture(g->renderer, info.width, info.height, pixels, bytes)) {
        char path[1024];
        SET(path, "%s/%05u-%u-%u.rgba", folder, d->ticks, info.width, info.height);
        FILE *f = fopen(path, "wb");
        if (f) {
            fwrite(pixels, 1, bytes, f);
            fclose(f);
        }
    }
    free(pixels);
}

void secondary_demo_shutdown(fw_game_t *g) {
    App *a = g->state;
    release(g);
    clear_fits(g);
    face_shutdown();
    if (a->secondary) {
        for (unsigned fit = 0; fit < 2; ++fit) {
            secondary_shape_release(&a->secondary->shape[fit]);
            free(a->secondary->mesh_body[fit]);
        }
        for (unsigned i = 0; i < 4; ++i) {
            secondary_cage_release(&a->secondary->actor[i].cage);
        }
        fw_alloc_release(a->secondary->scratch);
        free(a->secondary);
        a->secondary = NULL;
    }
}
