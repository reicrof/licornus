static void draw_guard(const Race *c, LcScene *s, float time, float t) {
    const LcPartKey(*motion)[GUARD_KEYS] = c->clockwise ? guardRight : guardLeft;
    float phase = 0, yaw = 0, y = .04f;
    if (c->signal == GREEN) {
        yaw = LC_PI;
        if (c->feint > 0) {
            motion = c->feintRight ? guardRight : guardLeft;
            phase = .425f * sinf(LC_PI * lc_clamp((time - c->feint) / .86f, 0, 1));
        }
        if (c->waves) {
            float elapsed = time - c->impact;
            if (elapsed < (c->waves - 1) * 1.2f && elapsed > -.75f) {
                float u = lc_clamp((fmodf(elapsed + 1.2f, 1.2f) - .45f) / .75f, 0, 1);
                y += 1.96f * sinf(u * LC_PI);
            }
        }
    } else if (c->signal == TURN) {
        yaw = LC_PI;
        phase = t;
    } else if (c->signal == RETURN) {
        if (c->flip) {
            motion = guardFlip;
        }
        phase = t;
    } else if (c->signal == FADE && c->thrown) {
        motion = guardThrow;
        phase = lc_clamp((time - c->since) / 1.16f, 0, 1);
    }
    for (int k = 0; k < GUARD_PARTS; k++) {
        char name[24];
        snprintf(name, sizeof name, "guard%d", k);
        lc_animated_prop(s, name, motion[k], GUARD_KEYS, phase, (LcVec){0, y, -guardDistance}, yaw, 1,
                         0xffffff);
    }
}

// Use the same attack drawing path in the opening and during play.
static void showcase(Race *demo, float now) {
    demo->signal = RED;
    demo->bomb = (Point){3, 99};
    const float detonation = -1.04f;
    demo->launch = -6.f + 1.16f * .37023926f;
    if (now >= -6) {
        demo->since = -6;
        demo->until = -4.64f;
        demo->signal = FADE;
        demo->thrown = true;
    }
    if (now >= -4.04f) {
        demo->thrown = false;
        demo->fuse = detonation;
    }
    if (now >= -3.95f) {
        demo->since = -3.95f;
        demo->until = -2.55f;
        demo->signal = RETURN;
        demo->flip = true;
    }
    if (now >= -2.55f) {
        demo->signal = GREEN;
    }
    // Intro draws can seek directly to any time, so reconstruct the whole skid.
    if (now >= demo->launch + touchdown) {
        float landed = fminf(now, demo->launch + flight);
        // The opening can seek past the detonation. Use the actual contact
        // and fuse times rather than the frame being inspected.
        bomb_contact(demo, (unsigned)floorf((landed + 10) * 60), landed, flight, false);
    }
    if (now >= detonation) {
        demo->fuse = 0;
        demo->blast = (LcSandBlast){
            {demo->bomb.x, 0, -demo->bomb.d}, blastRadius, (unsigned)ceilf((detonation + 10) * 60)};
    }
}

