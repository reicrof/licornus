#include "host.h"
#include "palette.h"
#include <fieldwork/world.h>
#include <fieldwork/particles.h>
#include <fieldwork/decals.h>

// Fieldwork owns the transient pool. Scene commands carry seeds and positions
// through a replay, so seeking across games never borrows an emitter.
void particle_init(fw_game_t *g) {
    App *a = g->state;
    uint64_t *clock = fw_world_new(g->level, uint64_t);
    if (clock &&
        fw_particles_create(g->level, (fw_particle_limits_t){.particles = 6000, .bursts = 256}, clock)) {
        *clock = 0;
        a->effectTick = clock;
        a->windAtlas = fw_renderer_load_particle_atlas(g->renderer, "assets/effects/wind.png", 4, 1);
        if (!a->windAtlas) {
            fprintf(stderr, "Wind trails unavailable. %s\n", SDL_GetError());
        }
    }
    const char *warning = "assets/effects/warning.png";
    if (valid_effect_sheet(warning, "warning")) {
        a->warningAtlas = fw_renderer_load_sprite_atlas(g->renderer, warning, 2, 1);
    }
    // Ground stains and mesh wounds share a single renderer-owned sheet.
    const char *blood = "assets/effects/blood.png";
    a->blood =
        valid_effect_sheet(blood, "blood") ? fw_renderer_load_sprite_atlas(g->renderer, blood, 2, 2) : NULL;
    a->halo = fw_renderer_load_volume_shader(g->renderer, "halo.frag");
    if (!a->halo) {
        fprintf(stderr, "Soft glow unavailable. %s\n", SDL_GetError());
    }
    const char *impacts = "assets/effects/impacts.png";
    if (valid_effect_sheet(impacts, "impacts")) {
        a->impactAtlas = fw_renderer_load_sprite_atlas(g->renderer, impacts, 2, 2);
    }
    if (a->blood || a->impactAtlas) {
        uint64_t *tick = fw_world_new(g->level, uint64_t);
        if (tick && fw_decals_create(g->level, LC_MARKS, tick)) {
            a->markTick = tick;
            *tick = 0;
        }
    }
    if (!a->markTick) {
        fprintf(stderr, "Ground stains unavailable. %s\n", SDL_GetError());
    }
}

static void reset_marks(fw_game_t *g, App *a) {
    fw_decals_clear(g->level);
    a->markSequence = 0;
    *a->markTick = 0;
}

