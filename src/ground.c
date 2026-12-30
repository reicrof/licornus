#include "host.h"
#include "palette.h"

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

// Reconstruct from this frame only. Replay seeks and practice resets must
// never carry tracks from a later tick or from a different round.
void draw_sand(const fw_scene_context_t *ctx, fw_scene_draw_t *out, const LcScene *s) {
    const LcSand *sand = &s->sand;
    if (!(sand->width > 0 && sand->width <= 500)) {
        return;
    }
    fw_surface_patch_t *patch = fw_alloc_push_struct(ctx->frame, fw_surface_patch_t);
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
    fw_surface_history_t *h = fw_alloc_push_struct(ctx->frame, fw_surface_history_t);
    memset(h, 0, sizeof *h);
    unsigned resolution = sand->width > 96 ? 2048 : 512;
    fw_surface_layer_t *layer = fw_scene_surfaces(ctx, out, patch, h, 1, sand->tick, resolution);
    if (!layer) {
        return;
    }
    if (s->warning.radius > 0) {
        layer->overlays = ground_warning(ctx->state, ctx->frame, s, NULL, (fw_overlays_t){0});
    }
    static const fw_surface_brush_t extra[] = {
        [LC_TRACK_SLIDE] = {.width = .43f, .length = .43f, .rim = .32f, .softness = .61f},
        [LC_TRACK_DRAG] = {.width = .36f, .length = .36f, .rim = .19f, .softness = .91f},
        [LC_TRACK_SKID] = {.width = .72f, .length = .72f, .rim = .36f, .softness = .74f}};
    enum { BOWL = FW_SURFACE_BRUSHES + ARRAY(extra), STEPS = 10 };
    fw_surface_brush_t *brushes = fw_alloc_push_struct_array(ctx->frame, fw_surface_brush_t, BOWL + STEPS);
    memcpy(brushes, m->brushes, sizeof m->brushes);
    memcpy(brushes + FW_SURFACE_BRUSHES, extra, sizeof extra);
    // Nested, progressively deeper stamps round the floor of a large impact.
    // Only the outermost brush pushes sand up at the rim.
    for (unsigned j = 0; j < STEPS; ++j) {
        float span = 2.78f - .24f * j;
        brushes[BOWL + j] = (fw_surface_brush_t){.width = span, .length = span, .softness = 1};
    }
    layer->brushes = brushes;
    layer->brush_count = BOWL + STEPS;
    unsigned count = sand->sequence < LC_CONTACTS ? sand->sequence : LC_CONTACTS;
    for (unsigned n = count; n; n--) {
        const LcContact *c = &sand->contacts[(sand->sequence - n) % LC_CONTACTS];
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
