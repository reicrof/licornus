#include "host.h"
#include "face.h"

// The renderer owns sheet lifetimes. Share the same handles across outfits,
// opponents and rounds, even when two expressions use different dye colors.
static const fw_sprite_atlas_t *ink(fw_game_t *g, const char *id) {
    App *a = g->state;
    for (int k = 0; k < a->sheetCount; k++) {
        if (!strcmp(id, a->sheets[k].id)) {
            return a->sheets[k].atlas;
        }
    }
    if (a->sheetCount >= (int)ARRAY(a->sheets) || !face_available(id)) {
        return NULL;
    }
    char path[128];
    SET(path, "assets/characters/faces/%s.png", id);
    int k = a->sheetCount++;
    SET(a->sheets[k].id, "%s", id);
    a->sheets[k].atlas =
        fw_renderer_load_sprite_atlas(g->renderer, path, !strcmp(id, "_stubble") ? 3 : 2, 2);
    if (!a->sheets[k].atlas) {
        fprintf(stderr, "Skipping %s. %s\n", path, SDL_GetError());
    }
    return a->sheets[k].atlas;
}
bool wardrobe_expression(fw_game_t *g, Avatar *v, const char *id) {
    const fw_sprite_atlas_t *sheet = ink(g, id);
    if (!sheet) {
        return false;
    }
    v->ink[0] = sheet;
    SET(v->faces.id[0], "%.31s", id);
    return true;
}
void wardrobe_sheets(fw_game_t *g, Avatar *v, const Appearance *profile) {
    const int *p = profile->value;
    v->fit = p[BODY];
    v->hair = palette[p[HAIR_COLOR]];
    v->eyes = palette[p[EYES]];
    v->beard = p[BEARD] <= 5 ? p[BEARD] : 0;
    v->mustache = p[MOUSTACHE] == 1;
    if (v->beard || v->mustache) {
        v->stubble = ink(g, "_stubble");
    }
    for (int k = 0; k < v->faces.count; k++) {
        v->ink[k] = ink(g, v->faces.id[k]);
    }
}

fw_overlays_t wardrobe_face(const Avatar *v, fw_alloc_t *frame, int face, Placement p) {
    if (!v->ink[face]) {
        face = 0;
    }
    const char *id = v->faces.id[face];
    bool gold = !strcmp(id, "super-saiyan"), cyan = !strcmp(id, "super-saiyan-cyan");
    fw_overlay_t *layers = fw_alloc_push_struct_array(frame, fw_overlay_t, 3);
    fw_overlay_t layer = {.atlas = v->stubble, .tint = world_color(v->hair)};
    if (!lc_decal_project(&layer, p, -1)) {
        return (fw_overlays_t){0};
    }
    unsigned count = 0;
    if (v->stubble && v->beard) {
        layer.sprite = v->beard;
        layers[count++] = layer;
    }
    if (v->stubble && v->mustache) {
        layer.sprite = 6;
        layers[count++] = layer;
    }
    if (v->ink[face]) {
        layer.atlas = v->ink[face];
        layer.sprite = v->fit + 1;
        layer.mask_sprite = layer.sprite + 2;
        layer.red_dye = world_color(gold || cyan ? 0x63cfff : v->eyes);
        layer.green_dye = world_color(gold ? 0xffbf29 : cyan ? 0x0df2ff : v->hair);
        layer.tint = fw_vec3(1, 1, 1);
        layers[count++] = layer;
    }
    return (fw_overlays_t){layers, count};
}

fw_overlays_t wardrobe_logo(const App *a, fw_alloc_t *frame, int id, Placement p, float right) {
    if (!a->logos || id <= 0 || id >= limits[LOGO]) {
        return (fw_overlays_t){0};
    }
    bool tintable = id == 1 || id == 2 || id == 7 || id == 8 || id == 10;
    fw_overlay_t *layer = fw_alloc_push_struct(frame, fw_overlay_t);
    *layer =
        (fw_overlay_t){.atlas = a->logos,
                       .sprite = id,
                       .silhouette = tintable,
                       .tint = world_color(tintable ? palette[a->profile.value[LOGO_COLOR]] : 0xffffff)};
    float scale = .5f + .25f * a->profile.value[LOGO_SIZE];
    p.v[DW] *= scale;
    p.v[DH] *= scale;
    if (!lc_decal_project(layer, p, right)) {
        return (fw_overlays_t){0};
    }
    return (fw_overlays_t){layer, 1};
}

// SDK 1 packages released before lc_prop_logo supplied a world-space center.
// Convert those recordings to the rigid part's frame at the host boundary.
fw_overlays_t wardrobe_prop_logo(const App *a, fw_alloc_t *frame, const LcScene *s, unsigned index) {
    if (!(s->logoSize > 0) || !a->profile.value[LOGO]) {
        return (fw_overlays_t){0};
    }
    LcVec center = s->logoLocal;
    float size = s->logoSize, depth = s->logoDepth;
    if (s->logoCount) {
        if (index < s->logoFirst || index - s->logoFirst >= s->logoCount) {
            return (fw_overlays_t){0};
        }
    } else {
        const LcProp *p = s->prop + index;
        if (!(p->scale > 0)) {
            return (fw_overlays_t){0};
        }
        float x = s->logoAt.x - p->at.x, z = s->logoAt.z - p->at.z;
        float sn = sinf(p->yaw), cs = cosf(p->yaw);
        center = (LcVec){(cs * x - sn * z) / p->scale, (s->logoAt.y - p->at.y) / p->scale,
                         (sn * x + cs * z) / p->scale};
        size /= p->scale;
        depth = size;
    }
    Placement place = {{center.x, center.y, center.z, size, size, depth, 0, 1}};
    return wardrobe_logo(a, frame, a->profile.value[LOGO], place, -1);
}
