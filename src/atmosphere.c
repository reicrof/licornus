#include "host.h"
#include "palette.h"

void draw_volumes(const fw_scene_context_t *ctx, fw_scene_draw_t *out, const LcScene *s) {
    if (!s->volumes || s->volumes > ARRAY(s->volume) || !isfinite(s->volumeTime)) {
        return;
    }
    fw_volume_t *items = fw_alloc_push_struct_array(ctx->frame, fw_volume_t, s->volumes);
    unsigned count = 0;
    const App *a = ctx->state;
    for (unsigned j = 0; j < s->volumes; ++j) {
        const LcVolume *v = &s->volume[j];
        fw_vec3_t at = fw_vec3(v->at.x, v->at.y, v->at.z);
        fw_vec3_t radii = fw_vec3(v->size.x, v->size.y, v->size.z);
        fw_vec3_t color = world_color(v->color);
        fw_volume_t medium;
        switch (v->kind) {
        case LC_SHAFT:
            if (!out->environment->sun.cast_shadows || out->environment->sun.direction.y >= 0) {
                continue;
            }
            medium = fw_volume_shaft(at, out->environment->sun.direction, radii.y, radii.x, radii.z);
            break;
        case LC_PLUME:
            medium = fw_volume_smoke(at, radii);
            medium.params[2] = .13f;
            medium.params[3] = radii.x > 3 ? .11f * at.x + .17f * at.z : .71f * j;
            medium.extinction = v->density;
            medium.tint = color;
            break;
        case LC_MIST:
            medium = fw_volume_fog(at, radii);
            medium.extinction = v->density;
            medium.tint = color;
            break;
        case LC_GLOW:
            if (!a->halo) {
                continue;
            }
            medium = fw_volume_fog(at, radii);
            medium.extinction = 0;
            medium.shader = a->halo;
            medium.emission = fw_scale(color, v->density);
            break;
        default:
            continue;
        }
        medium.sun_scattering = v->scatter;
        if (v->kind == LC_PLUME && radii.x > 3) {
            // Close-up clouds span most of the screen. Undersampling the
            // noise field produces crawling diagonal bands during a blast.
            medium.sampling =
                (fw_volume_sampling_t){.min_samples = 12, .max_samples = 24, .step_metres = .28f};
        } else if (v->kind != LC_SHAFT) {
            medium.sampling =
                (fw_volume_sampling_t){.min_samples = 2, .max_samples = 6, .step_metres = .8f};
        }
        items[count++] = medium;
    }
    out->volumes = (fw_volume_draw_t){.items = items, .count = count, .seconds = s->volumeTime};
}
