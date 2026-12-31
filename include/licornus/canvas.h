#pragma once
// Fixed-size drawing commands live in the recorded scene. No host handles or
// frame pointers. Coordinates use a 1280 by 720 board, including in practice.
enum {
    LC_INK_RECT,
    LC_INK_LINE,
    LC_INK_TEXT,
    LC_INK_IMAGE,
    LC_INK_NAME,
    LC_INK_CENTER,
    LC_INK_CENTER_NAME
};
typedef struct {
    float x, y, w, h, size;
    uint32_t color;
    uint16_t offset;
    uint8_t kind, alpha;
} LcInk;
typedef struct {
    LcInk ink[256];
    char strings[2048];
    unsigned count, used;
    bool images;
} LcCanvas;

static inline void lc_ink(LcCanvas *c, LcInk ink, const char *text) {
    if (!c || c->count >= sizeof c->ink / sizeof *c->ink) {
        return;
    }
    if (text) {
        size_t n = strlen(text) + 1;
        if (n > sizeof c->strings || c->used > sizeof c->strings - n) {
            return;
        }
        ink.offset = (uint16_t)c->used;
        memcpy(c->strings + c->used, text, n);
        c->used += (unsigned)n;
    }
    if (ink.kind == LC_INK_IMAGE) {
        c->images = true;
    }
    c->ink[c->count++] = ink;
}
// Fade a group after laying out its text, artwork and backing rectangles.
static inline void lc_canvas_fade(LcCanvas *c, unsigned first, float factor) {
    if (!isfinite(factor)) {
        return;
    }
    factor = fmaxf(0, fminf(1, factor));
    for (unsigned i = first; i < c->count; i++) {
        c->ink[i].alpha = (uint8_t)(c->ink[i].alpha * factor + .5f);
    }
}
static inline void lc_panel(LcCanvas *c, float x, float y, float w, float h, float radius, uint32_t rgb,
                            uint8_t opacity) {
    if (w > 0 && h > 0) {
        lc_ink(c, (LcInk){x, y, w, h, radius, rgb, 0, LC_INK_RECT, opacity}, NULL);
    }
}
static inline void lc_line(LcCanvas *c, float x, float y, float x2, float y2, float width, uint32_t rgb,
                           uint8_t opacity) {
    lc_ink(c, (LcInk){x, y, x2, y2, width, rgb, 0, LC_INK_LINE, opacity}, NULL);
}
static inline void lc_text(LcCanvas *c, float x, float y, float width, float size, uint32_t rgb,
                           const char *fmt, ...) {
    char t[192];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(t, sizeof t, fmt, ap);
    va_end(ap);
    lc_ink(c, (LcInk){x, y, width, 0, size, rgb, 0, LC_INK_TEXT, 255}, t);
}
static inline void lc_name(LcCanvas *c, float x, float y, float width, float size, uint32_t rgb,
                           unsigned seat) {
    if (seat < LC_PLAYERS) {
        lc_ink(c, (LcInk){x, y, width, 0, size, rgb, (uint16_t)seat, LC_INK_NAME, 255}, NULL);
    }
}
static inline void lc_center(LcCanvas *c, float x, float y, float width, float size, uint32_t rgb,
                             const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    char text[192];
    vsnprintf(text, sizeof text, fmt, ap);
    va_end(ap);
    lc_ink(c, (LcInk){x, y, width, 0, size, rgb, 0, LC_INK_CENTER, 255}, text);
}
static inline void lc_center_name(LcCanvas *c, float x, float y, float width, float size, uint32_t rgb,
                                  unsigned seat) {
    if (seat < LC_PLAYERS) {
        lc_ink(c, (LcInk){x, y, width, 0, size, rgb, (uint16_t)seat, LC_INK_CENTER_NAME, 255}, NULL);
    }
}
static inline void lc_image(LcCanvas *c, const char *image, float x, float y, float w, float h,
                            uint8_t opacity) {
    if (image && *image) {
        lc_ink(c, (LcInk){x, y, w, h, 0, 0xffffff, 0, LC_INK_IMAGE, opacity}, image);
    }
}
// Address a square atlas cell in row-major order (up to 16 by 16).
static inline void lc_tile(LcCanvas *c, const char *id, float x, float y, float w, float h, unsigned grid,
                           unsigned frame, uint8_t alpha) {
    if (grid > 1 && grid <= 16 && frame < grid * grid && w > 0 && h > 0) {
        lc_ink(c, (LcInk){x, y, w, h, (float)(grid * 256 + frame), 0xffffff, 0, LC_INK_IMAGE, alpha}, id);
    }
}
// Center a tinted sprite on a HUD anchor. Width and height may differ.
static inline void lc_marker(LcCanvas *c, const char *image, float cx, float cy, float w, float h,
                             uint32_t tint, uint8_t alpha) {
    if (image && *image && w > 0 && h > 0 && alpha) {
        lc_ink(c, (LcInk){cx - w / 2, cy - h / 2, w, h, 1, tint, 0, LC_INK_IMAGE, alpha}, image);
    }
}
static inline bool lc_over(LcPointer p, float x, float y, float w, float h) {
    return p.inside && p.x * 1280 >= x && p.x * 1280 < x + w && p.y * 720 >= y && p.y * 720 < y + h;
}

