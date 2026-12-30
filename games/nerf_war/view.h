#pragma once
static void hud(const Match *g, const LcRound *r, LcCanvas *c) {
    const Player *p = g->player;
    const unsigned card = 0x0c1827, white = 0xffffff, caption = 0xb3cbdd;
    int order[LC_PLAYERS];
    standings(g, order);
    int n = g->n < 3 ? g->n : 3;
    lc_panel(c, 24, 96, 270, 52 + 30 * n, 12, card, 224);
    lc_text(c, 39, 111, 120, 13, caption, "TOP 3");
    for (int j = 0; j < n; j++) {
        int y = 136 + 30 * j, i = order[j];
        lc_panel(c, 39, y, 4, 22, 0, r->color[i], 255);
        lc_text(c, 53, y, 105, 18, white, "%d   %d pts", j + 1, g->player[i].score);
        lc_name(c, 151, y, 130, 18, white, i);
    }
    lc_panel(c, 1106, 96, 150, 108, 12, card, 235);
    lc_panel(c, 1106, 99, 5, 102, 3, r->color[0], 255);
    lc_text(c, 1126, 111, 120, 13, caption, "YOUR SCORE");
    lc_text(c, 1126, 132, 115, 48, white, "%d", p->score);
    bool reloading = p->reload > g->tick, back = p->swap > g->tick, empty = !p->loaded && !p->weapon;
    const char *hint = back || reloading      ? "WASD   WALK     MOUSE   AIM"
                       : p->weapon == GRENADE ? "CLICK   THROW GRENADE"
                       : p->weapon == DOUBLE  ? "CLICK   FIRE BOTH BARRELS"
                       : empty                ? "WALK OVER A DART TO RELOAD"
                                              : "WASD   WALK     CLICK   FIRE";
    char ammo[40];
    if (reloading) {
        snprintf(ammo, sizeof ammo, "RELOADING   %.0f%%", 100 * (1 - (p->reload - g->tick) / 27.f));
    } else {
        snprintf(ammo, sizeof ammo, "%s",
                 back                   ? "SWITCHING TO BLASTER"
                 : p->weapon == GRENADE ? "GRENADE   1 THROW"
                 : p->weapon == DOUBLE  ? "SHOTGUN   1 BLAST"
                 : empty                ? "0 / 1   FIND A DART"
                                        : "1 / 1   READY");
    }
    float w = 42 + strlen(ammo) * 12;
    lc_panel(c, 1256 - w, 565, w, 55, 9, card, 235);
    lc_text(c, 1275 - w, 579, w - 33, 22, back || empty || reloading ? 0xffbe5d : 0x77f0cf, "%s", ammo);
    lc_panel(c, 24, 589, 30 + strlen(hint) * 8, 33, 6, card, 205);
    lc_text(c, 36, 597, 265, 13, white, "%s", hint);
    if (!r->practice) {
        lc_panel(c, 598, 25, 84, 47, 10, card, 224);
        int secs = (END - g->tick + 59) / 60;
        lc_text(c, 613, 35, 66, 22, white, "%d:%02d", secs / 60, secs % 60);
    }
    bool marked = p->marked > g->tick;
    for (int j = 0; j < 2; j++) {
        float dx = marked ? 9 : j ? 0 : 9, dy = marked ? (j ? 9 : -9) : j ? 9 : 0;
        lc_line(c, 640 - dx, 361 - dy, 640 + dx, 361 + dy, 4, 0, 165);
        lc_line(c, 640 - dx, 360 - dy, 640 + dx, 360 + dy, 2.4f, marked ? 0xffd426 : white, 255);
    }
    if (p->tagged > g->tick) {
        for (int j = 0; j < 2; j++) {
            unsigned alpha = (p->tagged - g->tick) * 165 / 13;
            lc_panel(c, 1268 * j, 0, 12, 720, 0, 0xff792e, alpha);
            lc_panel(c, 12, 708 * j, 1256, 12, 0, 0xff792e, alpha);
        }
    }
}
static const char *model(int weapon, bool loaded, bool flash) {
    return weapon == GRENADE  ? "grenade"
           : weapon == DOUBLE ? (flash ? "flash" : "double")
           : loaded           ? "loaded"
                              : "blaster";
}
static void weapon(LcScene *s, const Match *g, int i) {
    const Player *p = g->player + i;
    int remaining = (p->swap ? p->swap : p->reload) - g->tick;
    int visible = p->swap && remaining < 14 ? BLASTER : p->weapon;
    const char *part = model(visible, p->loaded && g->tick >= p->reload, p->swap && remaining >= 20);
    float dip = remaining > 0 ? sinf(LC_PI * remaining / 27) : 0;
    float lower = dip * (p->swap ? .18f : .45f), pitch = -25 * dip * LC_PI / 180,
          roll = -22 * dip * LC_PI / 180;
    if (i) {
        // In third person the animated wrist carries the entire weapon through the dip.
        LcVec grip = {.035f, .105f, visible == DOUBLE ? .166f : .09f};
        if (visible == GRENADE) {
            grip = (LcVec){.035f, .025f, .115f};
        }
        lc_attach(s, i, "RightHand", part, grip, LC_PI, .65f, 0xffffff);
        return;
    }
    // A uniformly scaled camera-space model keeps the same projection and
    // stays inside the collision clearance, including when looking into a wall.
    LcVec dir = lc_aim(s->yaw, s->pitch), right = {cosf(s->yaw), 0, sinf(s->yaw)},
          up = lc_vcross(right, dir);
    float recoil = fmaxf(0, p->recoil - g->tick) * .005f;
    LcVec offset =
        lc_vadd(lc_vmul(dir, .6f - recoil), lc_vadd(lc_vmul(right, .23f), lc_vmul(up, -.24f - lower)));
    const float scale = .30f;
    LcVec at = lc_vadd(s->eye, lc_vmul(offset, scale));
    if (recoil > 0) {
        LcVec muzzle = lc_vadd(at, lc_vmul(dir, .075f));
        lc_beacon(s, muzzle, 0xffb43f, .09f, recoil * 37);
    }
    if (lc_prop(s, part, at.x, at.y, at.z, -s->yaw, .45f * scale, 0xffffff)) {
        lc_prop_angles(s, s->pitch + pitch, roll, true);
    }
}
static void draw(const void *data, const LcRound *r, LcScene *s) {
    const Match *g = data;
    const Player *local = g->player;
    s->minimalHud = true;
    s->blackStage = true;
    lc_sunlight(s, (LcVec){-.73f, -1, -.58f}, (LcVec){1.21f, 1.16f, 1.09f}, (LcVec){.49f, .57f, .72f});
    lc_heading(s, "Nerf War");
    LcCameraProfile camera = lc_camera_profile(LC_FIRST_PERSON);
    camera.height = eyeHeight;
    camera.fov = 80 * LC_PI / 180;
    camera.yaw = local->initial;
    lc_character_view_profile(s, &local->body, 0, r, &camera);
    lc_sky(s, "sky", 1, 0xffffff);
    if (lc_prop(s, "court", 0, 0, 0, 0, 1, 0xffffff)) {
        lc_ground_marks(s, g->tick, &g->prints);
    }
    lc_bloom(s, .17f, 1.25f);
    lc_fog(s, (LcVec){.56f, .71f, .83f}, 12, 40, .21f);
    lc_volume(s, (LcVolume){LC_MIST, {0, 3, 0}, {22, 5, 22}, 0xe1f3ff, .0019f, .0009f});
    for (int i = 0; i < g->n; i++) {
        const Player *p = g->player + i;
        lc_prop(s, "start", p->spawn.x, 0, p->spawn.z, 0, 1, r->color[i]);
        if (i) {
            LcPose pose = {
                .clip = p->body.moving ? "aim_run" : "aim_idle", .phase = r->time, .yaw = p->body.yaw};
            int remaining = (p->swap ? p->swap : p->reload) - g->tick;
            if (remaining > 0) {
                pose.clip = p->swap ? (p->body.moving ? "swap_run" : "swap_idle")
                                    : (p->body.moving ? "reload_run" : "reload_idle");
                pose.phase = (27 - remaining) / 60.f;
            }
            lc_character_pose(&p->body, i, r, s, &pose);
        }
        weapon(s, g, i);
    }
    float time = g->tick / 60.f;
    for (int i = 0; i < g->stock; i++) {
        Pickup power = g->pickup[i];
        lc_beacon(s, lc_xyz(power.at, .65f), 0xffc03b, 1.05f, .86f);
        if (!(g->tick % 4)) {
            lc_motes(s, lc_xyz(power.at, .24f), (LcVec){.46f, .12f, .46f}, g->tick + i, 0xffdb54, .058f,
                     .86f);
        }
        lc_prop(s, "beacon", power.at.x, .09f, power.at.z, 0, 1, 0xffffff);
        lc_prop(s, model(power.weapon, false, false), power.at.x, .89f + .12f * sinf(time * 3), power.at.z,
                -time * 65 * LC_PI / 180, 1, 0xffffff);
    }
    for (int j = 0; j < g->used; j++) {
        const Attack *a = g->attack + j;
        if (!a->fuse) {
            continue;
        }
        int left = a->fuse - g->tick;
        LcVec p = a->at;
        if (left > 0) {
            lc_prop(s, "shell", p.x, p.y, p.z, 0, .5f, 0xffffff);
            float blink = sinf(time * (left < 30 ? 40 : 16));
            if (blink > -.25f) {
                lc_prop(s, "fuse", p.x, p.y + .18f, p.z, 0, .1f + .04f * blink, 0xffffff);
            }
        } else if (left > -15) {
            if (!left) {
                lc_burst(s, LC_SPARK, p.x, p.y, p.z, 0xffc75b, g->tick);
            }
            lc_beacon(s, p, 0xff7a18, 1.75f, (15 + left) * .15f);
            lc_prop(s, "burst", p.x, p.y, p.z, 0, .3f - .1f * left, 0xffffff);
        }
    }
    LcPropGroup darts[2] = {0};
    for (int j = 0; j < g->count; j++) {
        const Dart *d = g->darts + j;
        LcVec p = d->at;
        if (d->spent && d->ready == g->tick + 30) {
            lc_emit(s, p, 0xffb13a, d->id,
                    (LcParticles){.life = .18f,
                                  .radius = .029f,
                                  .count = 6,
                                  .spread = 1.6f,
                                  .gravity = 5,
                                  .opacity = .9f});
        }
        float yaw = d->flying ? atan2f(-d->v.x, -d->v.z) : -(float)d->id * (137.5f * LC_PI / 180);
        float pitch = d->flying ? atan2f(d->v.y, lc_length(lc_xz(d->v))) : 0;
        if (d->spent && d->flying) {
            pitch += d->tumble * lc_clamp((p.y - foam) * 4, 0, 1);
        }
        lc_repeat(s, &darts[d->flying], d->flying ? "dart_flying" : "dart", p, yaw, pitch, 1, 0xffffff);
    }
    hud(g, r, &s->canvas);
}
