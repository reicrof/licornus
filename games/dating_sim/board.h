static void portrait(LcCanvas *c, unsigned variant, const char *phase, float x, float y, float width,
                     float height) {
    char image[32];
    snprintf(image, sizeof image, "girl%u_%s", variant + 1, phase);
    lc_panel(c, x, y, width, height, 0, 0x310b1f, 255);
    lc_image(c, image, x, y, width, height, 255);
}
static void notebook(LcCanvas *c, unsigned bits, bool liked) {
    static const char *const names[] = {"Imaginus", "Movies", "Sherbrooke", "Music",
                                        "Food",     "Sports", "Gaming",     "Sex"};
    char list[120] = "";
    for (int k = 0; k < 8; ++k) {
        if (bits & (1u << k)) {
            size_t used = strlen(list);
            snprintf(list + used, sizeof list - used, "%s%s", used ? ", " : "", names[k]);
        }
    }
    float y = liked ? 428 : 454;
    lc_text(c, 574, y, 92, 17, liked ? 0x8ee8bb : 0xff889a, "%s", liked ? "Likes" : "Dislikes");
    lc_text(c, 675, y, 540, 17, 0xffe6ef, "%s", bits ? list : "?");
}
static void date_board(const Date *d, const LcRound *r, LcCanvas *c) {
    const Suitor *s = d->seat;
    bool out = s->interest <= -50, lock = s->lock > r->time;
    const Prompt *p = prompts + s->deck[s->serial % QUESTIONS];
    float shake = lock ? 5 * sinf(44 * r->time) * (s->lock - r->time) : 0;
    portrait(c, d->variant,
             out || lock || s->interest < 0 ? "upset"
             : s->interest <= 50            ? "clothed"
                                            : "underwear",
             13 + shake, 75, 391, 586);
    if (s->reaction > r->time && !lock) {
        for (int n = 0; n < 3; ++n) {
            float x = 133 + n * 71, y = 96 + 52 * (s->reaction - r->time) + n % 2 * 17;
            lc_line(c, x - 11, y, x, y + 12, 14, 0xff328c, 245);
            lc_line(c, x + 11, y, x, y + 12, 14, 0xff328c, 245);
        }
    }
    lc_text(c, 435, 39, 510, 28, 0xff8cc2, "A DATE WITH HER");
    lc_text(c, 1002, 45, 90, 19, 0xffdbee, "%.0f s", ceilf(90 - r->time));
    lc_text(c, 435, 84, 795, 18, 0xe8dbe3, "%s",
            out    ? "You are eliminated. Watch the other dates unfold."
            : lock ? "She didn't like that."
                   : "Choose an answer. Correct answers advance immediately.");
    lc_text(c, 435, 174, 801, 25, 0xfff5fb, "%s", out ? "Wait for the final race" : p->question);
    if (lock && !out) {
        lc_panel(c, 435, 225, 800, 42, 1, 0xb81424, 245);
        lc_text(c, 754, 228, 215, 27, 0xffffff, "LOCKED   %.0f", ceilf(s->lock - r->time));
    }
    if (!out) {
        for (int j = 0; j < 4; ++j) {
            float x = 435 + 405 * (j % 2), y = 277 + 69 * (j / 2);
            bool over = !lock && hover(r->pointer) == j;
            lc_panel(c, x, y, 395, 59, 4, over ? 0xffc4de : 0x84747c, 255);
            lc_panel(c, x + 1, y + 1, 393, 57, 3,
                     lock && s->lastButton == j ? 0xc61e29
                     : over                     ? 0x755266
                                                : 0x4e444c,
                     255);
            lc_text(c, x + 12, y + 18, 16, 16, 0xffb2d1, "%d", j + 1);
            lc_text(c, x + 39, y + 17, 344, 18, 0xfff9fd, "%s", p->answers[topic(s, j)]);
        }
    }
    lc_panel(c, 435, 418, 800, 68, 2, 0x331c2b, 240);
    lc_text(c, 450, 438, 110, 17, 0xff8cc2, "NOTEBOOK");
    notebook(c, s->known & d->likes, true);
    notebook(c, s->known & ~d->likes, false);
    int cols = r->count > 5 ? 2 : 1;
    float stride = 810.f / cols, spacing = r->count > 8 ? 32 : 39;
    for (unsigned i = 0; i < r->count; ++i) {
        const Suitor *v = &d->seat[i];
        float x = 435 + (i % cols) * stride, y = 506 + (i / cols) * spacing;
        lc_name(c, x, y, 122, 17, r->color[i], i);
        lc_text(c, x + 129, y, 94, 16, 0xf7d9e7, "%d%s", v->interest, v->interest <= -50 ? " OUT" : "");
        lc_panel(c, x + 207, y + 6, stride - 224, 10, 3, 0x492738, 255);
        lc_panel(c, x + 207, y + 6, (stride - 224) * (v->interest + 50) / 150.f, 10, 3,
                 i ? r->color[i] : 0xff598e, 255);
    }
}
static void final_race(const Date *d, const LcRound *r, LcCanvas *c) {
    float t = d->finisher < 0 ? r->time : d->photoTime;
    float photo = lc_clamp((r->time - t) / 2.25f, 0, 1);
    photo = photo * photo * (3 - 2 * photo);
    float lead = 0;
    for (unsigned i = 0; i < r->count; i++) {
        lead = fmaxf(lead, d->seat[i].x / finish);
    }
    float pulse = lead * lead * (1 - photo);
    float x = 60 + sinf(37 * r->time) * pulse * 3, y = 122 + sinf(29 * r->time) * pulse * 2, w = 764,
          h = 558;
    portrait(c, d->variant, "nude", 840, 48, 426, 639);
    lc_text(c, 43, 27, 750, 29 + pulse * sinf(10 * r->time), 0xff9cc6, "%s",
            d->finisher >= 0 ? "PHOTO FINISH!"
            : lead > .72f    ? "FINAL PUSH - KEEP GOING!"
                             : "FINAL RACE - SWIM FOR IT!");
    lc_text(c, 43, 80, 771, 18, 0xf6dee9,
            "WASD / arrows to swim     Hold Space to boost     Release to recover stamina");
    lc_panel(c, x - 38, y, w + 48, h, 0, 0x231326, 245);
    for (int k = 0; k < GATES; ++k) {
        float gx = x + gate(k) * w / finish, gw = w * .035f / finish, center = opening(d, k, t);
        for (int side = 0; side < 2; side++) {
            float gy = side ? y + h * (center + .09f) : y,
                  gh = h * (side ? 1 - center - .09f : center - .09f);
            lc_panel(c, gx, gy, gw, gh, 11, 0x932845, 255);
            lc_panel(c, gx + 3, gy + 3, gw - 7, gh - 6, 7, 0xe25574, 255);
            for (float off = 11; off < gh - 9; off += 24) {
                lc_panel(c, gx + 6, gy + off, 5 + 2 * sinf(off + 2 * t), 7, 3, 0xffb6ba, 155);
            }
        }
    }
    LcLabels labels = {0};
    for (unsigned j = 0; j < r->count; ++j) {
        unsigned i = j;
        const Suitor *v = &d->seat[i];
        float px = x + v->x * w / finish, py = y + v->y * h;
        if ((int)i == d->finisher) {
            const float u[] = {.44819f, .55699f, .52073f, .51036f},
                        vpos[] = {.7772f, .83161f, .74611f, .53368f};
            px += (840 + 426 * u[d->variant] - px) * photo;
            py += (48 + 639 * vpos[d->variant] - py) * photo;
        }
        uint32_t color = r->color[i];
        float prev = py;
        for (int k = 0; k < 7; ++k) {
            float next = py + (k + 1) * 1.2f * sinf(t * 10 - k * .95f + i);
            lc_line(c, px - 9 - 6 * k, prev, px - 15 - 6 * k, next, 5 - .48f * k, color, 225);
            prev = next;
        }
        lc_panel(c, px - 12, py - 8, 24, 17, 8, color, 255);
        lc_panel(c, px + 1, py - 5, 6, 4, 2, 0xffffff, 216);
        float lx = fmaxf(22, px - 32);
        if (!lc_reserve_label(&labels, lx, py - 35, 66, 23)) {
            continue;
        }
        lc_panel(c, lx, py - 35, 66, 23, 4, 0x100711, 212);
        lc_name(c, lx + 3, py - 34, 60, 13, 0xfff9fd, i);
        lc_panel(c, lx + 3, py - 17, 60 * v->stamina, 4, 1, 0x66efd1, 255);
        if (!i) {
            lc_text(c, px - 18, py + 12, 44, 15, 0x99e8ff, "YOU");
        }
    }
    lc_panel(c, 0, 0, 1280, 720, 0, 0xff094c, (int)(pulse * (10 + 4 * sinf(t * 12))));
}
static void draw(const void *state, const LcRound *r, LcScene *s) {
    const Date *d = state;
    lc_camera(s, 0, 6, 0, 0, -LC_PI * .5f, .8f);
    s->boardView = s->blackStage = s->minimalHud = true;
    lc_heading(s, "%s",
               d->racing ? "Swim with WASD. Space boosts." : "Choose an answer with 1-4 or click.");
    lc_panel(&s->canvas, 0, 0, 1280, 720, 0, 0x150610, 255);
    if (d->racing) {
        final_race(d, r, &s->canvas);
    } else {
        date_board(d, r, &s->canvas);
    }
}
