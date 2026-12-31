#pragma once
enum { WHITE = 0xffffff, CREAM = 0xfff5de, NAVY = 0x0e1a2e, MINT = 0x66efb1, YELLOW = 0xffcd5e };
static void sprite(LcSprites *out, int key, float x, float y, float w, float h, unsigned color, int alpha) {
    int width = key < 100 || key == 110 || key == 122 ? 24 : key >= 124 ? 32 : 16;
    int height = key >= 124 ? 24 : width;
    int u = key % 16 * 32 + 16 - width / 2, v = key / 16 * 32 + 16 - height / 2;
    lc_sprite(out, u, v, width, height, x, y, w, h, color, alpha);
}
static void rect(LcSprites *out, float x, float y, float w, float h, unsigned color, int alpha) {
    lc_sprite(out, 8, 264, 8, 8, x, y, w, h, color, alpha);
}
static void world(const View *v, LcSprites *out, int key, float x, float y, float w, float h,
                  unsigned color, int alpha) {
    float k = pixels(v);
    float left = 640 + (x - w * .5f - v->x) * k, top = 360 + (v->y - y - h) * k;
    float right = roundf(left + w * k), bottom = roundf(top + h * k);
    if (key == 128) {
        rect(out, roundf(left), roundf(top), fmaxf(1, right - roundf(left)), bottom - roundf(top), color,
             alpha);
    } else {
        sprite(out, key, roundf(left), roundf(top), right - roundf(left), bottom - roundf(top), color,
               alpha);
    }
}
static void scenery(const Siege *g, LcSprites *out) {
    const View *v = &g->view;
    if (g->stage == 0) {
        for (int x = 0; x < g->width + 8; x += 14) {
            world(v, out, 124, x + 3, 1.5f, 11, 5 + x % 3, WHITE, 255);
            world(v, out, 125, x + 7, 11 + x % 4, 3.5f, 1.8f, WHITE, 255);
            world(v, out, 126, x + 10, 2, 3.7f, 1.3f, WHITE, 255);
        }
        world(v, out, 127, g->flag.x + 2.3f, 2, 5, 5, WHITE, 255);
    } else {
        for (int x = 5; x < g->width; x += 9) {
            world(v, out, 128, x, 2, 2, 14, 0x172440, 255);
            // Pixel-aligned sconces and embers live behind the platform tiles.
            int y = 6 + x % 4;
            float phase = ((g->tick + 7 * x) % 48) / 48.f;
            float heat = .5f + .5f * sinf(.38f * g->tick + x);
            world(v, out, 128, x, y - 1.3f, 3, 3, 0xff682d, 15 + 6 * heat);
            world(v, out, 128, x, y - .63f, 1.6f, 1.6f, 0xff9221, 31 + 8 * heat);
            world(v, out, 128, x, y - .5f, .24f, .55f, 0x9c573a, 255);
            world(v, out, 128, x, y, .47f, .48f + .23f * heat, 0xff722e, 242);
            world(v, out, 128, x, y, .24f, .35f + .13f * heat, 0xffdf57, 255);
            world(v, out, 128, x + .26f * sinf(phase * 5), y + .9f + phase, .12f, .13f, 0xffd255,
                  248 * (1 - phase));
            world(v, out, 4 * STAR, x + 3, 5 + x % 6, .2f, .25f, 0x5280ad, 115);
        }
    }
    world(v, out, 128, g->flag.x, 2, .14f, 9, CREAM, 255);
    world(v, out, 128, g->flag.x - .8f, 9, 1.5f, .9f, MINT, 255);
    world(v, out, 128, 11.95f, 2, .06f, 1.5f, 0x80ffcc, 128);
    float half = 640 / pixels(v);
    int left = fmaxf(0, floorf(v->x - half)), right = fminf(g->width, ceilf(v->x + half));
    for (int x = left; x < right; x++) {
        for (int y = 0; y < HEIGHT; y++) {
            int t = tile(g, x, y);
            if (t != EMPTY && t != HIDDEN) {
                world(v, out, 100 + 12 * g->stage + t, x + .5f, y, 1, 1, WHITE, 255);
            }
        }
    }
}
static unsigned rainbow(int t) {
    unsigned c = 0;
    for (int i = 0; i < 3; i++) {
        float phase = fabsf((t + 10 * i) % 30 - 15.f) / 5.f;
        c = (c << 8) | (unsigned)(255 * (.55f + .45f * lc_clamp(phase - 1, 0, 1)));
    }
    return c;
}
static void bodies(const Siege *g, const LcRound *r, LcScene *s) {
    LcSprites *out = &s->sprites;
    const View *v = &g->view;
    float k = pixels(v);
    LcLabels labels = {0};
    for (int j = 0; j < g->count; j++) {
        const Actor *a = g->actors + j;
        Point b = body(a);
        if (a->kind == PLANT && !a->phase) {
            b.y = .7f;
        }
        int key = a->kind * 4 + (a->face < 0 ? 2 : 0) + (fabsf(a->v.x) > .1f ? g->tick * 9 / 60 % 2 : 0);
        int alpha = a->active > g->tick ? 87 : a->safe > g->tick && !(g->tick / 5 % 2) ? 128 : 255;
        unsigned tint = a->star > g->tick ? rainbow(g->tick) : a->power == 2 ? 0xffd1b8 : CREAM;
        if (a->kind == COIN && (g->tick + 7 * j) % 60 < 14) {
            world(v, out, 128, a->p.x + .27f, a->p.y + b.y - .06f, .49f, .11f, WHITE, alpha);
            world(v, out, 128, a->p.x + .27f, a->p.y + b.y - .27f, .11f, .56f, WHITE, alpha);
        }
        world(v, out, key, a->p.x, a->p.y, b.x, b.y, tint, alpha);
        for (int i = 0; i < flames(a->kind); i++) {
            Point p = firebar(a, g->tick, i);
            world(v, out, 4 * FLAME, p.x, p.y - .25f, .5f, .5f, WHITE, alpha);
        }
        if (a->kind >= MUSHROOM || a->owner < 0) {
            continue;
        }
        unsigned color = r->color[a->owner];
        world(v, out, 128, a->p.x, a->p.y - .12f, .6f, .1f, color, 255);
        float x = 640 + (a->p.x - v->x) * k, y = 360 + (v->y - a->p.y - b.y - .2f) * k;
        if (x < 10 || x > 1270 || y < (overview(g) ? 241 : 135) || y > (overview(g) ? 610 : 681)) {
            continue;
        }
        if (lc_reserve_label(&labels, x - 38, y - 16, 76, 17)) {
            lc_panel(&s->canvas, x - 38, y - 16, 76, 17, 4, NAVY, 220);
            lc_name(&s->canvas, x - 33, y - 15, 68, 12, color, a->owner);
        }
    }
}
static void minimap(const Siege *g, LcSprites *out) {
    float sx = 1232.f / g->width, sy = 58.f / (HEIGHT + 4);
    rect(out, 24, 619, 1232, 58, NAVY, 255);
    for (int y = 0; y < HEIGHT; y++) {
        for (int x = 0; x < g->width;) {
            if (!solid(g, x, y)) {
                x++;
                continue;
            }
            int start = x;
            while (x < g->width && solid(g, x, y)) {
                x++;
            }
            rect(out, 24 + start * sx, 677 - (y + 1) * sy, (x - start) * sx, sy, 0x59788f, 255);
        }
    }
    for (int j = 0; j < g->count; j++) {
        const Actor *a = g->actors + j;
        if (a->kind >= FIRE) {
            continue;
        }
        bool h = hero(a->kind);
        float w = h ? 6 : 3;
        rect(out, 24 + a->p.x * sx - w * .5f, 677 - (a->p.y + 1) * sy, w, w, h ? YELLOW : 0xff665e, 255);
    }
    rect(out, 24 + g->flag.x * sx, 621, 2, 54, MINT, 255);
    float half = 640 / pixels(&g->view);
    float left = 24 + fmaxf(0, g->view.x - half) * sx, right = 24 + fminf(g->width, g->view.x + half) * sx;
    rect(out, left, 619, right - left, 1.5f, CREAM, 255);
    rect(out, left, 675.5f, right - left, 1.5f, CREAM, 255);
    rect(out, left, 619, 1.5f, 58, CREAM, 255);
    rect(out, right - 1.5f, 619, 1.5f, 58, CREAM, 255);
}
static void tray(const Siege *g, const LcRound *r, LcScene *s) {
    LcSprites *out = &s->sprites;
    LcCanvas *c = &s->canvas;
    const View *v = &g->view;
    const Player *p = g->player;
    LcPointer mouse = r->pointer;
    int hot = card_at(v, mouse.x * 1280, mouse.y * 720);
    rect(out, 0, 114, 1280, 108, 0x142336, 255);
    lc_text(c, 15, 117, 920, 12, 0xb0c9dd,
            "DEPLOY AN ENEMY      /      Drag a card onto the course or click to select      /      Scroll "
            "here for more");
    lc_text(c, 990, 117, 270, 12, YELLOW, "%s", hot ? cards[hot - GOOMBA].hint : "");
    for (int i = v->tray; i < v->tray + SLOTS; i++) {
        int kind = GOOMBA + i;
        const Card *card = cards + i;
        float x = 12 + STEP * (i - v->tray);
        bool expensive = card->price > p->coins;
        unsigned edge = kind == v->selected ? YELLOW : kind == hot ? MINT : 0x415875;
        rect(out, x, 136, STEP - 6, 72, edge, 255);
        rect(out, x + 2, 138, STEP - 10, 68, 0x213348, 255);
        sprite(out, 4 * kind, x + 45, 140, 30, 30, WHITE, expensive ? 85 : 255);
        lc_text(c, x + 6, 171, 100, 13, expensive ? 0x98acbb : CREAM, "%s", card->name);
        lc_text(c, x + 6, 188, 100, 11, expensive ? 0xf18f7b : YELLOW, "%d %s   /   %s", card->price,
                card->price == 1 ? "coin" : "coins", kind >= SHORT_BAR ? "AI" : "You");
    }
    rect(out, 12, 212, 1254, 3, 0x354960, 255);
    rect(out, 12 + 1254.f * v->tray / CARDS, 212, 1254.f * SLOTS / CARDS, 3, MINT, 255);
    minimap(g, out);
    if (v->selected && mouse.inside && field(mouse.y * 720)) {
        int kind = v->selected;
        Point pos = snap(kind, pointer(v, mouse)), dim = size(kind);
        int reason = allowed(g, 0, kind, pos);
        world(v, out, 4 * kind, pos.x, pos.y, dim.x, dim.y, reason ? 0xff4d47 : 0x99ffbf, 170);
        lc_text(c, 30, 694, 980, 14, reason ? 0xff9380 : MINT, "%s",
                reason ? feedback[reason] : "Release to deploy");
    } else {
        lc_text(c, 30, 694, 1100, 14, CREAM,
                "WHEEL / A D    SCROLL        RIGHT DRAG    PAN        CLICK MINIMAP    NAVIGATE        "
                "ESC    MENU");
    }
}

