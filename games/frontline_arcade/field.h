#pragma once
enum { GOLD = 0xffd147, DANGER = 0xf24334, PAPER = 0xfff3d9, INK = 0x181c17 };
static const char *const model[] = {"rifle", "mp18", "shotgun", "lewis", "rifle_bayonet"};
static LcVec to_world(LcXZ origin, float yaw, float x, float h, float z) {
    return lc_xyz(lc_add(origin, lc_rotate((LcXZ){x, z}, yaw)), h);
}
static void ground(const Battle *g, LcScene *s, float now, float raise) {
    s->minimalHud = true;
    s->blackStage = true;
    lc_sunlight(s, (LcVec){-.56f, -1, .25f}, (LcVec){1.73f, 1.51f, 1.16f}, (LcVec){.68f, .69f, .78f});
    lc_prop(s, "earth", 0, s->sand.width ? -.12f : -.028f, 0, 0, 240, 0x4c3d26);
    if (lc_prop(s, "earth", 0, s->sand.width ? -.085f : 0, 0, 0, 9 * g->radius, 0x705c3b) &&
        !s->sand.width) {
        lc_ground_marks(s, g->tick, &g->scars);
    }
    lc_bloom(s, .22f, 1.21f);
    lc_volume(
        s, (LcVolume){LC_MIST, {0, 1, 0}, {g->radius * 1.5f, 2, g->radius * 1.5f}, 0xe5aa66, .014f, .007f});
    lc_prop(s, "line", 0, .016f, 0, 0, g->radius, 0xd3b273);
    unsigned seed = 4321;
    for (int i = 0; i < 190; i++) {
        float a = lc_draw(&seed, 65536) * LC_PI / 32768;
        float r = g->radius + 2.5f + lc_draw(&seed, 10000) * .0001f * (3 * g->radius - 2.5f);
        float f = lc_draw(&seed, 1000) * .001f;
        if (raise < 0 && lc_dist(g->focus, wheel(a, r)) > 34) {
            continue;
        }
        if (i < 70) {
            if (lc_prop(s, "disc", r * sinf(a), .012f, r * cosf(a), 0, 1 + 1.6f * f, 0x422f1b)) {
                s->propHeight[s->props - 1] = .02f;
            }
        } else {
            float d = .2f + .5f * f;
            LcBox *b = lc_box(s, r * sinf(a), .15f, r * cosf(a), d, d * .6f, d * (.6f + .8f * f), 0x635a4e);
            if (b) {
                b->yaw = a * 13;
                b->tilt = f * .34f - .17f;
            }
        }
    }
    lc_prop(s, "pole", 0, 0, 0, 0, 1, 0xffffff);
    if (lc_prop(s, "cloth", 0, .6f + 3.95f * (raise < 0 ? 1 : raise), 0, 0, 1, 0xffffff)) {
        float phase = 5.5f * now;
        float *w = s->propWeights[s->props - 1];
        w[0] = .5f + .5f * cosf(phase);
        w[1] = .5f - .5f * sinf(phase);
        w[2] = .5f + .5f * cosf(.45f * phase);
        w[3] = .5f - .5f * sinf(.45f * phase);
    }
}
static void soldiers(const Battle *g, const LcRound *r, LcScene *s, float now, bool salute) {
    for (int i = 0; i < g->n; i++) {
        const Soldier *p = g->p + i;
        bool roll = p->roll > 0, melee = p->swing > 27;
        float yaw = lc_bearing(salute ? lc_mul(p->pos, -1) : roll ? p->evade : p->dir);
        const char *clip = salute      ? "salute"
                           : !p->hp    ? "down"
                           : roll      ? "dodge"
                           : melee     ? "bayonet"
                           : p->moving ? "march"
                                       : "standing";
        float time = salute   ? now
                     : !p->hp ? lc_smooth((180 - p->down) / 24.f) * .998f
                     : roll   ? (18 - p->roll) * dt
                     : melee  ? (48 - p->swing) * dt
                              : now + i * .23f;
        lc_actor(s, i, p->pos.x, 0, p->pos.z, yaw, clip, time);
        if (g->ragdolls && !salute && !p->hp) {
            lc_fall(s, i, lc_xyz(lc_mul(p->dir, -2.4f), 2));
        }
        lc_face(s, i, !p->hp ? "dead" : g->tick - p->pain < 24 ? "hurt" : "focused");
        lc_attach(s, i, "Head", "steel", (LcVec){0, 0, 0}, 0, 1, r->color[i]);
        if (salute) {
            continue;
        }
        if (!i) {
            lc_prop(s, "ring", p->pos.x, .035f, p->pos.z, 0, .8f, p->immune ? 0x63f8ff : GOLD);
        }
        if (!p->hp || roll) {
            continue;
        }
        lc_attach(s, i, "RightHand", model[melee ? BAYONET : p->gun], (LcVec){-.03f, .04f, .06f}, 0, 1,
                  0xffffff);
        if (p->flash > 0 && g->tick - p->flash < 4) {
            LcVec tip = to_world(p->pos, yaw, .16f, 1.22f, 1.25f);
            lc_box(s, tip.x, tip.y, tip.z, .24f, .25f, .25f, 0xffc331);
            lc_beacon(s, tip, 0xffbe4d, .85f, .58f * (4 - (g->tick - p->flash)));
            if (g->tick == p->flash) {
                lc_burst(s, LC_SPARK, tip.x, tip.y, tip.z, 0xffdc87, p->flash + i);
            }
        }
    }
}
static void attackers(const Battle *g, LcScene *s, float now) {
    LcPropGroup weapons[5] = {0}, caps[3] = {0};
    const unsigned color[] = {0x484830, 0x94251c, 0x141719};
    for (int i = 0; i < g->slots; i++) {
        const Enemy *e = g->enemy + i;
        if (!e->maxSpeed || (!e->body && lc_dist(e->pos, g->focus) > (g->practice ? 14 : 34))) {
            continue;
        }
        float yaw = lc_bearing(e->dir);
        if (e->death && e->body) {
            int k = e->body - 1;
            lc_actor(s, k, e->pos.x, 0, e->pos.z, yaw, "march", e->death * dt + i * .13f);
            lc_face(s, k, "dead");
            lc_fall(s, k, lc_xyz(lc_mul(e->dir, -2.8f), 2.4f));
            lc_attach(s, k, "Head", "steel", (LcVec){0}, 0, 1, color[e->type]);
            if (g->tick == e->death) {
                lc_burst(s, LC_BLOOD, e->pos.x, 1, e->pos.z, 0xa12816, e->death + i);
            }
            continue;
        }
        float fall = e->death ? lc_smooth((g->tick - e->death) / 25.f) : 0;
        if (!lc_extra(s, CROWD, lc_xyz(e->pos, 0), yaw, .92f,
                      e->death   ? "down"
                      : e->speed ? "march"
                                 : "standing",
                      e->death ? fall * .998f : now + i * .13f)) {
            continue;
        }
        if (e->death) {
            if (g->tick == e->death) {
                lc_burst(s, LC_BLOOD, e->pos.x, 1, e->pos.z, 0xa12816, e->death + i);
            }
            continue;
        }
        lc_repeat(s, caps + e->type, "steel", lc_xyz(e->pos, 1.43f), yaw, 0, 1, color[e->type]);
        int gun = e->type == CHARGER ? BAYONET : e->type == BOMBER ? SHOTGUN : e->smg ? SMG : RIFLE;
        lc_repeat(s, weapons + gun, model[gun], to_world(e->pos, yaw, .19f, 1.12f, .27f), yaw, 0, .96f,
                  0xffffff);
        if (e->flash > 0 && g->tick - e->flash < 4) {
            LcVec tip = to_world(e->pos, yaw, .15f, 1.12f, 1.18f);
            lc_box(s, tip.x, tip.y, tip.z, .24f, .23f, .24f, GOLD);
        }
    }
}
static void ordnance(const Battle *g, LcScene *s) {
    LcPropGroup bullet = {0}, canister = {0}, zone[3] = {0};
    for (int i = 0; i < g->blasts; i++) {
        const Blast *b = g->blast + i;
        int type = b->shell ? 2 : b->owner < 0 ? 1 : 0;
        float radius = type == 2 ? 2.6f : type == 1 ? 2.4f : 4;
        lc_repeat(s, zone + type, "ring", lc_xyz(b->at, .055f), 0, 0, radius, type ? DANGER : 0x83b547);
        if (!b->shell) {
            float k = lc_clamp(((type ? 156 : 144) - b->time) / 54.f, 0, 1);
            LcVec at = lc_vlerp(lc_xyz(b->start, 1.25f), lc_xyz(b->at, .19f), k);
            at.y += 3.6f * sinf(k * LC_PI);
            lc_repeat(s, &canister, "grenade_a", at, k * LC_PI, 0, 1.66f, 0xffffff);
        }
        if (b->time < 42 && b->time % 12 < 7) {
            lc_box(s, b->at.x, .2f, b->at.z, .3f, .38f, .3f, 0xffd685);
        }
    }
    for (int i = 0; i < g->drops; i++) {
        const Supply *c = g->crate + i;
        if (c->time > 270) {
            continue;
        }
        float h = fmaxf(0, c->time / 270.f) * 14;
        lc_prop(s, "crate", c->at.x, h, c->at.z, 0, 1, 0xffffff);
        lc_prop(s, "ring", c->at.x, .041f, c->at.z, 0, 1.6f, GOLD);
        if (c->time > 0) {
            lc_prop(s, "chute", c->at.x, h + 3, c->at.z, 0, 1, 0xffffff);
            for (int n = 0; n < 4; n++) {
                float x = n & 1 ? 1 : -1, z = n & 2 ? 1 : -1;
                lc_segment(s, (LcVec){c->at.x + .5f * x, h + .72f, c->at.z + .5f * z},
                           (LcVec){c->at.x + .84f * x, h + 2.93f, c->at.z + .84f * z}, .033f, PAPER);
            }
        } else {
            lc_box(s, c->at.x, 1.9f, c->at.z, .095f, 3, .095f, GOLD);
            lc_motes(s, lc_xyz(c->at, 1.15f), (LcVec){.66f, .33f, .66f}, g->tick + i, GOLD, .092f, .92f);
        }
    }
    for (int i = 0; i < 24; i++) {
        Smoke sm = g->smoke[i];
        int age = g->tick - sm.time;
        if (sm.time && age >= 0 && age < 100) {
            float life = 1 - age * .01f;
            LcVec at = lc_xyz(sm.at, .74f + age * .019f);
            lc_volume(s, (LcVolume){LC_PLUME, at, {1.6f, 1.95f, 1.6f}, 0x4c4339, life * .91f, .024f});
            if (age < 17) {
                lc_beacon(s, at, 0xff8329, 2.1f, (17 - age) * .12f);
            }
        }
        if (sm.time && age >= 0 && age < 54 && age % 8 == 0) {
            lc_burst(s, age ? LC_SMOKE : LC_BLAST, sm.at.x, .52f, sm.at.z, age ? 0x6d6557 : 0xff9913,
                     sm.time + i);
        }
    }
    for (int i = 0; i < g->shots; i++) {
        const Bullet *b = g->bullet + i;
        if (lc_dist(g->focus, b->pos) > 34) {
            continue;
        }
        if (b->owner >= 0) {
            lc_segment(s, lc_xyz(lc_sub(b->pos, b->delta), 1), lc_xyz(b->pos, 1), .085f, 0xffeb89);
        } else if (!lc_repeat(s, &bullet, "shot", lc_xyz(b->pos, 1), 0, 0, .41f, 0xff2019)) {
            lc_box(s, b->pos.x, 1, b->pos.z, .36f, .36f, .36f, DANGER);
        }
    }
}
static void battlefield(const Battle *g, const LcRound *r, LcScene *s, float ceremony) {
    bool salute = ceremony >= 0;
    float now = salute ? ceremony : g->tick * dt, raise = salute ? lc_smooth(ceremony / 5.5f) : -1;
    ground(g, s, now, raise);
    soldiers(g, r, s, now, salute);
    lc_heading(s, "Frontline Arcade");
    if (!salute) {
        attackers(g, s, now);
        ordnance(g, s);
        LcVec focus = lc_xyz(g->focus, 0);
        lc_look_at(s, lc_vadd(focus, eye_offset(g)), focus, fov(g));
        return;
    }
    float a = (200 + ceremony * 9) * LC_PI / 180, h = 1.8f + 3.95f * raise;
    float blend = lc_smooth((ceremony - 5.8f) / 1.2f);
    LcVec cam = lc_xyz(wheel(-a + LC_PI, 13), 2.2f + h * .35f);
    LcVec focus = lc_xyz(g->focus, 0);
    LcVec eye = lc_vlerp(cam, lc_vadd(focus, eye_offset(g)), blend);
    lc_look_at(s, eye, lc_vlerp((LcVec){0, .85f * h, 0}, focus, blend), (38 + 8 * blend) * LC_PI / 180);
}
static LcPregameTiming timing(const LcPregameContext *c) {
    (void)c;
    return lc_pregame_timing(7, 0);
}
static void intro(const void *data, const LcPregameContext *c, const LcPresentationTime *time, LcScene *s,
                  LcPresentationOverlay *o) {
    (void)data;
    (void)o;
    Battle g;
    LcRound r = lc_pregame_round(c);
    initialize(&g, &r, NULL);
    battlefield(&g, &r, s, c->reduced_motion ? 5.6f : time->elapsed);
}
