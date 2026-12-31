#pragma once
enum { PAPER = 0xefe3c9, INK = 0x091318, EDGE = 0xa08f74, RED = 0x783126, GOLD = 0xedb578 };
static const char *const art[] = {"peek",    "skip",  "live", "dummy", NULL,
                                  "shuffle", "super", NULL,   "taunt", "ammo"};
static const char *const title[] = {"PEEK",    "SKIP",       "LIVE ROUND", "DUMMY ROUND", "FORCE PULL",
                                    "SHUFFLE", "SUPER PEEK", "REVERSE",    "TAUNT",       "ADD A BULLET"};
static const char *const help[] = {"See the next chamber until the next pull or shuffle.",
                                   "Lose your pot and pass without pulling.",
                                   "Load the first empty chamber with a real bullet.",
                                   "Load a fake. Others see a bullet even with Peek.",
                                   "Make the holder pull. Queue this at any time.",
                                   "Shuffle all unfired chambers. Erase everyone's peeks.",
                                   "See all chambers until a shuffle, insertion or reload.",
                                   "Reverse play. Lose your pot and pass back.",
                                   "Play a voice line and refresh the decision clock.",
                                   "A bullet was loaded. It may be a fake."};
static void paper(LcCanvas *c, float x, float y, float w, float h, unsigned edge, int opacity) {
    lc_panel(c, x, y, w, h, 9, edge, opacity);
    lc_panel(c, x + 2, y + 2, w - 4, h - 4, 7, INK, 255);
}
static void card(LcCanvas *c, int k, float x, float y, float w) {
    float h = 1.5f * w;
    if (art[k]) {
        lc_image(c, art[k], x, y, w, h, 255);
        return;
    }
    if (k == REVERSE) {
        lc_image(c, "skip", x, y, w, h, 255);
        lc_panel(c, x + .06f * w, y + .11f * h, .88f * w, .78f * h, 0, INK, 255);
    } else {
        paper(c, x, y, w, h, PAPER, 255);
    }
    lc_panel(c, x + .45f * w, y + .057f * w, .1f * w, .1f * w, w, RED, 255);
    lc_center(c, x + .08f * w, y + .22f * w, .84f * w, .157f * w, PAPER, "%s", title[k]);
    if (k == FORCE) {
        lc_image(c, "trigger", x + .19f * w, y + .425f * w, w * .62f, w * .62f, 255);
    } else {
        for (int i = 0; i < 2; i++) {
            float yy = y + (.615f + i * .235f) * w, start = x + w * (i ? .19f : .81f),
                  end = x + w * (i ? .81f : .19f);
            lc_line(c, start, yy, end, yy, .065f * w, PAPER, 255);
            for (int j = -1; j <= 1; j += 2) {
                lc_line(c, end, yy, end + (start - end) * .19f, yy + j * .12f * w, .065f * w, PAPER, 255);
            }
        }
    }
    lc_line(c, x + .1f * w, y + 1.105f * w, x + .9f * w, y + 1.105f * w, .01f * w, EDGE, 255);
    lc_center(c, x + .07f * w, y + 1.19f * w, w * .86f, .105f * w, PAPER, "%s",
              k == FORCE ? "MAKE THEM PULL" : "TURN BACK");
}
static void guide(LcCanvas *c) {
    lc_panel(c, 0, 0, 1280, 720, 0, INK, 245);
    lc_center(c, 160, 22, 960, 26, PAPER, "CARD REFERENCE");
    for (int i = 0; i <= TAUNT; i++) {
        float x = 40 + i % 3 * 406, y = 88 + i / 3 * 197;
        card(c, i, x, y, 108);
        lc_text(c, x + 127, y + 41, 254, 20, PAPER, "%s", title[i]);
        lc_text(c, x + 127, y + 84, 255, 15, GOLD, "%s", help[i]);
    }
    lc_center(c, 200, 678, 880, 16, EDGE, "Release H to return to the table. The clock keeps running.");
}
static void offers(const Table *t, const LcRound *r, LcCanvas *c) {
    lc_panel(c, 0, 0, 1280, 720, 0, INK, 89);
    lc_center(c, 340, 62, 600, 32, PAPER, "PICK YOUR OPENING CARD");
    lc_center(c, 340, 111, 600, 17, PAPER, "You already have Skip. Choose one more.");
    for (int i = 0; i < 2; i++) {
        float x = 359 + 294 * i, y = 167;
        bool hot = lc_over(r->pointer, x, y, 268, 414);
        int k = t->p->offer[i];
        paper(c, x, y, 268, 414, hot ? GOLD : EDGE, 255);
        card(c, k, x + 34, y + (hot ? 10 : 18), 200);
        lc_center(c, x + 12, y + 335, 244, 16, PAPER, "%s", help[k]);
        lc_center(c, x + 12, y + 372, 244, 16, GOLD, "%d    /    %s", i + 1, title[k]);
    }
    lc_center(c, 270, 608, 740, 18, PAPER, "First card selected in %.1f s", (TURN - t->tick) / 60.f);
    lc_center(c, 270, 659, 740, 14, GOLD, "HOLD H    /    CARD REFERENCE");
}
static void cylinder(const Table *t, LcCanvas *c) {
    const Player *p = t->p;
    int n = t->capacity;
    float size = n == 6 ? 40 : n == 8 ? 34 : 25;
    float radius = n == 6 ? 44 : n == 8 ? 53 : 51;
    float angle = chamber(t);
    int frame = (int)lroundf(angle * 9) % 9;
    if (frame < 0) {
        frame += 9;
    }
    if (frame) {
        lc_tile(c, n == 6 ? "spin6" : n == 8 ? "spin8" : "spin10", 1074, 143, 166, 166, 3, frame, 255);
    } else {
        lc_image(c, n == 6 ? "cyl6" : n == 8 ? "cyl8" : "cyl10", 1074, 143, 166, 166, 255);
    }
    for (int i = 0; i < t->capacity; i++) {
        unsigned bit = 1u << i;
        float a = 2 * LC_PI * (i - angle) / n;
        float x = 1157 + radius * sinf(a) - size * .5f, y = 226 - radius * cosf(a) - size * .5f;
        bool spent = i < t->used || (t->fatal && i == t->used);
        bool next = i == (t->used + t->fatal) % n, known = t->debug || p->super || (next && p->peek);
        if (next) {
            lc_panel(c, x - 2, y - 2, size + 4, size + 4, size, GOLD, 255);
        }
        const char *image = spent                                      ? "used"
                            : ((t->debug ? t->dummy : p->fakes) & bit) ? "slotbrass"
                            : !known                                   ? "unknown"
                            : (occupied(t) & bit)                      ? "slotlive"
                                                                       : "slotempty";
        lc_image(c, image, x, y, size, size, 255);
    }
    lc_center(c, 1050, 322, 214, 15, PAPER, "%d LEFT    /    %d LOADED", t->capacity - t->used, loaded(t));
    if (t->debug || p->super || p->peek) {
        lc_center(c, 1050, 346, 214, 14, GOLD, "%s",
                  t->debug   ? "DEBUG   /   REVEALED"
                  : p->super ? "SUPER PEEK"
                             : "PEEK");
    }
}
static void roster(const Table *t, LcCanvas *c) {
    paper(c, 19, 125, 190, 86 + 27 * t->n, EDGE, 255);
    lc_text(c, 35, 141, 155, 13, GOLD, "AT THE TABLE");
    for (int i = 0; i < t->n; i++) {
        int j = t->order[i];
        const Player *p = t->p + j;
        float y = 174 + 27 * i;
        if (t->holder == j) {
            lc_panel(c, 28, y - 4, 172, 25, 2, RED, 255);
        }
        unsigned color = p->eliminated ? 0x9b8880 : PAPER;
        if (!j) {
            lc_text(c, 36, y, 100, 14, GOLD, "YOU");
        } else {
            lc_name(c, 36, y, 102, 14, color, j);
        }
        if (p->eliminated) {
            lc_text(c, 155, y, 41, 12, color, "OUT");
        } else {
            lc_text(c, 143, y, 51, 13, color, "%d [%d]", p->bank, p->cards);
        }
    }
    lc_text(c, 33, 176 + 27 * t->n, 158, 12, EDGE, "%s", t->reversed ? "COUNTERCLOCKWISE" : "CLOCKWISE");
}
static void action(LcCanvas *c, const LcRound *r, float x, bool pull, bool enabled) {
    float w = pull ? 117 : 120;
    unsigned color = enabled ? PAPER : 0x817c72;
    paper(c, x, 591, w, 102, enabled && lc_over(r->pointer, x, 591, w, 102) ? GOLD : color, 255);
    if (pull) {
        lc_image(c, "trigger", x + 40, 597, 37, 37, enabled ? 255 : 120);
    } else {
        lc_image(c, "cyl8", x + 42, 597, 37, 37, enabled ? 255 : 120);
    }
    lc_center(c, x + 9, 640, w - 18, 17, color, "%s", pull ? "PULL" : "BANK & PASS");
    lc_center(c, x + 9, 668, w - 18, 11, color, "%s", pull ? "SPACE" : enabled ? "P" : "PULL OR SKIP");
}
static void hand(const Table *t, const LcRound *r, LcCanvas *c) {
    const Player *p = t->p;
    int hot = hover(t, r->pointer);
    for (int i = 0; i < p->cards; i++) {
        if (t->drag == i || (t->drag < 0 && i == hot)) {
            continue;
        }
        float lift = i == p->cards - 1 ? 1 - lc_smooth((t->tick - t->dealt) / 11.f) : 0;
        card(c, p->hand[i], hand_x(p, i), 562 + 158 * lift, 112);
    }
    int queued = 0;
    for (int i = 0; i < t->queued; i++) {
        queued += !t->queue[i];
    }
    if (queued) {
        lc_center(c, 310, 516, 660, 16, GOLD, "FORCE PULL QUEUED   /   %d", queued);
    }
    if (t->drag >= 0) {
        bool ok = drop(r->pointer);
        unsigned color = ok ? GOLD : EDGE;
        lc_panel(c, 340, 158, 600, 330, 8, INK, ok ? 94 : 54);
        lc_line(c, 340, 158, 940, 158, 3, color, 255);
        lc_line(c, 340, 488, 940, 488, 3, color, 255);
        lc_line(c, 340, 158, 340, 488, 3, color, 255);
        lc_line(c, 940, 158, 940, 488, 3, color, 255);
        lc_center(c, 360, 187, 560, 20, PAPER, "%s", ok ? "RELEASE TO PLAY" : "DRAG HERE TO PLAY");
        lc_center(c, 360, 436, 560, 15, EDGE, "Right click to cancel");
        card(c, p->hand[t->drag], r->pointer.x * 1280 - 69, r->pointer.y * 720 - 103, 138);
    } else if (hot >= 0) {
        int k = p->hand[hot];
        card(c, k, hand_x(p, hot) - 18, 496, 148);
        paper(c, 373, 421, 534, 65, EDGE, 255);
        lc_center(c, 387, 431, 506, 16, GOLD, "%s    /    %s", title[k],
                  can_play(t, hot) ? "DRAG TO PLAY" : "WAIT FOR YOUR TURN");
        lc_center(c, 387, 455, 506, 15, PAPER, "%s", help[k]);
    }
}
static void hud(const Table *t, const LcRound *r, LcCanvas *c) {
    if (r->held & REFERENCE) {
        guide(c);
        return;
    }
    if (t->phase == DRAFT) {
        offers(t, r, c);
        return;
    }
    int elapsed = t->tick - t->lastDeath;
    if (elapsed >= 0 && elapsed < 300) {
        unsigned seed = t->lastDeath + 1;
        int opacity = 217 * lc_clamp((300 - elapsed) / 225.f, 0, 1);
        for (int i = 0; i < 5; i++) {
            float x = lc_draw(&seed, 2) ? 865 + lc_draw(&seed, 391) : lc_draw(&seed, 411),
                  y = lc_draw(&seed, 680);
            for (int j = 0; j < 5; j++) {
                float d = 94.f / (1 + j);
                lc_panel(c, x + lc_draw(&seed, 130) - 55, y + lc_draw(&seed, 130) - 55, d, d, d * .5f,
                         0x660910, opacity);
            }
        }
    }
    if (t->phase == FINISH && t->tick - t->start >= 72) {
        paper(c, 419, 47, 442, 90, EDGE, 255);
        lc_center(c, 440, 60, 400, 15, GOLD, "%s",
                  t->alive == 1 ? "LAST SURVIVOR" : "TIME UP    /    HIGHEST BANK");
        lc_center_name(c, 440, 86, 400, 28, PAPER, t->winner);
        return;
    }
    int seconds = (int)lc_clamp((t->end - t->tick + 59) / 60, 0, 300);
    paper(c, 931, 19, 171, 83, EDGE, 255);
    lc_center(c, 937, 30, 159, 16, PAPER, "TIME LEFT");
    lc_center(c, 937, 54, 159, 26, PAPER, "%d:%02d", seconds / 60, seconds % 60);
    if (!t->holder) {
        lc_center(c, 270, 30, 740, 32, PAPER, "You");
    } else {
        lc_center_name(c, 270, 30, 740, 32, PAPER, t->holder);
    }
    lc_center(c, 270, 80, 740, 13, PAPER, "%d STILL BREATHING   /   %d SEATS", t->alive, t->n);
    roster(t, c);
    cylinder(t, c);
    bool ready = t->phase == DECIDE && !t->holder;
    const Player *p = t->p;
    lc_panel(c, 0, 552, 1280, 168, 0, INK, 206);
    float left = t->phase == DECIDE ? (t->until - t->tick) / 60.f : 0;
    lc_text(c, 27, 571, 76, 23, PAPER, "%04.1f", left);
    lc_text(c, 100, 578, 181, 14, PAPER, "%s",
            p->eliminated         ? "SPECTATING"
            : ready               ? "YOUR DECISION"
            : t->phase == MOVE    ? "HANDOFF"
            : t->phase == TENSION ? "PULLING"
                                  : "WATCHING");
    lc_panel(c, 26, 610, 249, 3, 0, EDGE, 255);
    lc_panel(c, 26, 610, 249 * left / 10, 3, 0, PAPER, 255);
    lc_text(c, 27, 636, 258, 13, EDGE, "BANK          AT RISK         STREAK");
    lc_text(c, 27, 661, 65, 20, PAPER, "%d", p->bank);
    lc_text(c, 109, 661, 75, 20, PAPER, "+%d", p->pot);
    lc_text(c, 211, 661, 60, 20, PAPER, "%d", p->streak);
    lc_center(c, 975, 555, 313, 13, GOLD, "HOLD H    /    CARD REFERENCE");
    action(c, r, 1010, true, ready);
    action(c, r, 1139, false, ready && p->streak);
    bool forced = t->phase == TENSION && t->forcedBy >= 0;
    if ((forced || t->revealEnd > t->tick) && t->drag < 0) {
        int who = forced ? t->forcedBy : t->from;
        paper(c, 739, 163, 299, 65, EDGE, 255);
        lc_center_name(c, 750, 171, 277, 18, PAPER, who);
        lc_center(c, 750, 199, 277, 14, GOLD, "%s", forced ? "FORCES A PULL" : title[t->reveal]);
        card(c, forced ? FORCE : t->reveal, 811, 239, 154);
    }
    hand(t, r, c);
}
