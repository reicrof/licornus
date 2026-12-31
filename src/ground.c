#include "host.h"
#include "palette.h"
#include <fieldwork/particles.h>

// Keep the warning on the receiving surface. Fieldwork evaluates rigid
// overlays in part space, so compose each world-space projector with the pose.
fw_overlays_t ground_warning(const App *a, fw_alloc_t *f, const LcScene *s, const fw_part_pose_t *pose,
                             fw_overlays_t base) {
    float radius = s->warning.radius, remaining = s->warning.remaining;
    if (!a->warningAtlas || !(radius > 0) || !isfinite(radius + remaining) ||
        base.count >= FW_MAX_OVERLAYS) {
        return base;
    }
    fw_overlay_t *layers = fw_alloc_push_struct_array(f, fw_overlay_t, FW_MAX_OVERLAYS);
    if (base.count) {
        memcpy(layers, base.layers, base.count * sizeof(*layers));
    }
    unsigned n = base.count;
    for (int j = 0; j < 2 && n < FW_MAX_OVERLAYS; j++) {
        if (j && (remaining < .035f || remaining > .985f)) {
            break;
        }
        float size = radius * (512.f / 248) * (j ? remaining : 1);
        fw_overlay_projector_t p = {.center = fw_vec3(s->warning.at.x, s->warning.at.y, s->warning.at.z),
                                    .right = {1, 0, 0},
                                    .up = {0, 0, -1},
                                    .width = size,
                                    .height = size,
                                    .depth = .24f};
        fw_overlay_t layer = {.atlas = a->warningAtlas,
                              .sprite = j + 1,
                              .opacity = j ? .94f : .90f,
                              .silhouette = true,
                              .tint = j ? fw_vec3(2.4f, 1.25f, .18f)
                                        : fw_scale(world_color(s->warning.color), 1.8f)};
        if (!fw_overlay_project(&layer.projection, p, NULL, NULL)) {
            break;
        }
        for (int k = 0; pose && k < 3; ++k) {
            float *row = layer.projection.row[k];
            fw_vec3_t axis = fw_vec3(row[0], row[1], row[2]);
            row[0] = fw_dot(axis, pose->x);
            row[1] = fw_dot(axis, pose->y);
            row[2] = fw_dot(axis, pose->z);
            row[3] += fw_dot(axis, pose->origin);
        }
        layers[n++] = layer;
    }
    return (fw_overlays_t){layers, n};
}

void sand_receiver(fw_rigid_batch_t *batch, const fw_surface_layer_t *l, fw_alloc_t *f) {
    // Static decals clip against triangles, not the GPU relief. Supply
    // a decal-only receiver just above the shallow layer's crests.
    fw_instance_t *plane = fw_alloc_push_struct(f, fw_instance_t);
    *plane = (fw_instance_t){.center = l->center, .size = {l->width, .2f, l->length}};
    plane->center.y += 1.32f * l->thickness - .1f;
    *batch = fw_rigid_boxes(plane, 1);
    batch->geometry = fw_geometry_static();
    batch->geometry.disable = FW_GEOMETRY_ALL & ~FW_GEOMETRY_DECALS;
}

static void sand_tracks(fw_surface_history_t *h, fw_surface_layer_t *layer, unsigned tick,
                        const LcSandTracks *tracks) {
    unsigned count = tracks->sequence < LC_SAND_TRACKS ? tracks->sequence : LC_SAND_TRACKS;
    for (unsigned i = count; i; i--) {
        const LcSandTrack *t = &tracks->ring[(tracks->sequence - i) % LC_SAND_TRACKS];
        unsigned age = (uint16_t)(tick - t->tick);
        if (t->kind > LC_TRACK_SKID || age > tick || age >= layer->recovery_ticks) {
            continue;
        }
        layer->tick = tick - age;
        fw_vec3_t a = fw_add(layer->center, fw_vec3(t->ax * .01f, 0, t->az * .01f));
        fw_vec3_t b = fw_add(layer->center, fw_vec3(t->bx * .01f, 0, t->bz * .01f));
        float yaw = atan2f(b.x - a.x, a.z - b.z);
        fw_surface_stroke(h, layer, FW_SURFACE_BRUSHES + t->kind, a, b, yaw,
                          t->kind == LC_TRACK_DRAG ? .73f : .92f, 0);
    }
}