static void scenery(const Race *c, const LcRound *r, LcScene *s, float time) {
    // Stay below the 3 cm start line and the 5 cm finish tiles.
    lc_sand_surface(s, &c->sand, r->tick, 40, &c->blast);
    s->sandTracks = c->tracks;
    lc_volume(s, (LcVolume){LC_MIST, {0, 1, -46}, {42, 4, 72}, 0xffce86, .0032f, .0012f});
    lc_motes(s, (LcVec){c->runner[0].body.x, 1.1f, -c->runner[0].body.distance - 3}, (LcVec){6, 1, 6},
             r->tick, 0xffdf94, .023f, .15f);
    s->sandCover = (LcSandCover){
        .width = 61.4f, .length = 127, .thickness = .021f, .loose = 0xe8d7af, .packed = 0xc3a271};
    if (lc_prop(s, "courtyard", 0, 0, 0, 0, 1, 0xffffff)) {
        lc_ground_marks(s, r->tick, NULL);
    }
    s->bloodyCuts = true;
    static const struct {
        const char *mesh;
        float x, y, z, yaw, scale;
    } garden[] = {
#include "garden.inc"
    };
    for (unsigned i = 0; i < sizeof garden / sizeof *garden; i++) {
        if (garden[i].mesh[0] != 'o' && (fabsf(garden[i].z + c->runner[0].body.distance) > 19 ||
                                         fabsf(garden[i].x - c->runner[0].body.x) > 28)) {
            continue;
        }
        lc_prop(s, garden[i].mesh, garden[i].x, garden[i].y, garden[i].z, garden[i].yaw, garden[i].scale,
                0xffffff);
    }
    for (unsigned k = 0; k < c->wallCount; k++) {
        const Wall *w = c->walls + k;
        float x = w->at.x, z = -w->at.d;
        if (!w->broken) {
            if (w->material == BOARD) {
                for (int j = 0; j < 4; j++) {
                    lc_box(s, x, 1.325f + j * .25f, z, 10, .24f, .7f, j % 2 ? 0x92542c : 0xa7673e);
                }
                for (int sign = -1; sign <= 1; sign += 2) {
                    lc_box(s, x + 4 * sign, 1.7f, z + .38f, .23f, 1, .09f, 0x714021);
                    for (int j = 0; j < 2; j++) {
                        lc_box(s, x + 4 * sign, 1.35f + j * .7f, z + .44f, .07f, .07f, .035f, 0x39302b);
                    }
                }
            } else if (w->material == POST) {
                lc_box(s, x, .6f, z, w->width, 1.2f, .7f, 0x714021);
            } else if (lc_prop(s, "cover", x, 0, z, 0, w->width, 0xffffff)) {
                s->propHeight[s->props - 1] = w->height;
            }
        } else {
            for (int h = 0; h < 7; h++) {
                lc_box(s, x + (h - 3) * .6f, .09f, z + .38f * sinf(h * 9), .49f, .18f, .44f, 0xb1aaa1);
            }
            if (time - w->broken < .5f) {
                lc_burst(s, LC_DUST, x, .2f, z, 0xddcaa3, k + r->tick);
            }
        }
    }
    draw_items(c, r, s);
    // Keep every trip hazard visible even when the courtyard is full of items.
    // Quantize the existing sizes so all 120 stones use just seven prop slots.
    LcPropGroup rocks[7] = {0};
    for (int k = 0; k < ROCKS; k++) {
        Point q = c->rock[k];
        int size = 3 + (int)roundf(3 * cosf(k * 2));
        LcVec at = {q.x, .03f + s->sandCover.thickness, -q.d};
        lc_repeat(s, rocks + size, "stone", at, k * 1.32f, 0, .19f + .03f * size, 0xebe9e5);
    }
    if (c->thrown || c->fuse) {
        float elapsed = time - c->launch;
        float t = lc_clamp(elapsed / touchdown, 0, 1);
        LcXZ landing = bomb_position(c, elapsed);
        float f = lc_clamp(1 + (time - c->launch) / (1.16f * .37023926f), 0, 1) * (GUARD_KEYS - 1);
        unsigned i = (unsigned)f;
        const LcVec *a = guardPalm + i, *b = i + 1 < GUARD_KEYS ? a + 1 : a;
        float x = landing.x * t + (a->x + (b->x - a->x) * (f - i)) * (1 - t);
        float z = (a->z + (b->z - a->z) * (f - i) - guardDistance) * (1 - t) + landing.z * t;
        float y = (.35f + s->sandCover.thickness) * t + (a->y + (b->y - a->y) * (f - i)) * (1 - t) +
                  16 * t * (1 - t);
        lc_prop(s, "bomb", x, y, z, lc_clamp(elapsed / flight, 0, 1) * 17, .35f, 0xffffff);
        if (c->fuse) {
            float left = c->fuse - time;
            // Pulse on the same half and quarter seconds as the fuse beeps.
            float pulse = .5f + .5f * cosf(left * (left > 1 ? 4 : 8) * LC_PI);
            lc_ground_warning(s, (LcVec){c->bomb.x, 0, -c->bomb.d}, blastRadius, left / fuseSeconds,
                              lc_mix(0xff1407, 0xff6110, pulse));
            lc_point_light(s, (LcPointLight){.at = {x, .7f, z},
                                             .color = {1, .065f, .01f},
                                             .intensity = .8f + 2.4f * pulse,
                                             .radius = 2.6f});
            if (!((int)roundf(fabsf(time) / r->dt) % 6)) {
                lc_burst(s, LC_SPARK, x, .94f, z, 0xffa21b, r->tick);
            }
        }
    }
    const LcSandBlast *blast = &c->blast;
    unsigned age = r->tick - blast->tick;
    if (blast->radius > 0 && age < 81) {
        float t = age / 60.f;
        float heat = 1 - lc_smooth(t / .58f);
        float rise = lc_smooth(t / .42f);
        float reach = blast->radius * (.24f + .76f * lc_smooth(t / .22f));
        LcVec plume = lc_vadd(blast->at, (LcVec){0, 1.25f + rise * 1.65f + t, 0});
        float smoke = 1 - lc_smooth((t - .34f) / 1.01f);
        lc_volume(s, (LcVolume){LC_PLUME,
                                plume,
                                {3.1f + rise, 2.2f + rise * 2, 3.1f + rise},
                                0x784f2d,
                                smoke * .76f,
                                .035f * smoke});
        if (heat > 0) {
            lc_halo(s, lc_vadd(blast->at, (LcVec){0, .75f, 0}), (LcVec){reach, 1.2f, reach}, 0xff9227,
                    .76f * heat * heat);
            lc_beacon(s, plume, 0xffab38, 2.65f, 1.53f * heat * heat);
        }
        if (!age) {
            lc_burst(s, LC_BLAST, blast->at.x, .85f, blast->at.z, 0xff952b, blast->tick);
        }
        if (age < 30 && age % 6 == 0) {
            lc_burst(s, LC_SMOKE, blast->at.x, 1.21f, blast->at.z, 0x725435, blast->tick + age);
        }
    }
    for (unsigned k = 0; k < c->waves; k++) {
        float radius = wave_radius(c, k, time);
        if (radius <= 0) {
            continue;
        }
        // Only the arc that crosses the playable strip is visible.
        float limit = asinf(fminf(1, 31 / radius));
        for (int j = -36; j < 36; j++) {
            float a = limit * j / 36, b = limit * (j + 1) / 36;
            if (wave_blocked(c, k, radius * sinf((a + b) * .5f),
                             guardDistance - radius * cosf((a + b) * .5f))) {
                continue;
            }
            lc_beam(s, radius * sinf(a), radius * cosf(a) - guardDistance, radius * sinf(b),
                    radius * cosf(b) - guardDistance, .17f, .63f, .28f, 0xffbd26);
        }
    }
}