static void draw(const void *data, const LcRound *r, LcScene *s) {
    const Siege *g = data;
    const Player *p = g->player;
    const Actor *a = p->body ? g->actors + p->body - 1 : NULL;
    s->minimalHud = s->blackStage = s->boardView = true;
    lc_heading(s, "Mushroom Siege");
    lc_camera(s, 0, 1, 3, 0, 0, LC_PI / 3);
    if (!lc_sheet(s, "sheet", g->stage ? 0x0e1329 : 0x7ac4d9)) {
        return;
    }
    scenery(g, &s->sprites);
    bodies(g, r, s);
    LcSprites *out = &s->sprites;
    LcCanvas *c = &s->canvas;
    rect(out, 0, 0, 1280, 114, NAVY, 246);
    rect(out, 0, 684, 1280, 36, NAVY, 247);
    const char *heroes[] = {"MARIO", "LUIGI", "TOAD"};
    bool over = overview(g);
    const char *role = over ? "DEPLOYMENT" : p->hero >= 0 ? heroes[p->hero] : cards[a->kind - GOOMBA].name;
    lc_text(c, 25, 27, 450, 22, r->color[0], "%s   /   %s", p->hero >= 0 ? "HERO" : "ENEMY", role);
    lc_text(c, 25, 62, 520, 13, 0xa8bfcb, "WORLD 1-%d   %s      /      %d %s  +  %d %s", g->stage + 1,
            g->stage ? "UNDERGROUND" : "OVERWORLD", g->heroes, g->heroes > 1 ? "HEROES" : "HERO",
            g->n - g->heroes, g->n - g->heroes != 1 ? "ENEMIES" : "ENEMY");
    int seconds = (LIMIT - g->tick + 59) / 60;
    lc_text(c, 594, 34, 130, 32, CREAM, "%d:%02d", seconds / 60, seconds % 60);
    lc_text(c, 861, 28, 200, 22, YELLOW, "%d COINS", p->coins);
    if (p->hero < 0) {
        lc_text(c, 861, 61, 250, 12, 0xa8bfcb, "+1 every 5s    /    +5 per hero kill");
    }
    if (over) {
        tray(g, r, s);
    } else {
        if (a) {
            const char *ability = hero(a->kind) ? (a->star > g->tick ? "STAR POWER"
                                                   : a->power == 2   ? "FIRE POWER"
                                                   : a->power        ? "SUPER POWER"
                                                                     : "REACH THE FLAG")
                                                : cards[a->kind - GOOMBA].hint;
            lc_panel(c, 22, 630, 278, 38, 6, NAVY, 225);
            lc_text(c, 34, 640, 200, 14, YELLOW, "%s", ability);
            if (a->cool > g->tick) {
                lc_text(c, 244, 640, 48, 14, CREAM, "%.1fs", (a->cool - g->tick) / 60.f);
            }
        }
        lc_text(c, 26, 694, 1200, 14, CREAM, "%s",
                p->hero >= 0
                    ? "A D    MOVE       SPACE / Z    JUMP       SHIFT / X    RUN AND FIRE       S    DUCK"
                    : "A D    MOVE       SPACE    JUMP       CLICK / X    ABILITY       Q    RETURN TO "
                      "OVERVIEW");
    }
    if (g->view.feedback > g->tick) {
        lc_panel(c, 419, 235, 442, 37, 7, NAVY, 230);
        lc_text(c, 437, 243, 410, 16, g->view.message ? 0xff8378 : MINT, "%s", feedback[g->view.message]);
    }
    if (g->team || (p->hero >= 0 && !a)) {
        lc_panel(c, 418, 308, 444, 102, 14, NAVY, 244);
        lc_text(c, 453, 323, 399, 26, YELLOW, "%s",
                g->team == 1 ? "HEROES WIN!"
                : g->team    ? "ENEMY TEAM WINS!"
                             : "TRY AGAIN!");
        if (g->team) {
            lc_text(c, 453, 371, 388, 17, CREAM, "Every winning teammate earns a win");
        } else {
            lc_text(c, 453, 371, 388, 17, CREAM, "Back to the start in %.1fs",
                    (p->respawn - g->tick) / 60.f);
        }
    }
}