// Use exactly the same height and sand finish for ballistic grains and the rendered bed.
static bool sand_patch(const LcScene *s, fw_surface_patch_t *patch) {
    const LcSand *sand = &s->sand;
    *patch = (fw_surface_patch_t){.center = fw_vec3(sand->center.x, sand->center.y, sand->center.z),
                                  .width = sand->width,
                                  .length = sand->width,
                                  .preset = FW_SURFACE_SAND,
                                  .material = fw_surface_sand()};
    fw_surface_material_t *m = &patch->material;
    m->thickness = .072f;
    m->ripples = .24f;
    m->variation = .58f;
    m->grain = .75f;
    m->brushes[FW_SURFACE_IMPACT] =
        (fw_surface_brush_t){.width = 3, .length = 3, .rim = .34f, .softness = .78f};
    m->brushes[FW_SURFACE_BOOT].width = .26f;
    m->brushes[FW_SURFACE_BOOT].length = .46f;
    m->packed = fw_vec3(.24f, .128f, .046f);
    m->loose = fw_vec3(.30f, .186f, .079f);
    const LcSandCover *cover = &s->sandCover;
    bool shallow = cover->thickness > 0 && cover->thickness <= 1 && cover->width >= 1 &&
                   cover->width <= sand->width && cover->length >= 1 && cover->length <= sand->width;
    if (shallow) {
        patch->width = cover->width;
        patch->length = cover->length;
        m->thickness = cover->thickness;
        m->loose = world_color(cover->loose);
        m->packed = world_color(cover->packed);
        m->variation = .18f;
        m->sparkle = .15f;
        m->boot_pressure = .83f;
    } else {
        patch->center.y -= m->thickness;
    }
    if (s->sandHistory.recovery > 0 && s->sandHistory.recovery <= 600) {
        m->recovery = s->sandHistory.recovery;
    }
    return shallow;
}

void sand_spray(fw_game_t *g, const LcScene *s) {
    if (!(s->sand.width > 0 && s->sand.width <= 500)) {
        return;
    }
    for (unsigned i = 0; i < ARRAY(s->sandHistory.blast); ++i) {
        const LcSandBlast *b = s->sandHistory.blast + i;
        if (!(b->radius > 0 && b->radius <= 64) || s->sand.tick != b->tick) {
            continue;
        }
        fw_surface_patch_t patch;
        sand_patch(s, &patch);
        fw_vec3_t at = fw_vec3(b->at.x, b->at.y, b->at.z);
        unsigned seed = b->tick * 6211u + i;
        if (!fw_surface_spray(g->level, &patch, at,
                              (fw_surface_spray_t){.kind = FW_SURFACE_SPRAY_BLAST, .seed = seed})) {
            continue;
        }
        // A low front of displaced sand travels outwards as the central spray rises.
        // Command seeds come from the recorded contact, including after a rewind.
        for (unsigned j = 0; j < 16; j++) {
            float angle = 2 * LC_PI * (j + lc_draw(&seed, 100) * .005f) / 16;
            fw_vec3_t dir = fw_vec3(cosf(angle), 0, sinf(angle));
            float speed = b->radius * (1.22f + .003f * lc_draw(&seed, 100));
            fw_vec3_t origin = fw_add(at, fw_scale(dir, b->radius * .105f));
            origin.y = patch.center.y + patch.material.thickness + .15f;
            fw_particles_emit(
                g->level, origin,
                (fw_particle_burst_t){.count = 7,
                                      .seed = seed,
                                      .lifetime_ms = 710,
                                      .lifetime_variation = .21f,
                                      .stagger_ms = 75,
                                      .velocity = fw_add(fw_scale(dir, speed), fw_vec3(0, 2.5f, 0)),
                                      .spread = 2.3f,
                                      .gravity = 6.8f,
                                      .radius = .18f,
                                      .end_radius = .98f,
                                      .turbulence = .3f,
                                      .color = fw_scale(patch.material.packed, 1.22f),
                                      .opacity = .50f,
                                      .fade_in = .12f,
                                      .fade_out = .7f,
                                      .flags = FW_PARTICLE_ALPHA});
        }
    }
}