// Matched to the textured eyes of the exported neutral pose.
static const float eyeX = .531f, eyeY = 3.615f, eyeZ = -(FINISH + 3.5f) + 2.045f;
static void red_light(LcScene *s, LcVec at, float intensity, float radius) {
    lc_point_light(
        s, (LcPointLight){.at = at, .color = {1, .018f, .035f}, .intensity = intensity, .radius = radius});
}

// Share the eye light across simultaneous hits. Reserve lights for impacts
// before spending any remaining slots on the path nearest the camera.
static void lasers(const Race *c, const LcRound *r, LcScene *s, float time) {
    const LcVec source = {0, eyeY, eyeZ};
    LcVec nearest = {0};
    float distance = INFINITY, power = 0, peak = 0;
    bool opening = time < 0;
    if (opening && (time < -9.65f || time >= -8.6f)) {
        return;
    }
    for (unsigned i = 0; i < (opening ? 1u : r->count); ++i) {
        const Runner *p = c->runner + i;
        if (!opening && (!p->laser || p->hitUntil <= time)) {
            continue;
        }
        LcVec hit = opening ? (LcVec){-2, 1.48f, -102} : p->hit;
        float left = opening ? -8.6f - time : p->hitUntil - time;
        float strength = lc_smooth(lc_clamp(left / .13f, 0, 1));
        if (strength < .01f) {
            continue;
        }
        for (int sign = -1; sign <= 1; sign += 2) {
            LcVec eye = {sign * eyeX, eyeY, eyeZ};
            if (lc_segment(s, eye, hit, .085f * sqrtf(strength), 0xff121b)) {
                lc_emission(s, 15 * strength);
            }
        }
        float d = lc_vlength(lc_vsub(s->eye, hit));
        if (d < distance) {
            nearest = hit;
            distance = d;
            power = strength;
        }
        if (s->lights + 1 < sizeof s->light / sizeof *s->light) {
            red_light(s, lc_vadd(hit, lc_vmul(lc_vunit(lc_vsub(source, hit)), .52f)), 30 * strength, 6);
        }
        peak = fmaxf(peak, strength);
    }
    if (!peak) {
        return;
    }
    lc_bloom(s, .46f, 1.2f);
    lc_halo(s, source, (LcVec){1.9f, .88f, 1.2f}, 0xff140a, .85f * peak);
    lc_halo(s, nearest, (LcVec){.82f, .82f, .82f}, 0xff3212, 1.6f * power);
    red_light(s, lc_vadd(source, (LcVec){0, 0, .65f}), 18 * peak, 5);
    unsigned samples = (unsigned)ceilf(lc_vlength(lc_vsub(nearest, source)) / 9.f);
    unsigned available = sizeof s->light / sizeof *s->light - s->lights;
    if (samples > available) {
        samples = available;
    }
    for (unsigned j = 1; j <= samples; ++j) {
        red_light(s, lc_vlerp(source, nearest, (float)j / (samples + 1)), 16 * power, 12);
    }
}