// Append new stamps during normal play. On seeking, restore the retained
// history in time order, including growth and fade already in progress.
static void ground_frame(fw_game_t *g, bool changed) {
    App *a = g->state;
    if (!a->markTick) {
        return;
    }
    const LcScene *s = &a->scene;
    unsigned seq = s->marks.sequence;
    if (changed || s->markTick < *a->markTick || seq < a->markSequence ||
        (a->screen == PLAYBACK && a->frame == 1) || seq - a->markSequence > LC_MARKS) {
        reset_marks(g, a);
    }
    bool studio = a->screen == STUDIO && s->bloodyCuts;
    const Item *item = current(a);
    bool game = (a->screen == LIVE || a->screen == HOW || a->screen == PLAYBACK) &&
                (s->groundProp || s->floorMarks) && item;
    // The decal pool is reset on scene changes. Never reinterpret a cut as an
    // impact if the optional wound sheet is absent.
    bool impacts = game && item->impacts && !s->bloodyCuts;
    const fw_sprite_atlas_t *atlas = impacts ? a->impactAtlas : a->blood;
    if ((!studio && !(game && (impacts || item->blood))) || !atlas ||
        !fw_renderer_set_decal_atlas(g->renderer, atlas)) {
        return;
    }
    unsigned first = seq > LC_MARKS ? seq - LC_MARKS : 0;
    if (a->markSequence < first) {
        a->markSequence = first;
    }
    while (a->markSequence < seq) {
        const LcMark *m = &s->marks.ring[a->markSequence % LC_MARKS];
        a->markSequence++;
        if (m->tick > s->markTick || m->tick < *a->markTick ||
            m->kind < (impacts ? LC_SCORCH : LC_BLOOD_POOL) ||
            m->kind > (impacts ? LC_DART_WALL : LC_BLOOD_DROPS) || s->markTick - m->tick >= 24 * RATE) {
            continue;
        }
        *a->markTick = m->tick;
        if (impacts) {
            bool wall = m->kind == LC_DART_WALL;
            bool scorch = m->kind == LC_SCORCH;
            unsigned life = scorch ? 18000 : 5600;
            if (s->markTick - m->tick < life * RATE / 1000) {
                fw_decals_emit(
                    g->level, (fw_decal_t){.position = {m->at.x, m->at.y, m->at.z},
                                           .normal = wall ? fw_vec3(sinf(m->rotation), 0, cosf(m->rotation))
                                                          : fw_vec3(0, 1, 0),
                                           .radius = m->radius,
                                           .rotation = wall ? 0 : m->rotation,
                                           .depth = .14f,
                                           .sprite = 1 + m->kind - LC_SCORCH,
                                           .opacity = scorch ? .89f : .69f,
                                           .grow_ms = scorch ? 110 : 0,
                                           .lifetime_ms = life,
                                           .fade_ms = life / 3});
            }
            continue;
        }
        // Alpha-composite wet pools so several simultaneous hits don't multiply to black.
        bool pool = m->kind == LC_BLOOD_POOL;
        fw_decals_emit(g->level, (fw_decal_t){.position = {m->at.x, m->at.y, m->at.z},
                                              .normal = {0, 1, 0},
                                              .depth = .055f,
                                              .radius = m->radius,
                                              .rotation = m->rotation,
                                              .sprite = m->kind,
                                              .blend = pool ? FW_DECAL_EMISSIVE : FW_DECAL_MULTIPLY,
                                              .opacity = pool ? .95f : .89f,
                                              .grow_ms = pool ? 820 : 70,
                                              .lifetime_ms = 24000,
                                              .fade_ms = 4000});
    }
    *a->markTick = s->markTick;
}
// One short burst per tick and actor. Alternating shoulders and heights
// leave the face clear. Released streaks stay in world space on turns.
static void wind_trails(fw_game_t *g, const LcScene *s) {
    for (unsigned i = 0; i < LC_PLAYERS; ++i) {
        const LcActor *a = &s->actor[i];
        if (!(s->windTrails & (1u << i)) || !(a->scale > 0) || !isfinite(a->yaw)) {
            continue;
        }
        unsigned seed = s->windTick + 37u * i;
        float side = seed % 2 ? 1 : -1;
        float height = .70f + .15f * ((seed * 5u % 13u) % 7u);
        float sn = sinf(a->yaw), cs = cosf(a->yaw);
        fw_vec3_t origin =
            fw_vec3(a->at.x + (.41f * side * cs + .32f * sn) * a->scale, a->at.y + height * a->scale,
                    a->at.z + (.32f * cs - .41f * side * sn) * a->scale);
        fw_vec3_t flow = fw_vec3(1.04f * side * cs - 5.5f * sn, -.26f, -1.04f * side * sn - 5.5f * cs);
        fw_particle_burst_t gust = {.count = 2,
                                    .seed = seed * 2654435761u,
                                    .lifetime_ms = 184,
                                    .lifetime_variation = .18f,
                                    .stagger_ms = 18,
                                    .velocity = fw_scale(flow, a->scale),
                                    .spread = .78f * a->scale,
                                    .gravity = 2.2f * a->scale,
                                    .turbulence = .032f * a->scale,
                                    .radius = .28f * a->scale,
                                    .end_radius = .63f * a->scale,
                                    .color = {1.7f, 2.15f, 2.35f},
                                    .opacity = .82f,
                                    .fade_in = .17f,
                                    .fade_out = .56f,
                                    .sprite = 1,
                                    .sprite_count = 4,
                                    .flags = FW_PARTICLE_ALPHA | FW_PARTICLE_ALONG_VELOCITY};
        fw_particles_emit(g->level, origin, gust);
    }
}

