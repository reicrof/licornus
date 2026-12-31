static void ellipse(LcScene *s, float x, float y, float z, float w, float h, unsigned color) {
    if (lc_prop(s, "dot", x, y, z, 0, w, color)) {
        s->propHeight[s->props - 1] = h;
    }
}
static void pad(LcScene *s, const Spring *p, float x, float y, float w, float h, float z, unsigned color) {
    if (lc_prop(s, "spring", x, y, z, 0, w, color)) {
        unsigned idx = s->props - 1;
        s->propHeight[idx] = h;
        float *f = s->propWeights[idx];
        f[0] = fmaxf(0, -p->flex.x / w);
        f[1] = fmaxf(0, p->flex.x / w);
        f[2] = fmaxf(0, p->flex.z);
        f[3] = fmaxf(0, -p->flex.z);
    }
}
static void label_player(LcCanvas *c, LcLabels *labels, const LcRound *r, unsigned i, const Jumper *p) {
    if (p->y < -9) {
        return;
    }
    float x = 640 + p->x * 40, y = 360 - p->y * 40;
    for (int k = 0; k < 36; k++) {
        int lane = k % 9;
        float delta = ((lane + 1) / 2) * 116 * (lane % 2 ? -1 : 1);
        float left = lc_clamp(x + delta, 60, 1220) - 54,
              top = lc_clamp(y - 32 - (k / 9) * 28, 56, 660) - 22;
        if (!lc_reserve_label(labels, left, top, 108, 22)) {
            continue;
        }
        if (fabsf(left + 54 - x) > 8) {
            lc_line(c, x, y - 22, left + 54, top + 22, 1, r->color[i], 216);
        }
        lc_panel(c, left, top, 108, 22, 4, 0x281627, 144);
        lc_name(c, left + 5, top + 2, 67, 14, 0xfffffd, i);
        lc_text(c, left + 76, top + 2, 29, 14, p->bubble ? 0x8fcdff : 0xffdc8b, "%d", points(p));
        break;
    }
}
static void draw(const void *data, const LcRound *r, LcScene *s) {
    const Bounce *b = data;
    const Jumper *me = b->seat;
    float cx = r->practice ? me->x : 0, cy = r->practice ? me->y + .6f : 0;
    lc_camera(s, cx, cy, 30, 0, 0, .9f);
    s->orthoHeight = r->practice ? 7 : 18;
    s->boardLight = 1.23f;
    s->boardView = s->minimalHud = s->blackStage = true;
    lc_halo(s, (LcVec){cx - 10, cy + 6, -3}, (LcVec){18, 11, 2}, 0x7d316d, .071f);
    lc_halo(s, (LcVec){cx + 11, cy - 6, -3}, (LcVec){18, 11, 2}, 0x732545, .067f);
    lc_box(s, cx, cy, -5.5f, 150, 90, .1f, 0x180f19);
    lc_prop(s, "backdrop", cx, cy, -5, 0, s->orthoHeight / 18, 0xffffff);
    const unsigned palette[] = {0xffd13f, 0xf5b232, 0xf5d69b, 0xd9b278, 0xa66b3b,
                                0xc78a4d, 0xfae3ab, 0xb89466, 0x61351e};
    for (int k = 0; k < SPRINGS; k++) {
        const Spring *p = b->spring + k;
        float x = p->x - b->distance, y = p->y + p->offset;
        if (fabsf(x - cx) > 19) {
            continue;
        }
        float depth = fmaxf(.25f, (p->depth * 1.2f + p->offset * .35f) * (1 + p->flex.z));
        pad(s, p, x, y, p->width + .12f, depth + .07f, -.2f, 0x301e2b);
        pad(s, p, x, y, p->width, depth, -.1f, palette[p->shade]);
        ellipse(s, x + p->flex.x * .5f, y - depth * .5f, 0, .24f * (1 - p->flex.z), .18f * (1 + p->flex.z),
                0xf73266);
        if (p->heart) {
            lc_halo(s, (LcVec){x + p->hx, p->y + p->hy, .16f}, (LcVec){1.1f, 1.1f, .55f}, 0xff2461,
                    .61f + .2f * sinf(5 * b->time + p->id));
            lc_prop(s, "heart", x + p->hx, p->y + p->hy + .08f * sinf(2 * b->time + p->id), .05f, 0, 1,
                    0xffffff);
        }
    }
    LcXZ bonus;
    if (extra(b, &bonus)) {
        lc_halo(s, (LcVec){bonus.x, bonus.z, .2f}, (LcVec){1.18f, 1.18f, .5f}, 0xff3778, .9f);
        lc_prop(s, "heart", bonus.x, bonus.z, .1f, 0, 1, 0xffffff);
    }
    LcLabels labels = {0};
    for (unsigned j = 0; j < b->count; j++) {
        unsigned i = (j + 1) % b->count;
        const Jumper *p = b->seat + i;
        float z = .15f + .08f * j;
        if (p->vy > 4 && !(r->tick % 2)) {
            lc_emit(s, (LcVec){p->x, p->y - .38f, z}, r->color[i], i + 17 * r->tick,
                    (LcParticles){.count = 2,
                                  .life = .25f,
                                  .radius = .086f,
                                  .endRadius = .012f,
                                  .velocity = {-.72f, -.43f, 0},
                                  .spread = 1.38f,
                                  .gravity = 2,
                                  .opacity = .83f});
        }
        if (p->bubble) {
            lc_prop(s, "bubble", p->x, p->y, z, 0, 1, 0xffffff);
        }
        lc_prop(s, "mask", p->x, p->y, z, 0, 1, 0xffffff);
        lc_prop(s, "body", p->x, p->y, z, 0, 1, r->color[i]);
        if (!i) {
            float px, py;
            if (lc_project(s, (LcVec){p->x, p->y, z}, &px, &py)) {
                float d =
                    (p->bubble ? 2.45f : 1.92f) * (1 + .045f * sinf(5 * r->time)) * 720 / s->orthoHeight;
                lc_marker(&s->canvas, "aura", px, py, d, d, 0xffffff, 244);
            }
        }
    }
    if (!r->practice) {
        for (unsigned i = 0; i < b->count; i++) {
            label_player(&s->canvas, &labels, r, i, b->seat + i);
        }
        lc_text(&s->canvas, 36, 33, 240, 25, 0xfffaff, "%d point%s", points(me),
                points(me) == 1 ? "" : "s");
        lc_text(&s->canvas, 574, 33, 145, 25, 0xfffaff, "%.0f s", ceilf(fmaxf(0, 90 - b->time)));
        if (me->bubble) {
            lc_text(&s->canvas, 393, 643, 513, 21, 0xb9e8ff, "Steer your bubble to another player");
        }
    }
    lc_heading(s, "Bounce with Space    %d points", points(me));
}
