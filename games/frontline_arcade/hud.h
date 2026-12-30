#pragma once
static const char *const names[] = {"RIFLE", "MP18", "SHOTGUN", "LEWIS"};
static void results(const Battle *g, LcCanvas *c) {
    float h = 139 + 41 * g->n, top = (720 - h) / 2;
    lc_panel(c, 241, top, 798, h, 11, INK, 241);
    lc_center(c, 253, top + 19, 774, 31, PAPER, "FINAL SCORES");
    lc_text(c, 286, top + 76, 230, 14, 0xb3b0a2, "SOLDIER");
    lc_text(c, 614, top + 76, 129, 14, 0xb3b0a2, "POINTS");
    lc_text(c, 749, top + 76, 131, 14, 0xb3b0a2, "ELIMINATIONS");
    lc_text(c, 881, top + 76, 136, 14, 0xb3b0a2, "BEST COMBO");
    for (int i = 0; i < g->n; i++) {
        int rank = place(g, i);
        float y = top + 115 + 41 * (rank - 1);
        const Soldier *p = g->p + i;
        unsigned color = i ? PAPER : GOLD;
        if (!i) {
            lc_panel(c, 263, y - 6, 753, 35, 4, GOLD, 28);
        }
        lc_text(c, 282, y, 40, 18, color, "%d", rank);
        lc_name(c, 342, y, 250, 18, color, i);
        lc_text(c, 616, y, 114, 18, color, "%d", p->points);
        lc_text(c, 751, y, 114, 18, color, "%d", p->kills);
        lc_text(c, 882, y, 114, 18, color, "%d", p->best);
    }
}
static void gauge(LcCanvas *c, float x, float y, float w, float k, unsigned color) {
    lc_panel(c, x, y, w, 6, 3, 0x484d43, 255);
    lc_panel(c, x, y, w * lc_clamp(k, 0, 1), 6, 3, color, 255);
}
static void display(const Battle *g, const LcRound *r, LcScene *s) {
    LcCanvas *c = &s->canvas;
    if (g->tick >= LAST && !g->practice) {
        results(g, c);
        return;
    }
    const Soldier *p = g->p;
    bool rush = g->tick >= RUSH && !g->practice;
    if (!g->practice) {
        int left = (LAST - g->tick + 59) / 60;
        lc_panel(c, 545, 16, 190, rush ? 95 : 70, 8, INK, 221);
        lc_center(c, 557, 26, 166, rush ? 42 + 2 * fabsf(sinf(g->tick * .1f)) : 42, rush ? DANGER : PAPER,
                  "%d:%02d", left / 60, left % 60);
        if (rush) {
            lc_center(c, 552, 80, 176, 18, DANGER, "FINAL ASSAULT");
        }
    }
    lc_panel(c, 16, 16, 230, 134, 8, INK, 216);
    lc_text(c, 34, 30, 167, 16, PAPER, "POINTS");
    lc_text(c, 33, 52, 186, 40, GOLD, "%d", p->points);
    int next = p->streak < 5 ? 5 : p->streak < 10 ? 10 : 20;
    lc_text(c, 34, 111, 110, 18, PAPER, "Combo x%d", combo(p->streak));
    if (p->streak >= 20) {
        lc_text(c, 160, 112, 75, 17, GOLD, "MAX");
    } else {
        lc_text(c, 160, 112, 75, 17, GOLD, "%d / %d", p->streak, next);
    }
    lc_panel(c, 16, 479, 253, 178, 8, INK, 222);
    for (int k = 0; k < 5; k++) {
        lc_panel(c, 36 + 45 * k, 496, 38, 14, 3, k < p->hp ? p->hp < 3 ? DANGER : 0x96cb68 : 0x494636, 255);
    }
    if (p->gun) {
        lc_text(c, 35, 524, 219, 21, GOLD, "%s   x2    %d s", names[p->gun], (p->power + 59) / 60);
    } else if (p->reload) {
        lc_text(c, 35, 524, 219, 20, PAPER, "RELOAD     %.1f s", p->reload * dt);
    } else {
        lc_text(c, 35, 524, 219, 21, PAPER, "RIFLE     %d / 5", p->mag);
    }
    if (p->reload || p->bolt) {
        gauge(c, 36, 552, 217, p->reload ? 1 - p->reload / (p->clip ? 120.f : 51.f) : 1 - p->bolt / 57.f,
              GOLD);
    }
    lc_text(c, 35, 568, 140, 16, PAPER, "GRENADES   G");
    for (int j = 0; j < 2; j++) {
        unsigned col = j < p->grenades ? 0x9fb660 : 0x515545;
        lc_panel(c, 199 + j * 31, 566, 17, 21, 7, col, 255);
        lc_panel(c, 204 + j * 31, 562, 11, 5, 1, col, 255);
    }
    gauge(c, 36, 592, 217, p->grenades == 2 ? 1 : p->regen / 600.f, 0xa9b86a);
    lc_text(c, 35, 608, 204, 16, PAPER, "DODGE     SPACE");
    gauge(c, 36, 635, 217, 1 - p->recover / 120.f, GOLD);
    for (int i = 0; i < g->n; i++) {
        float x, y;
        const Soldier *soldier = g->p + i;
        if (!lc_project(s, lc_xyz(soldier->pos, 1.9f), &x, &y)) {
            continue;
        }
        if (g->tick - soldier->award < 58) {
            float rise = (g->tick - soldier->award) * .63f;
            lc_center(c, x - 46, y - 71 - rise, 92, 20, INK, "%+d", soldier->gain);
            lc_center(c, x - 46, y - 73 - rise, 92, 20, soldier->gain > 0 ? GOLD : DANGER, "%+d",
                      soldier->gain);
        }
        if (i && g->n > 1) {
            lc_panel(c, x - 42, y - 30, 84, 20, 4, INK, 167);
            lc_center_name(c, x - 39, y - 28, 78, 13, r->color[i], i);
        }
    }
    if (!p->hp) {
        lc_panel(c, 420, 438, 440, 63, 8, INK, 218);
        lc_center(c, 432, 454, 416, 24, DANGER, "DOWN    /    Back in %.1f s", p->down * dt);
    } else if (!p->swing && melee_target(g, p) >= 0) {
        lc_panel(c, 428, 496, 424, 49, 8, INK, 221);
        lc_center(c, 439, 508, 402, 21, GOLD, "RIGHT CLICK FOR BAYONET");
    }
    if (g->drops && g->crate[0].time > 180) {
        lc_panel(c, 467, 149, 346, 42, 6, INK, 204);
        lc_center(c, 470, 160, 340, 19, GOLD, "SUPPLIES INBOUND");
    }
    if (r->pointer.inside) {
        float x = r->pointer.x * 1280, y = r->pointer.y * 720;
        for (int side = -1; side <= 1; side += 2) {
            lc_line(c, x + side * 5, y, x + side * 15, y, 3, INK, 238);
            lc_line(c, x, y + side * 5, x, y + side * 15, 3, INK, 238);
            lc_line(c, x + side * 5, y, x + side * 15, y, 1.5f, PAPER, 255);
            lc_line(c, x, y + side * 5, x, y + side * 15, 1.5f, PAPER, 255);
        }
    }
}