// Project soot onto the displaced surface itself. A separate coplanar mesh
// would clip through the sand at a distance and cover stones in the blast.
static fw_overlays_t sand_scorch(const fw_scene_context_t *ctx, const LcScene *s) {
    const App *a = ctx->state;
    const LcSandHistory *h = &s->sandHistory;
    if (!a->impactAtlas || !h->blast[0].radius) {
        return (fw_overlays_t){0};
    }
    fw_overlay_t *layers = fw_alloc_push_struct_array(ctx->frame, fw_overlay_t, ARRAY(h->blast));
    unsigned n = 0;
    for (unsigned i = ARRAY(h->blast); i; i--) {
        const LcSandBlast *b = h->blast + i - 1;
        unsigned age = s->sand.tick - b->tick;
        if (!(b->radius > 0 && b->radius <= 64) || age >= 14 * RATE) {
            continue;
        }
        float width = 2 * b->radius * 512.f / 480.f;
        float turn = b->tick * 2.4f;
        fw_overlay_projector_t projector = {.center = fw_vec3(b->at.x, b->at.y, b->at.z),
                                            .right = {cosf(turn), 0, sinf(turn)},
                                            .up = {sinf(turn), 0, -cosf(turn)},
                                            .width = width,
                                            .height = width,
                                            .depth = .28f};
        fw_overlay_t layer = {.atlas = a->impactAtlas,
                              .sprite = 1,
                              .silhouette = true,
                              .tint = world_color(0x6a4327),
                              .opacity = .88f * (1 - lc_smooth(age / (14.f * RATE)))};
        if (fw_overlay_project(&layer.projection, projector, NULL, NULL)) {
            layers[n++] = layer;
        }
    }
    return (fw_overlays_t){layers, n};
}

