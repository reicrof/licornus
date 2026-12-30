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
    float x = liked ? 538 : 896;
    lc_text(c, x, 396, 65, 16, liked ? 0xff86aa : 0xe4afda, "%s", liked ? "Likes" : "Dislikes");
    lc_text(c, x + (liked ? 48 : 71), 396, liked ? 296 : 273, 16, 0xffe6ef, "%s", bits ? list : "?");
}

static void interest_meters(const Date *d, const LcRound *r, LcCanvas *c) {
    // Unity orders by interest, then by stable seat. Split the list only
    // when a single column would push names below the portrait.
    unsigned order[LC_PLAYERS];
    for (unsigned i = 0; i < r->count; i++) {
        unsigned j = i;
        while (j && d->seat[order[j - 1]].interest < d->seat[i].interest) {
            order[j] = order[j - 1];
            --j;
        }
        order[j] = i;
    }
    unsigned rows = r->count <= 6 ? r->count : (r->count + 1) / 2;
    float width = r->count <= 6 ? 846 : 417;
    float spacing = rows <= 4 ? 49 : 216.f / rows;
    for (unsigned n = 0; n < r->count; n++) {
        unsigned i = order[n];
        const Suitor *v = &d->seat[i];
        float x = 414 + (n / rows) * (width + 12), y = 434 + (n % rows) * spacing;
        bool out = v->interest <= -50;
        lc_panel(c, x, y, width, spacing - 4, 0, i ? 0x1a0d1a : 0xcc2b7a, i ? 155 : 123);
        if (!i) {
            lc_text(c, x + 8, y + 2, 47, 16, 0xffffff, "YOU");
        }
        lc_name(c, x + (i ? 8 : 55), y + 2, width - 198, 16, i ? 0xe6d1e6 : 0xffffff, i);
        if (out) {
            lc_text(c, x + width - 191, y + 2, 101, 15, 0xe6d1e6, "Eliminated");
        }
        lc_text(c, x + width - 80, y + 2, 77, 16, 0xffeff8, "%d/100", v->interest);
        float bar = spacing >= 42 ? 10 : 6;
        lc_panel(c, x + 8, y + spacing - bar - 7, width - 16, bar, 0, 0x261426, 255);
        lc_panel(c, x + 8, y + spacing - bar - 7, (width - 16) * (v->interest + 100) / 200.f, bar, 0,
                 out ? 0x808080
                 : i ? 0xa65ebf
                     : 0xff3d94,
                 255);
    }
}
static void date_board(const Date *d, const LcRound *r, LcCanvas *c) {
    const Suitor *s = d->seat;
    bool out = s->interest <= -50, lock = s->lock > r->time;
    const Prompt *p = prompts + s->deck[s->serial % QUESTIONS];
    float shake = lock ? 5 * sinf(44 * r->time) * (s->lock - r->time) : 0;
    bool happy = s->reaction > r->time && !lock;
    unsigned frame = lock ? 0xe53356 : happy ? 0xff89b3 : 0xb16086;
    lc_panel(c, 17 + shake, 92, 376, 561, 3, frame, 210);
    portrait(c, d->variant,
             out || lock || s->interest < 0 ? "upset"
             : s->interest <= 50            ? "clothed"
                                            : "underwear",
             20 + shake, 95, 370, 555);
    if (happy) {
        float t = 1 - (s->reaction - r->time) / .75f;
        for (int i = 0; i < 12; i++) {
            float x = 205 + (74 + 98 * t) * cosf(i * 2.4f), y = 162 + 34 * sinf(i * 2.4f) - 69 * t;
            float h = (3 + i % 4) * sinf(t * LC_PI);
            lc_line(c, x - h, y, x + h, y, 2, 0xffd4e0, 210 * (1 - t));
            lc_line(c, x, y - h, x, y + h, 2, 0xffe5c4, 210 * (1 - t));
        }
        for (int n = 0; n < 3; ++n) {
            float x = 139 + n * 66 + 8 * sinf(n * 3 + t * 5), y = 163 - 58 * t - 13 * (n % 2);
            lc_line(c, x - 9, y, x, y + 11, 19, 0xff338c, 245);
            lc_line(c, x + 9, y, x, y + 11, 19, 0xff338c, 245);
        }
    }
    lc_text(c, 414, 95, 586, 28, 0xff8cc2, "A DATE WITH HER");
    lc_text(c, 1164, 100, 90, 19, 0xffdbee, "%.0f s", ceilf(90 - r->time));
    float delay = ceilf(s->lock - r->time);
    if (lock && !out) {
        lc_text(c, 414, 136, 826, 17, 0xe8dbe3, "She didn't like that. Next question in %.0f seconds.",
                delay);
    } else {
        lc_text(c, 414, 136, 826, 17, 0xe8dbe3, "%s",
                out ? "You are eliminated. Watch the other dates unfold."
                    : "Choose an answer. Correct answers advance immediately.");
    }
    lc_text(c, 414, 174, 846, 25, 0xfff5fb, "%s", out ? "Wait for the final race" : p->question);
    if (lock && !out) {
        lc_panel(c, 414, 211, 846, 38, 1, 0xb81424, 240);
        lc_center(c, 414, 212, 846, 28, 0xffffff, "LOCKED   %.0f", delay);
    }
    if (!out) {
        for (int j = 0; j < 4; j++) {
            LcRect b = choice_rect(j);
            bool over = !lock && hover(r->pointer) == j;
            bool rejected = lock && s->lastButton == j;
            lc_panel(c, b.x, b.y, b.w, b.h, 4, over ? 0xffc4de : 0x8a476e, 255);
            lc_panel(c, b.x + 1, b.y + 1, b.w - 2, b.h - 2, 3,
                     rejected ? 0xc71f29
                     : over   ? 0x89365c
                              : 0x401f34,
                     255);
            lc_center(c, b.x + 9, b.y + 16, b.w - 18, 18, lock && !rejected ? 0xb3a5af : 0xfff9fd, "%s",
                      p->answers[topic(s, j)]);
        }
    }
    lc_panel(c, 414, 388, 846, 34, 0, 0x331c2b, 230);
    lc_text(c, 424, 396, 106, 16, 0xffe6ef, "NOTEBOOK");
    notebook(c, s->known & d->likes, true);
    notebook(c, s->known & ~d->likes, false);
    interest_meters(d, r, c);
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
    if (!d->racing) {
        for (int i = 0; i < 18; i++) {
            float t = fmodf(i * .618f + r->time * .034f, 1);
            float x = 12 + (i * 137) % 1260, y = 697 - t * 660;
            float size = 9 + (i % 4) * 7;
            lc_panel(&s->canvas, x, y, size, size, size * .5f, 0xef6c9d, 23 * sinf(LC_PI * t));
        }
    }
    if (d->racing) {
        final_race(d, r, &s->canvas);
    } else {
        date_board(d, r, &s->canvas);
    }
}