void particle_frame(fw_game_t *g) {
    App *a = g->state;
    bool changed = a->effectScreen != (int)a->screen || a->effectGame != a->current;
    ground_frame(g, changed);
    a->effectScreen = a->screen;
    a->effectGame = a->current;
    if (!a->effectTick) {
        return;
    }
    if (a->screen == STUDIO) {
        // Pausing and seeking also pause and rewind the effects clock.
        unsigned tick = a->scene.markTick;
        if (changed || tick < *a->effectTick) {
            fw_particles_clear(g->level);
            *a->effectTick = 0;
        }
        if (tick == *a->effectTick) {
            return;
        }
        *a->effectTick = tick;
    } else {
        if (changed) {
            fw_particles_clear(g->level);
        }
        if (a->screen != LIVE && a->screen != HOW && a->screen != PLAYBACK && a->screen != COUNTDOWN) {
            return;
        }
        ++*a->effectTick;
    }
    const LcScene *s = &a->scene;
    sand_spray(g, s);
    if (a->windAtlas && s->windTrails && a->screen != COUNTDOWN) {
        wind_trails(g, s);
    }
    for (unsigned i = 0; i < s->burstCount && i < ARRAY(s->bursts); i++) {
        const LcBurst *b = s->bursts + i;
        fw_particle_burst_t effect;
        switch (b->kind) {
        case LC_CUSTOM_BURST: {
            const LcParticles *p = &s->particle[i];
            if (!p->count || p->count > 256 || !(p->life > 0 && p->life <= 30)) {
                continue;
            }
            effect = (fw_particle_burst_t){.count = p->count,
                                           .lifetime_ms = (unsigned)fmaxf(1, p->life * 1000 + .5f),
                                           .radius = p->radius,
                                           .end_radius = p->endRadius,
                                           .velocity = {p->velocity.x, p->velocity.y, p->velocity.z},
                                           .spread = p->spread,
                                           .gravity = p->gravity,
                                           .opacity = p->opacity};
            break;
        }
        case LC_SPARK:
            effect = (fw_particle_burst_t){.count = 16,
                                           .lifetime_ms = 320,
                                           .radius = .066f,
                                           .velocity = {0, 1.5f, 0},
                                           .spread = 1.6f,
                                           .gravity = 7};
            break;
        case LC_FIRE:
            effect = (fw_particle_burst_t){.count = 64,
                                           .lifetime_ms = 740,
                                           .radius = .42f,
                                           .velocity = {0, 6, 0},
                                           .spread = 1.25f,
                                           .turbulence = .34f,
                                           .stagger_ms = 236,
                                           .gravity = 6,
                                           .opacity = .69f};
            break;
        case LC_SMOKE:
            effect = (fw_particle_burst_t){.count = 12,
                                           .lifetime_ms = 1700,
                                           .radius = .34f,
                                           .end_radius = .74f,
                                           .velocity = {0, 1.9f, 0},
                                           .spread = .54f,
                                           .stagger_ms = 280,
                                           .turbulence = .45f,
                                           .fade_in = .12f,
                                           .fade_out = .8f,
                                           .opacity = .36f,
                                           .flags = FW_PARTICLE_ALPHA};
            break;
        case LC_BLAST:
            effect = (fw_particle_burst_t){.count = 156,
                                           .lifetime_ms = 810,
                                           .radius = .56f,
                                           .spread = 13,
                                           .spread_drag = 2,
                                           .gravity = 5,
                                           .velocity = {0, 2, 0},
                                           .turbulence = .2f};
            break;
        case LC_BLOOD:
            if (!a->blood) {
                continue;
            }
            effect = (fw_particle_burst_t){.count = 10,
                                           .lifetime_ms = 385,
                                           .radius = .064f,
                                           .end_radius = .027f,
                                           .velocity = {0, .45f, 0},
                                           .spread = 1.4f,
                                           .gravity = 12,
                                           .opacity = 1,
                                           .fade_out = .25f,
                                           .flags = FW_PARTICLE_ALPHA};
            break;
        case LC_DUST:
            effect = (fw_particle_burst_t){.count = 9,
                                           .lifetime_ms = 450,
                                           .radius = .11f,
                                           .end_radius = .32f,
                                           .velocity = {0, .44f, 0},
                                           .spread = .94f,
                                           .opacity = .48f,
                                           .flags = FW_PARTICLE_ALPHA};
            break;
        default:
            continue;
        }
        effect.seed = b->seed;
        effect.color = world_color(b->color);
        fw_particles_emit(g->level, fw_vec3(b->at.x, b->at.y, b->at.z), effect);
    }
}