static void course_camera(const Race *c, const LcRound *r, LcScene *s) {
    const LcCharacter *runner = &c->runner->body;
    LcCameraProfile view = lc_camera_profile(LC_CHASE);
    view.distance = 7.f;
    view.height = 1.5f;
    view.fov = LC_PI / 3;
    view.pitch = -LC_PI * .1f;
    view.minPitch = -1.22173f;
    view.maxPitch = -.087266f;

    // Tighten this frame's upper limit when the sightline crosses intact cover.
    float sn = sinf(r->aimX), cs = cosf(r->aimX);
    for (unsigned k = 0; k < c->wallCount; k++) {
        const Wall *w = c->walls + k;
        if (w->broken || fabsf(cs) < .05f) {
            continue;
        }
        float span = (runner->distance - w->at.d) / cs;
        if (span >= 0 && span < view.distance &&
            fabsf(runner->x - span * sn - w->at.x) < w->width * .5f + .5f) {
            float top = w->height + .24f - view.height - runner->y;
            view.maxPitch = fminf(view.maxPitch, -atan2f(top, fmaxf(.6f, span - .5f)));
        }
    }
    view.minPitch = fminf(view.minPitch, view.maxPitch);
    lc_character_view_profile(s, runner, 0, r, &view);
    s->eye.z = fmaxf(-115.5f, s->eye.z);
}