// Reconstruct from this frame only. Replay seeks and practice resets must
// never carry tracks from a later tick or from a different round.
void draw_sand(const fw_scene_context_t *ctx, fw_scene_draw_t *out, const LcScene *s) {
    const LcSand *sand = &s->sand;
    if (!(sand->width > 0 && sand->width <= 500)) {
        return;
    }
    fw_surface_patch_t *patch = fw_alloc_push_struct(ctx->frame, fw_surface_patch_t);
    bool shallow = sand_patch(s, patch);
    const fw_surface_material_t *m = &patch->material;
    fw_surface_history_t *h = fw_alloc_push_struct(ctx->frame, fw_surface_history_t);
    memset(h, 0, sizeof *h);
    unsigned resolution = sand->width > 96 ? 2048 : 512;
    fw_surface_layer_t *layer = fw_scene_surfaces(ctx, out, patch, h, 1, sand->tick, resolution);
    if (!layer) {
        return;
    }
    layer->overlays = sand_scorch(ctx, s);
    if (s->warning.radius > 0) {
        layer->overlays = ground_warning(ctx->state, ctx->frame, s, NULL, layer->overlays);
    }
    static const fw_surface_brush_t extra[] = {
        [LC_TRACK_SLIDE] = {.width = .43f, .length = .43f, .rim = .32f, .softness = .61f},
        [LC_TRACK_DRAG] = {.width = .36f, .length = .36f, .rim = .19f, .softness = .91f},
        [LC_TRACK_SKID] = {.width = .72f, .length = .72f, .rim = .36f, .softness = .74f}};
    enum { BOWL = FW_SURFACE_BRUSHES + ARRAY(extra), STEPS = 10 };
    bool wide = s->sandHistory.recovery > 0 || s->sandHistory.blast[0].radius > 0;
    unsigned brushCount = BOWL + STEPS * (wide ? 2 : 1);
    fw_surface_brush_t *brushes = fw_alloc_push_struct_array(ctx->frame, fw_surface_brush_t, brushCount);
    memcpy(brushes, m->brushes, sizeof m->brushes);
    memcpy(brushes + FW_SURFACE_BRUSHES, extra, sizeof extra);
    // Nested, progressively deeper stamps round the floor of a large impact.
    // Only the outermost brush pushes sand up at the rim.
    for (unsigned j = 0; j < STEPS; ++j) {
        float span = 2.78f - .24f * j;
        brushes[BOWL + j] = (fw_surface_brush_t){.width = span, .length = span, .softness = 1};
    }
    for (unsigned j = 0; wide && j < STEPS; j++) {
        float span = 4.f * (1 - j * .09f);
        brushes[BOWL + STEPS + j] =
            (fw_surface_brush_t){.width = span, .length = span, .rim = j ? 0 : .28f, .softness = 1};
    }
    layer->brushes = brushes;
    layer->brush_count = brushCount;
    // The physical bowl sits under the wider, surface-projected scorch.
    // Smooth the centre with overlapping, progressively deeper impressions.
    for (unsigned i = 0; wide && i < ARRAY(s->sandHistory.blast); i++) {
        const LcSandBlast *b = s->sandHistory.blast + i;
        if (!(b->radius > 0) || sand->tick - b->tick >= layer->recovery_ticks) {
            continue;
        }
        layer->tick = b->tick;
        fw_vec3_t at = fw_vec3(b->at.x, b->at.y, b->at.z);
        for (unsigned j = 0; j < STEPS; j++) {
            float t = (j + 1.f) / STEPS;
            unsigned index = BOWL + STEPS + j;
            if (brushes[index].width > 2 * b->radius) {
                continue;
            }
            fw_surface_stamp(h, layer, index, at, 0, .15f + .78f * lc_smooth(t));
        }
    }
    const LcSandHistory *history = &s->sandHistory;
    bool extended = history->recovery > 0 && history->sequence == sand->sequence;
    const LcContact *contacts = extended ? history->contacts : sand->contacts;
    unsigned capacity = extended ? LC_LONG_CONTACTS : LC_CONTACTS;
    unsigned count = sand->sequence < capacity ? sand->sequence : capacity;
    if (extended && count > history->count) {
        count = history->count;
    }
    for (unsigned n = count; n; n--) {
        const LcContact *c = &contacts[(sand->sequence - n) % capacity];
        unsigned age = (uint16_t)(sand->tick - c->tick);
        if (age > sand->tick || age >= layer->recovery_ticks) {
            continue;
        }
        layer->tick = sand->tick - age;
        fw_vec3_t at = patch->center;
        at.x += c->x * .01f;
        at.z += c->z * .01f;
        float yaw = LC_PI - c->yaw * (LC_PI / 128);
        if (!c->impact) {
            fw_surface_stamp(h, layer, FW_SURFACE_BOOT, at, yaw, m->boot_pressure);
        } else if (shallow) {
            fw_surface_stamp(h, layer, FW_SURFACE_IMPACT, at, yaw, .27f);
            for (unsigned j = 0; j < STEPS; ++j) {
                float t = (j + 1.f) / STEPS;
                fw_surface_stamp(h, layer, BOWL + j, at, yaw, .27f + .73f * t * (2 - t));
            }
        } else {
            fw_surface_stamp(h, layer, FW_SURFACE_IMPACT, at, yaw, 1);
        }
    }
    sand_tracks(h, layer, sand->tick, &s->sandTracks);
    sand_tracks(h, layer, sand->tick, &s->bodyTracks);
    layer->tick = sand->tick;
}