// Reserve label space in priority order, in logical board coordinates.
typedef struct {
    struct {
        float x, y, w, h;
    } box[LC_PLAYERS];
    unsigned count;
} LcLabels;
static inline bool lc_reserve_label(LcLabels *labels, float x, float y, float w, float h) {
    if (labels->count >= LC_PLAYERS) {
        return false;
    }
    for (unsigned k = 0; k < labels->count; k++) {
        if (x < labels->box[k].x + labels->box[k].w + 3 && x + w + 3 > labels->box[k].x &&
            y < labels->box[k].y + labels->box[k].h + 2 && y + h + 2 > labels->box[k].y) {
            return false;
        }
    }
    unsigned i = labels->count++;
    labels->box[i].x = x;
    labels->box[i].y = y;
    labels->box[i].w = w;
    labels->box[i].h = h;
    return true;
}

// A dense line layer below the ordinary canvas. Compact eighth-pixel endpoints
// keep recorded frames independent of the renderer and of transient game memory.
// Request flush ends for segments of a continuous path. RGB occupies the lower 24 bits.
#define LC_FLUSH_ENDS 0x01000000u
enum { LC_STROKES = 1856 };
typedef struct {
    int16_t x, y, u, v;
    uint32_t rgb;
    uint16_t weight;
    uint8_t alpha, glow;
} LcStroke;
typedef struct {
    unsigned count, background;
    LcStroke strokes[LC_STROKES];
} LcPlot;
static inline bool lc_stroke(LcPlot *p, float x, float y, float u, float v, float weight, uint32_t color,
                             uint8_t alpha, uint8_t glow) {
    if (!p || p->count >= LC_STROKES || !isfinite(x + y + u + v + weight) || weight <= 0 || !alpha) {
        return false;
    }
    float edge = weight * .5f + 4;
    if (fmaxf(x, u) < -edge || fminf(x, u) > 1280 + edge || fmaxf(y, v) < -edge ||
        fminf(y, v) > 720 + edge) {
        return false;
    }
    float scale = fmaxf(fabsf(x), fmaxf(fabsf(y), fmaxf(fabsf(u), fabsf(v))));
    if (scale > 4095 || weight > 4095) {
        return false;
    }
    p->strokes[p->count++] =
        (LcStroke){lroundf(x * 8), lroundf(y * 8),       lroundf(u * 8), lroundf(v * 8),
                   color,          lroundf(weight * 16), alpha,          glow};
    return true;
}

// A 512-square sheet in the game artwork atlas. Mutually exclusive with the
// line plot to keep the recorded scene size bounded. Both precede the HUD.
enum { LC_SPRITES = 1472 };
typedef struct {
    int16_t x, y, w, h;
    uint16_t u, v, sw, sh;
    uint32_t rgb; // high byte holds opacity
} LcSprite;
typedef struct {
    unsigned count, background;
    char image[32];
    LcSprite items[LC_SPRITES];
} LcSprites;
_Static_assert(sizeof(LcSprites) <= sizeof(LcPlot), "sprite views fit the recorded plot storage");
static inline bool lc_sprite(LcSprites *s, int u, int v, int sw, int sh, float x, float y, float w, float h,
                             uint32_t color, uint8_t alpha) {
    if (!s || !s->image[0] || s->count >= LC_SPRITES || u < 0 || v < 0 || sw <= 0 || sh <= 0 || sw > 512 ||
        sh > 512 || u > 512 - sw || v > 512 - sh || !isfinite(x + y + w + h) || x >= 1280 || y >= 720 ||
        x + w <= 0 || y + h <= 0 || w < .125f || h < .125f || w > 8191 || h > 8191 || !alpha) {
        return false;
    }
    s->items[s->count++] = (LcSprite){lroundf(x * 4),
                                      lroundf(y * 4),
                                      lroundf(w * 4),
                                      lroundf(h * 4),
                                      u,
                                      v,
                                      sw,
                                      sh,
                                      (color & 0xffffffu) | ((uint32_t)alpha << 24)};
    return true;
}