static void courtyard_draw(const void *data, const LcRound *r, LcScene *s, float story) {
    float time = story >= 0 ? story - 10 : r->time;
    const Race *c = data;
    const Runner *local = c->runner;
    Race demo;
    if (time < 0) {
        demo = *c;
        showcase(&demo, time);
        c = &demo;

    } else {
        s->audio = c->audio.out;
    }
    course_camera(c, r, s);
    if (time < 0) {
        // Pull back to reveal the runner in the laser path, then the bomb's landing area.
        float reveal = lc_clamp((time + 10) / 2.4f, 0, 1);
        reveal = lc_smooth(reveal);
        float orbit = lc_clamp((time + 7.6f) / 4.5f, 0, 1);
        float pull = lc_clamp((time + 1.f), 0, 1);
        pull = lc_smooth(pull);
        float track = 1 - pull;
        float x = -4 + 6 * orbit;
        lc_camera(s, x * track + s->eye.x * pull, (3.6f + reveal * 2 + orbit * 4) * track + s->eye.y * pull,
                  (-104 + reveal * 11 + orbit * 5) * track + s->eye.z * pull,
                  (.35f - reveal * .18f - orbit * .2f) * track,
                  (-.04f - reveal * .18f - orbit * .12f) * track + s->pitch * pull, .87f + .1772f * pull);
    }
    s->nameplates = time >= 0;
    s->nameplateFadeDistance = FINISH / 2;
    float t = lc_clamp((time - c->since) / fmaxf(.01f, c->until - c->since), 0, 1);
    bool watch = c->signal == RED;
    draw_guard(c, s, time, t);
    scenery(c, r, s, time);
    if (watch || c->signal == CHARGE || c->signal == FADE) {
        float charge = watch                 ? lc_clamp((time + 10) * 5, 0, 1)
                       : c->signal == CHARGE ? t
                                             : lc_clamp((c->until - time) / .2f, 0, 1);
        for (int sign = -1; sign <= 1; sign += 2) {
            float w = .207f * charge;
            if (w > .001f) {
                lc_prop(s, "lens", eyeX * sign, eyeY, eyeZ, 0, w, 0xff130b);
                lc_prop(s, "lens", eyeX * sign, eyeY + .036f, eyeZ + .114f, 0, w * .39f, 0xffcd7b);
            }
            if (charge > .6f && !((int)(fabsf(time) * 60) % 7)) {
                lc_burst(s, LC_SPARK, eyeX * sign, eyeY, eyeZ + .14f, 0xff1906, r->tick + sign);
            }
        }
    }
    lasers(c, r, s, time);
    for (unsigned i = 0; i < r->count; i++) {
        const Runner *p = c->runner + i;
        LcPose pose = {0};
        if (p->respawn) {
            float t = lc_clamp((time + .7f - p->respawn) / .46f, 0, .999f);
            pose = (LcPose){.clip = "stumble",
                            .phase = t,
                            .yaw = p->body.yaw,
                            .fall = true,
                            .lift = .48f * sinf(t * LC_PI),
                            .impulse = {-1.9f * sinf(p->body.yaw), 1.5f, -1.9f * cosf(p->body.yaw)}};
            lc_face(s, i, "hurt");
        } else if (time >= 0 && p->recovery > time && !p->body.down) {
            pose = (LcPose){.clip = "shove",
                            .yaw = atan2f(p->aim.x, -p->aim.d),
                            .phase = .7f * (1 - (p->recovery - time) / .45f)};
        }
        lc_character_pose(&p->body, i, r, s, &pose);
        if (p->hitUntil > 0 && p->hitUntil > time) {
            if (lc_event_now(r, p->hitTick)) {
                lc_burst(s, LC_SPARK, p->hit.x, p->hit.y, p->hit.z, 0xd91927, r->tick + i);
            }
        }
        if (p->respawn && pose.phase < .07f) {
            lc_burst(s, LC_SPARK, p->body.x, s->actor[i].at.y + 1.41f, -p->body.distance, 0xff3e17,
                     r->tick + i);
        }
        if (time < -1.f && i == 1) {
            float progress = lc_clamp((time + 9.65f) / .75f, 0, .999f);
            lc_actor(s, i, -2, 0, -102, LC_PI, progress > 0 ? "stumble" : "idle", progress);
            if (progress > 0) {
                lc_face(s, i, "hurt");
            }
            continue;
        }
    }
    if (drain(local) > 0 && !local->respawn) {
        lc_vitality(s, 1 - local->bloodLoss * .01f, "Blood");
    }
    const char *cue[] = {"Run", "Guard turning", "Hold still", "Freeze", "Stand by", "Turning away"};
    const char *status = cue[c->signal];
    if (c->fuse && hypotf(local->body.x - c->bomb.x, local->body.distance - c->bomb.d) < blastRadius) {
        status = "Leave the blast zone";
    }
    if (c->waves && c->signal == GREEN && time > c->impact - .75f) {
        status = "Jump the shockwaves";
    }
    if (c->thrown) {
        status = "Bomb incoming";
    }
    if (watch && !exposed(c, local)) {
        status = "In cover";
    }
    if (lc_crawling(&local->body) && !local->body.down && !local->respawn && !watch && c->signal == GREEN &&
        !c->fuse && !c->waves) {
        status = lc_immobilized(&local->body) ? "Unable to move" : "Crawling";
    }
    s->minimalHud = true;
    lc_heading(s, "%s    /    %d s", status, (int)fmaxf(0, ceilf(90 - time)));
    if (local->respawn) {
        lc_detail(s, local->bloodLoss >= 100 ? "Bled out. Returning to the start"
                                             : "Caught! Returning to the start");
    } else if (local->body.down) {
        lc_detail(s, "Knocked down");
    } else {
        if (local->held) {
            const char *names[] = {"", "Green shell", "Banana", "Subwoofer", "Blue shell"};
            bool waiting = local->held == BLUE && leader_target(c, r, 0) < 0;
            bool ready = !waiting && !local->releaseAt && local->recovery <= time &&
                         local->body.rise <= time && local->body.sprint <= time &&
                         lc_character_can(&local->body, LC_THROW);
            lc_item(s, waiting ? "Waiting for target" : names[local->held], THROW | RECALL, ready);
            lc_detail(s, "%s", s->itemLabel);
        } else {
            lc_detail(s, "%.0f of 110 m    /    %d penalties", local->body.distance, local->faults);
        }
    }
    if (!local->respawn) {
        lc_character_ability(&local->body, r, s);
    }
    lc_meter(s, local->body.distance / FINISH);
}

static void draw(const void *data, const LcRound *r, LcScene *s) { courtyard_draw(data, r, s, -1); }
enum { INTRO_CAST = 5 };
static LcPregameTiming intro_timing(const LcPregameContext *c) {
    (void)c;
    return lc_pregame_timing(10, 0);
}
static void intro_begin(void *data, const LcPregameContext *c, LcPrepPhase phase) {
    (void)phase;
    LcRound r = lc_pregame_round(c);
    r.count = INTRO_CAST;
    initialize(data, &r);
}
static void intro_draw(const void *data, const LcPregameContext *c, const LcPresentationTime *t, LcScene *s,
                       LcPresentationOverlay *o) {
    (void)o;
    LcRound cast = lc_pregame_round(c);
    cast.count = INTRO_CAST;
    float elapsed = c->reduced_motion ? 9.99f : t->elapsed;
    cast.tick = (unsigned)floorf(elapsed * 60 + .0001f);
    courtyard_draw(data, &cast, s, elapsed);
    s->volumeTime = elapsed;
    intro_audio(&s->audio, t);
}
