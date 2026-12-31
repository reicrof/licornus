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
    // Separate the score from the loadout and keep the centre of the field clear.
    lc_panel(c, 22, 20, 242, 84, 5, INK, 224);
    lc_panel(c, 22, 20, 4, 84, 1, GOLD, 255);
    lc_text(c, 40, 31, 98, 13, 0xe5daca, "POINTS");
    lc_text(c, 39, 50, 104, 29, PAPER, "%d", p->points);
    int next = p->streak < 5 ? 5 : p->streak < 10 ? 10 : 20;
    lc_text(c, 148, 31, 104, 14, GOLD, "COMBO  x%d", combo(p->streak));
    gauge(c, 148, 56, 98, (float)p->streak / next, GOLD);
    if (p->streak >= 20) {
        lc_text(c, 148, 70, 98, 13, PAPER, "MAX");
    } else {
        lc_text(c, 148, 70, 98, 13, PAPER, "%d / %d", p->streak, next);
    }
    lc_panel(c, 22, 602, 268, 96, 6, INK, 226);
    for (int k = 0; k < 5; k++) {
        unsigned col = k < p->hp ? p->hp < 3 ? DANGER : 0x99df86 : 0x525548;
        lc_panel(c, 40 + 48 * k, 618, 44, 9, 1, col, 255);
    }
    lc_text(c, 40, 643, 111, 20, PAPER, "%s", names[p->gun]);
    if (p->gun) {
        lc_text(c, 162, 646, 105, 16, GOLD, "x2    %d s", (p->power + 59) / 60);
    } else if (p->reload) {
        lc_text(c, 155, 646, 119, 15, GOLD, "RELOAD  %.1f", p->reload * dt);
    } else {
        for (int k = 0; k < 5; k++) {
            unsigned col = k < p->mag ? GOLD : 0x524e40;
            lc_panel(c, 179 + 19 * k, 642, 10, 17, 5, col, 255);
            lc_panel(c, 179 + 19 * k, 655, 10, 9, 0, col, 255);
            lc_panel(c, 178 + 19 * k, 665, 12, 2, 0, col, 255);
        }
    }
    if (p->reload || p->bolt) {
        gauge(c, 40, 679, 236, p->reload ? 1 - p->reload / (p->clip ? 120.f : 51.f) : 1 - p->bolt / 57.f,
              GOLD);
    }
    lc_panel(c, 977, 612, 280, 86, 6, INK, 226);
    lc_text(c, 996, 625, 157, 15, PAPER, "GRENADES    %d / 2", p->grenades);
    lc_text(c, 1187, 625, 52, 14, GOLD, "G");
    gauge(c, 996, 647, 240, p->grenades == 2 ? 1 : p->regen / 600.f, 0x99df86);
    lc_text(c, 996, 665, 92, 15, PAPER, "DODGE");
    gauge(c, 1075, 672, 97, 1 - p->recover / 120.f, GOLD);
    lc_text(c, 1187, 665, 63, 14, GOLD, "SPACE");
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
