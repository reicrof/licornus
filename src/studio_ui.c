#include "studio.h"
#include "catalog_names.h"
#include <ctype.h>
#include <stdarg.h>

// The viewport, both inspectors and the transport share one canvas. Keep
// hit regions in canvas units so a resize cannot separate controls from input.
enum {
    LIB_WIDTH = 258,
    PANEL_WIDTH = 278,
    HEADER = 44,
    TABS = 38,
    STATUS = 25,
    TRANSPORT = 106,
    PANEL = 0x242529,
    BAR = 0x2b2c30,
    INK = 0x191a1d,
    LINE = 0x141518,
    EDGE = 0x3c3d42,
    HOVER = 0x37393e,
    FIELD = 0x1d1e22,
    ACTIVE = 0x44474d,
    TEXT = 0xe7e8eb,
    SUB = 0xb3b6bd,
    FAINT = 0x93979f,
    OFF = 0x737780,
    WARNING = 0xffb683,
    RED = 0xf39288,
    GREEN = 0x9ed78a,
    BLUE = 0x86baff
};
static unsigned accent(const App *a) {
    static const unsigned colors[] = {0x8fbef5, 0xb5d69b, 0xe5b789, 0xf5cd87,
                                      0xb8b9ee, 0x89cadd, 0xe1a9d8, 0xeaa8b3};
    return colors[a->profile.theme];
}
#define COL(rgb) (((unsigned)(rgb) << 8) | 255)

static void box(App *a, float x, float y, float w, float h, float radius, unsigned color) {
    fw_ui_rounded_rect(&a->ui, (fw_ui_rect_t){x, y, w, h}, radius, COL(color));
}
static void fill(App *a, float x, float y, float w, float h, unsigned color) {
    fw_ui_rect(&a->ui, (fw_ui_rect_t){x, y, w, h}, COL(color));
}
static void stroke(App *a, float x, float y, float x2, float y2, float weight, unsigned color) {
    fw_ui_line(&a->ui, x, y, x2, y2, weight, COL(color));
}
static void icon(App *a, int symbol, float x, float y, float size, unsigned color) {
    fw_ui_icon(&a->ui, symbol, x, y, size, COL(color));
}
typedef enum { BODY_TEXT, STRONG, NUMBER, RIGHT_TEXT, CENTER } Style;
// Coordinates are the start of the column and the optical center of the row.
// Clip long names with an ellipsis instead of varying the type size by asset.
static void label(App *a, float x, float cy, float width, Style style, int size, unsigned color,
                  const char *fmt, ...) {
    char buf[320];
    va_list args;
    va_start(args, fmt);
    vsnprintf(buf, sizeof buf, fmt, args);
    va_end(args);
    fw_ui_font_t font = style == NUMBER ? FW_UI_MONO : style == STRONG ? FW_UI_HEADING : FW_UI_BODY;
    if (style == NUMBER || style == RIGHT_TEXT || style == CENTER) {
        float dx = fmaxf(0, width - fw_ui_text_width(font, size, 0, buf));
        dx = floorf(style == CENTER ? .5f * dx : dx);
        x += dx;
        width -= dx;
    }
    fw_ui_label(&a->ui, (fw_ui_rect_t){x, cy - 10, width, 20}, font, size, COL(color), buf);
}
static void readable(char *out, size_t size, const char *name) {
    snprintf(out, size, "%s", name);
    for (int i = 0; out[i]; i++) {
        if (out[i] == '_' || out[i] == '-') {
            out[i] = ' ';
        } else if (!i || out[i - 1] == ' ') {
            out[i] = toupper((unsigned char)out[i]);
        }
    }
}
static void selected_row(App *a, float x, float y, float w, float h) {
    fw_ui_rect(&a->ui, (fw_ui_rect_t){x, y, w, h}, (accent(a) << 8) | 49);
    fill(a, x, y, 2, h, accent(a));
}
static void tab(App *a, int code, int arg, float x, float y, float w, const char *title, bool active) {
    bool hot = ui_region(a, active ? 0 : code, arg, x, y, w, TABS);
    if (hot) {
        fill(a, x, y, w, TABS - 1, HOVER);
    }
    if (active) {
        fill(a, x + 8, y + TABS - 2, w - 16, 2, accent(a));
    }
    label(a, x, y + TABS / 2, w, CENTER, 14, active ? TEXT : !code ? OFF : hot ? TEXT : SUB, "%s", title);
}
// Toolbar actions have no permanent button borders. A latched tool keeps
// its own background so the toggle state remains visible without color.
static void tool(App *a, int code, int arg, float x, float cy, float w, int sym, const char *name,
                 bool on) {
    bool hot = ui_region(a, code, arg, x, cy - 15, w, 30);
    unsigned color = !code ? OFF : on ? accent(a) : hot ? TEXT : SUB;
    if (hot || on) {
        box(a, x, cy - 14, w, 28, 3, hot ? ACTIVE : HOVER);
    }
    float tw = name ? fw_ui_text_width(FW_UI_BODY, 14, 0, name) : 0;
    float at = x + roundf((w - tw - (sym < 0 ? 0 : name ? 22 : 16)) * .5f);
    if (sym >= 0) {
        icon(a, sym, at, cy - 8, 16, color);
    }
    if (name) {
        label(a, at + (sym >= 0 ? 22 : 0), cy, tw + 2, BODY_TEXT, 14, color, "%s", name);
    }
}
static void action(App *a, int code, int arg, float x, float y, float w, int sym, const char *title,
                   bool primary) {
    bool hot = ui_region(a, code, arg, x, y, w, 32);
    unsigned bg = primary && code ? accent(a) : hot ? ACTIVE : HOVER;
    unsigned fg = !code ? FAINT : primary ? INK : TEXT;
    box(a, x, y, w, 32, 3, bg);
    if (hot && primary) {
        fw_ui_rounded_rect(&a->ui, (fw_ui_rect_t){x, y, w, 32}, 3, 0xffffff30);
    }
    float textWidth = fw_ui_text_width(FW_UI_BODY, 14, 0, title);
    float left = x + roundf((w - textWidth - 22) * .5f);
    icon(a, sym, left, y + 8, 16, fg);
    label(a, left + 22, y + 16, textWidth + 2, BODY_TEXT, 14, fg, "%s", title);
}
static void toolbar(App *a) {
    Studio *s = a->studio;
    StudioModel *m = s->models + s->model;
    fw_ui_rect_t view = s->layout.view;
    float left = view.x - LIB_WIDTH, right = view.x + view.w + PANEL_WIDTH, cy = view.y - HEADER / 2;
    fill(a, left, view.y - HEADER, right - left, HEADER, BAR);
    fill(a, left, view.y - 1, right - left, 1, LINE);
    tool(a, ST_BACK, 0, left + 5, cy, 34, FW_UI_ICON_BACK, NULL, false);
    fill(a, left + 44, cy - 10, 1, 20, EDGE);
    label(a, left + 58, cy, 134, STRONG, 17, TEXT, "Model Studio");
    icon(a, FW_UI_ICON_RIGHT, left + 194, cy - 6, 12, FAINT);
    char name[80];
    if (m->kind == ST_PROP || m->expression) {
        readable(name, sizeof name, m->name);
    } else {
        SET(name, "%s", m->name);
    }
    float start = right - 617;
    label(a, left + 217, cy, start - left - 512, BODY_TEXT, 15, SUB, "%s",
          s->finalView ? "Final model" : name);
    Item *play = &a->items[STUDIO_SLOT];
    if (*play->id) {
        tool(a, ST_PLAYGROUND, 0, start - 279, cy, 137, FW_UI_ICON_PLAY, play->title, false);
        fill(a, start - 133, cy - 10, 1, 20, EDGE);
    }
    tool(a, a->avatars ? ST_BONES : 0, 0, start - 122, cy, 84, FW_UI_ICON_ORIGIN, "Bones",
         a->avatars && s->bones);
    tool(a, a->avatars ? ST_COLLISIONS : 0, 0, start - 35, cy, 119, FW_UI_ICON_CUBE, "Colliders",
         a->avatars && s->colliders);
    fill(a, start + 94, cy - 10, 1, 20, EDGE);
    tool(a, a->avatars ? ST_RAGDOLL : 0, 0, start + 104, cy, 116, FW_UI_ICON_PERSON,
         s->dolls.world ? "Reset pose" : "Ragdoll", s->falling || s->rise.active);
    s->layout.toolField = (fw_ui_rect_t){start + 222, cy - 15, 130, 30};
    tool(a, a->avatars ? ST_KICK : 0, 0, start + 222, cy, 99, s->laser ? FW_UI_ICON_FOCUS : FW_UI_ICON_MOVE,
         s->laser ? "Laser" : "Impulse", s->aiming);
    tool(a, a->avatars ? ST_TOOLS : 0, 0, start + 323, cy, 29,
         s->tools.open ? FW_UI_ICON_UP : FW_UI_ICON_DOWN, NULL, s->tools.open);
    tool(a, a->avatars && s->falling && !s->rise.active ? ST_STAND : 0, 0, start + 357, cy, 111,
         FW_UI_ICON_UP, s->rise.active ? "Standing" : "Stand up", s->rise.active);
    fill(a, start + 479, cy - 10, 1, 20, EDGE);
    tool(a, (s->file.existing || s->finalView) && m->kind != ST_PROP ? ST_FINAL : 0, 0, start + 489, cy,
         120, FW_UI_ICON_FILE, s->finalView ? "View source" : "View final", s->finalView);
}

static void scrollbar(App *a, StudioScroll *bar, int code, float x, float y, float height, int first,
                      int total) {
    bar->height = height;
    bar->top = y;
    bar->length = height;
    if (total <= bar->rows) {
        return;
    }
    fw_ui_rect_t thumb = fw_ui_scroll_thumb((fw_ui_rect_t){x - 12, y, 12, height}, first, bar->rows, total);
    bar->length = thumb.h;
    bar->thumb = thumb.y;
    bool hot = ui_region(a, code, 0, x - 12, y, 12, height);
    box(a, x - 8, bar->thumb, 5, bar->length, 2, hot || a->studio->scrollDrag == code ? SUB : 0x575a60);
}
static void section(App *a, float x, float cy, const char *title) {
    label(a, x, cy, 190, STRONG, 13, FAINT, "%s", title);
}
static const char *group(const Studio *s, int i) {
    const StudioModel *m = s->models + i;
    if (m->expression) {
        return "Expressions";
    }
    if (m->field == HAIR) {
        return "Hair";
    }
    if (m->field == HAT) {
        return "Headwear";
    }
    if (m->field == BEARD) {
        return "Beards";
    }
    if (m->field == MOUSTACHE) {
        return "Mustaches";
    }
    if (i < 2) {
        return "Characters";
    }
    return m->outfit >= 0 ? "Outfits" : "Game assets";
}
static void segment(App *a, int code, int arg, int count, float x, float y, float w, const char *title,
                    bool active) {
    fw_ui_rect_t segment = fw_ui_segment((fw_ui_rect_t){x, y, w, 28}, arg, count);
    x = segment.x;
    float cell = segment.w;
    bool hot = ui_region(a, code, arg, x, y, cell, 28);
    if (active || hot) {
        box(a, x + 2, y + 2, cell - 4, 24, 2, active ? ACTIVE : HOVER);
    }
    label(a, x, y + 14, cell, CENTER, 14, !code ? OFF : active || hot ? TEXT : SUB, "%s", title);
}
static void models(App *a) {
    Studio *s = a->studio;
    fw_ui_rect_t view = s->layout.view;
    float x = view.x - LIB_WIDTH, y = view.y, end = view.y + view.h;
    fill(a, x, y, LIB_WIDTH, view.h, PANEL);
    fill(a, view.x - 1, y, 1, view.h, LINE);
    fill(a, x, y + TABS - 1, LIB_WIDTH - 1, 1, INK);
    const char *tabs[] = {"Models", "Parts", "Faces"};
    for (int i = 0; i < 3; i++) {
        bool enabled = library_start(s, i) < library_start(s, i + 1);
        tab(a, enabled ? ST_TAB : 0, i, x + i * 86, y, 86, tabs[i], s->tab == i);
    }
    float top = y + TABS + 5, bottom = end - 50;
    int start = library_start(s, s->tab), last = library_start(s, s->tab + 1);
    StudioScroll *bar = &s->layout.library;
    // Reserve the headings for each tab so the thumb stays the same size as groups scroll by.
    const int headings[] = {3, 4, 1};
    int groups = headings[s->tab];
    bar->rows = (int)lc_clamp((bottom - top - 30 * groups) / 34, 1, 30);
    int first = s->firstModel = lc_clamp(s->firstModel, start, fmaxf(start, last - bar->rows));
    float row = top;
    const char *previous = NULL;
    for (int i = first; i < last && i < first + bar->rows; i++) {
        StudioModel *m = &s->models[i];
        const char *heading = group(s, i);
        if (!previous || strcmp(heading, previous)) {
            section(a, x + 16, row + 16, heading);
            if (!previous && last - start > bar->rows) {
                label(a, x + 140, row + 16, 96, RIGHT_TEXT, 12, FAINT, "%d-%d of %d", first - start + 1,
                      first - start + bar->rows, last - start);
            }
            row += 30;
        }
        previous = heading;
        bool active = i == s->model && !s->finalView;
        bool hot = ui_region(a, ST_MODEL, i, x, row, LIB_WIDTH - 11, 34);
        if (active) {
            selected_row(a, x, row, LIB_WIDTH - 1, 34);
            if (!s->clipFocus || s->editingDecals) {
                fill(a, x + LIB_WIDTH - 5, row + 6, 3, 22, accent(a));
            }
        } else if (hot) {
            fill(a, x, row, LIB_WIDTH - 1, 34, HOVER);
        }
        int sym = m->kind == ST_PROP             ? FW_UI_ICON_CUBE
                  : m->kind == ST_BASE           ? FW_UI_ICON_ORIGIN
                  : (m->field || m->outfit >= 0) ? FW_UI_ICON_LAYERS
                                                 : FW_UI_ICON_PERSON;
        icon(a, sym, x + 19, row + 9, 16, active ? accent(a) : FAINT);
        char title[72];
        if (m->kind == ST_PROP || m->expression) {
            readable(title, sizeof title, m->name);
        } else {
            SET(title, "%s", m->name);
        }
        label(a, x + 45, row + 17, 200, BODY_TEXT, 14, active || hot ? TEXT : 0xd0d2d7, "%s", title);
        row += 34;
    }
    scrollbar(a, bar, ST_SCROLL_MODEL, view.x, top, bottom - top - 3, first - start, last - start);
    fill(a, x, bottom, LIB_WIDTH, 1, EDGE);
    label(a, x + 16, bottom + 25, 65, BODY_TEXT, 14, SUB, "Body");
    bool enabled = s->models[s->model].kind == ST_OUTFIT && !s->finalView;
    box(a, x + 78, bottom + 11, 165, 28, 3, FIELD);
    for (int i = 0; i < 2; i++) {
        segment(a, enabled ? ST_FIT : 0, i, 2, x + 78, bottom + 11, 165, i ? "Female" : "Male",
                enabled && s->fit == i);
    }
}
static void decal_inspector(App *a, float x, float top, float bottom) {
    Studio *s = a->studio;
    bool face = s->layer == DECAL_FACE;
    bool dirty = memcmp(&s->draft, &a->decals, sizeof s->draft) != 0;
    float w = PANEL_WIDTH - 32;
    box(a, x + 16, top + 14, w, 28, 3, FIELD);
    segment(a, ST_LAYER, DECAL_FACE, 2, x + 16, top + 14, w, "Face", face);
    segment(a, ST_LAYER, DECAL_LOGO, 2, x + 16, top + 14, w, "Logo", !face);
    char title[64];
    readable(title, sizeof title, face ? a->avatar[0].faces.id[0] : logo_names[s->logo]);
    tool(a, ST_ART, -1, x + 14, top + 68, 30, FW_UI_ICON_BACK, NULL, false);
    tool(a, ST_ART, 1, x + PANEL_WIDTH - 44, top + 68, 30, FW_UI_ICON_RIGHT, NULL, false);
    label(a, x + 44, top + 68, PANEL_WIDTH - 88, CENTER, 15, TEXT, "%s",
          !face && s->logo == 1 ? "Dragolicornus" : title);
    fill(a, x + 1, top + 93, PANEL_WIDTH - 1, 1, EDGE);
    static const char *names[] = {"X", "Y", "Z", "Width", "Height", "Depth", "Rotation", "Opacity"};
    float row = top + 104;
    for (int j = 0; j < DECAL_FIELDS; j++) {
        if (j == DW || j == ANGLE) {
            fill(a, x + 16, row + 4, w, 1, EDGE);
            row += 15;
        }
        float v = s->draft.layer[s->layer].v[j];
        bool active = s->drag == j + 1;
        bool hot = ui_region(a, ST_DRAG, j, x + 128, row, 108, 36);
        if (j == DX) {
            label(a, x + 16, row + 18, 70, BODY_TEXT, 14, SUB, "Position");
        }
        if (j <= DZ) {
            unsigned axis[] = {RED, GREEN, BLUE};
            label(a, x + 78, row + 18, 14, CENTER, 13, axis[j], "%s", names[j]);
        } else {
            label(a, x + 16, row + 18, 82, BODY_TEXT, 14, SUB, "%s", names[j]);
        }
        box(a, x + 101, row + 4, 161, 28, 3, FIELD);
        tool(a, ST_ADJUST, -(j + 1), x + 101, row + 18, 27, FW_UI_ICON_MINUS, NULL, false);
        tool(a, ST_ADJUST, j + 1, x + 236, row + 18, 26, FW_UI_ICON_PLUS, NULL, false);
        fill(a, x + 128, row + 4, 1, 28, PANEL);
        fill(a, x + 235, row + 4, 1, 28, PANEL);
        if (active || hot) {
            fill(a, x + 129, row + 4, 106, 28, HOVER);
        }
        const char *units = j == ANGLE ? "deg" : j == ALPHA ? "%" : "mm";
        label(a, x + 130, row + 18, 71, NUMBER, 14, hot || active ? accent(a) : TEXT,
              j == ALPHA ? "%.0f" : "%.1f",
              j == ANGLE   ? v
              : j == ALPHA ? 100 * v
                           : 1000 * v);
        label(a, x + 206, row + 18, 29, BODY_TEXT, 12, FAINT, "%s", units);
        row += 36;
    }
    fill(a, x + 1, bottom - 75, PANEL_WIDTH - 1, 1, EDGE);
    label(a, x + 16, bottom - 59, w, BODY_TEXT, 13, dirty ? WARNING : FAINT,
          dirty ? "Unsaved changes" : "Shared placements");
    action(a, ST_RESET, 0, x + 16, bottom - 43, 99, FW_UI_ICON_UNDO, "Reset", false);
    action(a, ST_SAVE, 0, x + 122, bottom - 43, 140, FW_UI_ICON_SAVE, "Save both", true);
}

static void mesh(App *a, const StudioModel *m, float x, float top, float bottom) {
    const char *path = strrchr(m->path, '/');
    char source[64];
    readable(source, sizeof source, m->owner);
    section(a, x + 16, top + 24, "Mesh");
    label(a, x + 16, top + 54, PANEL_WIDTH - 32, BODY_TEXT, 15, TEXT, "%s", path ? path + 1 : m->path);
    label(a, x + 16, top + 76, PANEL_WIDTH - 32, BODY_TEXT, 14, SUB, "%s", source);
    fill(a, x + 16, top + 104, PANEL_WIDTH - 32, 1, EDGE);
    section(a, x + 16, top + 129, "Dimensions");
    fw_vec3_t extent = fw_sub(m->max, m->min);
    float size[] = {extent.x, extent.y, extent.z};
    for (int i = 0; i < 3; i++) {
        label(a, x + 16, top + 160 + i * 28, 90, BODY_TEXT, 14, SUB, "%c", 'X' + i);
        label(a, x + 110, top + 160 + i * 28, PANEL_WIDTH - 126, NUMBER, 14, TEXT, "%.3f m", size[i]);
    }
    fill(a, x + 16, top + 242, PANEL_WIDTH - 32, 1, EDGE);
    section(a, x + 16, top + 268, "Material parts");
    label(a, x + 192, top + 268, 70, NUMBER, 13, FAINT, "%u", m->count);
    for (unsigned i = 0; i < m->count && top + 315 + i * 29 < bottom; i++) {
        icon(a, FW_UI_ICON_CUBE, x + 16, top + 291 + i * 29, 15, FAINT);
        label(a, x + 43, top + 299 + i * 29, PANEL_WIDTH - 59, BODY_TEXT, 14, TEXT, "%s", m->parts[i]);
    }
}
static void motions(App *a) {
    Studio *s = a->studio;
    fw_ui_rect_t view = s->layout.view;
    float x = view.x + view.w, top = view.y + TABS, bottom = view.y + view.h;
    fill(a, x, view.y, PANEL_WIDTH, view.h, PANEL);
    fill(a, x, view.y, 1, view.h, LINE);
    fill(a, x, top - 1, PANEL_WIDTH, 1, INK);
    StudioModel *m = &s->models[s->model];
    if (m->kind == ST_PROP) {
        label(a, x + 16, view.y + 19, PANEL_WIDTH - 32, STRONG, 15, TEXT, "Properties");
        mesh(a, m, x, top, bottom);
        return;
    }
    tab(a, ST_DECALS, 0, x, view.y, PANEL_WIDTH / 2, "Animations", !s->editingDecals);
    tab(a, ST_DECALS, 0, x + PANEL_WIDTH / 2, view.y, PANEL_WIDTH / 2, "Decals", s->editingDecals);
    if (memcmp(&s->draft, &a->decals, sizeof s->draft)) {
        box(a, x + PANEL_WIDTH - 40, view.y + 16, 6, 6, 3, WARNING);
    }
    if (s->editingDecals) {
        decal_inspector(a, x, top, bottom);
        return;
    }
    if (!s->clipCount) {
        label(a, x + 16, top + 40, PANEL_WIDTH - 32, CENTER, 14, SUB, "No animations available");
        return;
    }
    label(a, x + 30, top + 17, 108, STRONG, 13, FAINT, "Clip (%d)", s->clipCount);
    label(a, x + 142, top + 17, 92, STRONG, 13, FAINT, "Source");
    fill(a, x + 1, top + 33, PANEL_WIDTH - 1, 1, EDGE);
    float y = top + 34, foot = bottom - 80;
    StudioScroll *bar = &s->layout.motions;
    bar->rows = (int)lc_clamp((foot - y) / 32, 1, 32);
    int first = s->firstClip = lc_clamp(s->firstClip, 0, fmaxf(0, s->clipCount - bar->rows));
    for (int i = first; i < s->clipCount && i < first + bar->rows; i++) {
        StudioMotion *c = s->clips + i;
        bool present = c->embedded || model_contains(&s->file, c->target);
        bool selected = i == s->clip;
        bool hot = ui_region(a, ST_CLIP, i, x + 1, y, 232, 32);
        if (selected) {
            selected_row(a, x + 1, y, PANEL_WIDTH - 1, 32);
            if (s->clipFocus) {
                fill(a, x + PANEL_WIDTH - 5, y + 5, 3, 22, accent(a));
            }
        } else if (hot) {
            fill(a, x + 1, y, PANEL_WIDTH - 1, 32, HOVER);
        }
        if (selected) {
            icon(a, s->playing ? FW_UI_ICON_PLAY : FW_UI_ICON_PAUSE, x + 9, y + 9, 14, accent(a));
        }
        char title[72], owner[64];
        readable(title, sizeof title, c->name);
        readable(owner, sizeof owner, c->owner);
        label(a, x + 30, y + 16, 108, BODY_TEXT, 14, selected || hot ? TEXT : 0xd0d2d7, "%s", title);
        label(a, x + 142, y + 16, 90, BODY_TEXT, 13, selected ? TEXT : SUB, "%s",
              !strcmp(c->owner, "licornus") ? "Shared" : owner);
        if (present) {
            icon(a, FW_UI_ICON_CHECK, x + 242, y + 8, 16, accent(a));
        } else {
            tool(a, s->file.writable ? ST_MERGE : 0, i, x + 234, y + 16, 31, FW_UI_ICON_PLUS, NULL, false);
        }
        y += 32;
    }
    scrollbar(a, bar, ST_SCROLL_CLIP, x + PANEL_WIDTH, top + 34, foot - top - 36, first, s->clipCount);
    fill(a, x + 1, foot, PANEL_WIDTH - 1, 1, EDGE);
    const char *file = strrchr(s->file.path, '/');
    icon(a, FW_UI_ICON_FILE, x + 16, foot + 10, 15, FAINT);
    label(a, x + 38, foot + 18, 144, BODY_TEXT, 13, SUB, "%s", file ? file + 1 : s->file.path);
    label(a, x + 180, foot + 18, 82, RIGHT_TEXT, 13, FAINT, "%d saved", s->file.count);
    StudioMotion *clip = s->clip >= 0 ? &s->clips[s->clip] : NULL;
    bool embedded = clip && (clip->embedded || model_contains(&s->file, clip->target));
    bool can = clip && !embedded && s->file.writable && s->current.binding.clip;
    action(a, can ? ST_MERGE : 0, s->clip, x + 16, bottom - 44, PANEL_WIDTH - 32,
           embedded ? FW_UI_ICON_CHECK : FW_UI_ICON_SAVE, embedded ? "Already embedded" : "Merge & save",
           can);
}

static void timeline(App *a) {
    Studio *s = a->studio;
    fw_ui_rect_t view = s->layout.view, r = s->layout.ruler;
    float x = view.x - LIB_WIDTH, y = view.y + view.h, right = view.x + view.w + PANEL_WIDTH, cy = y + 20;
    fill(a, x, y, right - x, TRANSPORT, BAR);
    fill(a, x, y, right - x, 1, LINE);
    bool active = s->duration > 0 || s->falling || s->rise.active;
    tool(a, active ? ST_HOME : 0, 0, x + 10, cy, 32, FW_UI_ICON_RELOAD, NULL, false);
    tool(a, active ? ST_STEP : 0, -1, x + 45, cy, 32, FW_UI_ICON_STEP_BACK, NULL, false);
    tool(a, active ? ST_PLAY : 0, 0, x + 80, cy, 36, s->playing ? FW_UI_ICON_PAUSE : FW_UI_ICON_PLAY, NULL,
         s->playing);
    tool(a, active ? ST_STEP : 0, 1, x + 119, cy, 32, FW_UI_ICON_STEP_FORWARD, NULL, false);
    fill(a, x + 160, cy - 9, 1, 18, EDGE);
    tool(a, active && !s->falling ? ST_LOOP : 0, 0, x + 171, cy, 56, -1, "Loop",
         s->loop && active && !s->falling);
    char speed[16];
    SET(speed, "%.2gx", s->speed);
    tool(a, active ? ST_SPEED : 0, 0, x + 230, cy, 61, -1, speed, false);
    fill(a, x + 298, cy - 9, 1, 18, EDGE);
    if (s->clip >= 0) {
        char title[72];
        readable(title, sizeof title, s->clips[s->clip].name);
        label(a, x + 316, cy, 300, STRONG, 14, TEXT, "%s", title);
    }
    if (s->rise.active) {
        label(a, right - 414, cy, 175, RIGHT_TEXT, 14, WARNING, "Standing up  %.3f s", s->rise.elapsed);
    } else if (s->falling) {
        label(a, right - 414, cy, 175, RIGHT_TEXT, 14, WARNING, "Ragdoll  +%.3f s",
              s->simulated * FW_TICK_DT);
    }
    label(a, right - 222, cy, 104, NUMBER, 15, active ? accent(a) : SUB, "%.3f s", s->time);
    label(a, right - 115, cy, 18, CENTER, 14, FAINT, "/");
    label(a, right - 104, cy, 86, NUMBER, 15, SUB, "%.3f s", s->duration);

    fill(a, x, y + 40, right - x, TRANSPORT - 40, FIELD);
    fill(a, x, y + 40, right - x, 1, LINE);
    float track = s->layout.keyY = y + 88;
    fill(a, x, y + 73, right - x, 30, PANEL);
    if (s->duration <= 0) {
        return;
    }
    float play = r.x + r.w * lc_clamp(s->time / s->duration, 0, 1);
    // Pick a natural interval for each duration and available ruler width.
    double step = .001;
    while (step * r.w < 80.0 * s->duration) {
        step *= 10;
    }
    if (step * r.w >= 400.0 * s->duration) {
        step /= 5;
    } else if (step * r.w >= 160.0 * s->duration) {
        step /= 2;
    }
    int ticks = (int)floor(s->duration * 5.0 / step + .0001);
    for (int i = 0; i <= ticks; i++) {
        float time = i * step / 5, at = roundf(r.x + r.w * (time / s->duration));
        bool major = i % 5 == 0;
        fill(a, at, y + (major ? 63 : 68), 1, major ? 10 : 5, major ? FAINT : EDGE);
        if (major) {
            label(a, at - 32, y + 53, 64, CENTER, 12, SUB,
                  step < .01  ? "%.3f"
                  : step < .1 ? "%.2f"
                              : "%.1f",
                  time);
        }
    }
    fill(a, r.x, track, r.w, 1, ACTIVE);
    if (play > r.x) {
        fill(a, r.x, track, play - r.x, 1, accent(a));
    }
    if (s->keys <= STUDIO_KEY_LIMIT) {
        for (unsigned i = 0; i < s->keys; i++) {
            float at = r.x + (s->keys > 1 ? r.w * i / (s->keys - 1) : 0);
            for (int j = -4; j <= 4; j++) {
                fill(a, roundf(at) - 4 + abs(j), track + j, 9 - 2 * abs(j), 1,
                     at <= play ? accent(a) : SUB);
            }
        }
    }
    if (s->falling) {
        float end = fminf(r.x + r.w, play + s->simulated * FW_TICK_DT * r.w / s->duration);
        fill(a, play, track + 9, end - play, 3, WARNING);
        fill(a, end - 1, track + 5, 2, 10, WARNING);
        if (s->simulated) {
            fill(a, end - 1, y + 62, 2, 42, WARNING);
        }
    }
    ui_region(a, ST_SEEK, 0, x, r.y, right - x, r.h);
    fill(a, roundf(play) - 1, y + 62, 2, 43, accent(a));
    for (int i = 0; i < 6; i++) {
        fill(a, roundf(play) - 6 + i, y + 62 + i, 12 - i * 2, 1, accent(a));
    }
}
static void bones(App *a, const fw_view_t *v, float factor) {
    Studio *s = a->studio;
    const fw_rig_t *rig = a->avatar[0].rig;
    if ((!s->bones && !s->aiming) || !rig || !s->pose) {
        return;
    }
    unsigned count = fw_rig_joint_count(rig);
    fw_vec3_t screen[JOINTS];
    bool visible[JOINTS] = {0};
    for (unsigned i = 0; i < count && i < JOINTS; i++) {
        if (s->actor.missing || (s->aiming && s->laser)) {
            int region = avatar_region(rig, i);
            if (region < 0 ? s->laser && !s->bones : (s->actor.missing & (1u << region)) != 0) {
                continue;
            }
        }
        fw_joint_pose_t joint;
        fw_vec3_t p;
        if (!fw_pose_joint_world(s->pose, i, &joint) || !fw_view_project(v, joint.position, &p)) {
            continue;
        }
        p.x = (p.x / a->ui.scale - a->xoff) / factor;
        p.y = (p.y / a->ui.scale - a->yoff) / factor;
        screen[i] = p;
        visible[i] = true;
    }
    for (unsigned i = 0; i < count && i < JOINTS; i++) {
        int parent = fw_rig_parent(rig, i);
        if (parent < 0 || !visible[i] || (s->bones && !visible[parent])) {
            continue;
        }
        fw_vec3_t p = screen[i], q = screen[parent];
        if (!s->bones) {
            const char *name = fw_rig_joint_name(rig, i);
            if (strstr(name, "Arm") || strstr(name, "Leg") || strstr(name, "Head") ||
                strstr(name, "Chest") || strstr(name, "Foot") || strstr(name, "Hand")) {
                box(a, p.x - 4, p.y - 4, 8, 8, 4, INK);
                box(a, p.x - 2.5f, p.y - 2.5f, 5, 5, 2.5f, s->laser ? RED : WARNING);
            }
            continue;
        }
        stroke(a, p.x, p.y, q.x, q.y, 3, INK);
        stroke(a, p.x, p.y, q.x, q.y, 1.55f, accent(a));
        box(a, p.x - 2.3f, p.y - 2.3f, 4.6f, 4.6f, 2.3f, WARNING);
    }
}

// Project the three positive world axes into camera right and up. The end
// points are also targets for repeatable front, top and side inspections.
static void axes(App *a, const fw_view_t *camera) {
    Studio *s = a->studio;
    fw_ui_rect_t view = s->layout.view;
    float x = view.x + view.w - 57, y = view.y + 57;
    float dx[] = {camera->right.x, camera->right.y, camera->right.z};
    float dy[] = {-camera->up.x, -camera->up.y, -camera->up.z};
    unsigned color[] = {RED, GREEN, BLUE};
    float tx[3], ty[3];
    for (int i = 0; i < 3; i++) {
        tx[i] = x + dx[i] * 36;
        ty[i] = y + dy[i] * 36;
        stroke(a, x, y, x - dx[i] * 18, y - dy[i] * 18, 1, FAINT);
    }
    // At a grazing angle two axes can coincide. Separate just their labels
    // so every view remains reachable with the mouse.
    for (int i = 0; i < 3; i++) {
        for (int j = i + 1; j < 3; j++) {
            if (fabsf(tx[i] - tx[j]) < 20 && fabsf(ty[i] - ty[j]) < 20) {
                if (fabsf(dx[i]) > fabsf(dy[i])) {
                    float mid = (ty[i] + ty[j]) / 2;
                    ty[i] = mid - 10;
                    ty[j] = mid + 10;
                } else {
                    float mid = (tx[i] + tx[j]) / 2;
                    tx[i] = mid - 10;
                    tx[j] = mid + 10;
                }
            }
        }
    }
    for (int i = 0; i < 3; i++) {
        stroke(a, x, y, tx[i], ty[i], 1.5f, color[i]);
    }
    for (int i = 0; i < 3; i++) {
        bool hot = ui_region(a, ST_AXIS, i, tx[i] - 10, ty[i] - 10, 20, 20);
        box(a, tx[i] - 8, ty[i] - 8, 16, 16, 8, hot ? TEXT : color[i]);
        label(a, tx[i] - 8, ty[i], 16, CENTER, 11, INK, "%c", 'X' + i);
    }
}

static void status(App *a) {
    Studio *s = a->studio;
    fw_ui_rect_t view = s->layout.view;
    float x = view.x - LIB_WIDTH, right = view.x + view.w + PANEL_WIDTH,
          y = view.y - HEADER + s->layout.canvasHeight - STATUS;
    fill(a, x, y, right - x, STATUS, INK);
    fill(a, x, y, right - x, 1, LINE);
    const char *hint =
        s->editingDecals
            ? "Shift + right drag to place     Right drag to pan     Scroll to zoom"
            : "Left drag to orbit     Right drag to pan     Scroll to zoom     Tab to switch lists";
    char detail[192];
    Hit h = ui_hit(fw_ui_widgets_hit(&a->widgets));
    if (h.code) {
        static const char *const hints[] = {
            [ST_SEEK] = "Drag to scrub     Click a diamond to select a key",
            [ST_COLLISIONS] = "Show physical shapes     Teal: attached     Amber: detached",
            [ST_PLAYGROUND] = "Try your saved character on an open floor with optional bots",
            [ST_BONES] = "B    Show or hide the skeleton",
            [ST_RAGDOLL] = "R    Switch between animation and ragdoll physics",
            [ST_KICK] = "Toggle the selected tool, then click the character",
            [ST_TOOLS] = "Choose Impulse or Laser",
            [ST_PLAY] = "Space    Play or pause",
            [ST_HOME] = "Return to the first key",
            [ST_STEP] = "Shift + Left / Right    Step between keys",
            [ST_LOOP] = "L    Toggle looping",
            [ST_SPEED] = "Change playback speed",
            [ST_BACK] = "Esc    Return to the main menu",
            [ST_DECALS] = "D    Switch between animations and decal placement",
            [ST_RESET] = "Restore the default placement for this layer",
            [ST_SAVE] = "Save face and logo placement for all outfits",
            [ST_DRAG] = "Drag horizontally to adjust     Shift for precision     Scroll for small steps",
        };
        if (h.code == ST_MERGE) {
            SET(detail, "Merge %s into the final GLB and save", s->clips[h.arg].name);
            hint = detail;
        } else if (h.code == ST_CLIP) {
            SET(detail, "%s    /    %s", s->clips[h.arg].owner, s->clips[h.arg].name);
            hint = detail;
        } else if (h.code == ST_AXIS) {
            hint = h.arg == 0 ? "Side view" : h.arg == 1 ? "Top view" : "Front view";
        } else if ((unsigned)h.code < ARRAY(hints) && hints[h.code]) {
            hint = hints[h.code];
        }
    }
    label(a, x + 15, y + 13, right - x - 390, BODY_TEXT, 13,
          *s->notice ? (s->error ? WARNING : accent(a)) : SUB, "%s", *s->notice ? s->notice : hint);
    char owner[64];
    readable(owner, sizeof owner, s->models[s->model].owner);
    if (a->avatars) {
        label(a, right - 370, y + 13, 354, RIGHT_TEXT, 13, FAINT, "%s     |     %u joints     |     %u %s",
              owner, fw_rig_joint_count(a->avatar[0].rig), s->keys,
              s->embedded    ? "samples"
              : s->keys == 1 ? "key"
                             : "keys");
    } else {
        label(a, right - 365, y + 13, 350, RIGHT_TEXT, 13, FAINT, "%s", owner);
    }
}

void studio_overlay(App *a, const fw_view_t *v, float factor) {
    a->studio->camera = *v;
    Studio *s = a->studio;
    // Use the full window even when the game menus would be letterboxed.
    float x = -a->xoff / factor, y = -a->yoff / factor, w = a->ui.width / factor, h = a->ui.height / factor;
    bool animated = s->models[s->model].kind != ST_PROP;
    s->layout.canvasHeight = h;
    s->layout.view = (fw_ui_rect_t){x + LIB_WIDTH, y + HEADER, w - LIB_WIDTH - PANEL_WIDTH,
                                    h - HEADER - STATUS - (animated ? TRANSPORT : 0)};
    s->layout.ruler = (fw_ui_rect_t){x + 32, y + h - STATUS - TRANSPORT + 40, w - 64, TRANSPORT - 40};
    fw_ui_rect_t view = s->layout.view;
    ui_region(a, ST_ORBIT, 0, view.x, view.y, view.w, view.h);
    studio_wireframe(a, v, factor);
    bones(a, v, factor);
    if (!s->tools.open && (s->aiming || s->markerTicks)) {
        float cx = a->mouseX, cy = a->mouseY;
        int hover = -1;
        if (s->aiming && cx > view.x + 13 && cx < view.x + view.w - 13 && cy > view.y + 13 &&
            cy < view.y + view.h - 13) {
            hover = studio_target(a, (cx * factor + a->xoff) * a->ui.scale,
                                  (cy * factor + a->yoff) * a->ui.scale, NULL, NULL);
            if (s->laser && hover >= 0 && s->aim.region < 0) {
                hover = -1;
            }
            unsigned color = hover < 0 ? TEXT : s->laser ? RED : WARNING;
            for (int d = -1; d <= 1; d += 2) {
                stroke(a, cx + d * 4, cy, cx + d * 13, cy, 4, INK);
                stroke(a, cx, cy + d * 4, cx, cy + d * 13, 4, INK);
                stroke(a, cx + d * 4, cy, cx + d * 13, cy, 2, color);
                stroke(a, cx, cy + d * 4, cx, cy + d * 13, 2, color);
            }
        }
        fw_vec3_t p;
        if (s->markerTicks && fw_view_project(v, s->contact, &p)) {
            float mx = (p.x / a->ui.scale - a->xoff) / factor;
            float my = (p.y / a->ui.scale - a->yoff) / factor;
            float r = 9 + 9 * lc_clamp((float)s->markerTicks / RATE - 1, 0, .5f);
            box(a, mx - r - 2, my - r - 2, 2 * r + 4, 2 * r + 4, r + 2, INK);
            box(a, mx - r, my - r, 2 * r, 2 * r, r, WARNING);
            box(a, mx - 5, my - 5, 10, 10, 5, INK);
            box(a, mx - 2, my - 2, 4, 4, 2, TEXT);
        }
        float bw = fminf(346, view.w - 16), left = view.x + (view.w - bw) * .5f;
        box(a, left, view.y + view.h - 45, bw, 32, 5, BAR);
        int index = s->markerTicks ? (int)s->hitPart : hover;
        if (index < 0) {
            label(a, left, view.y + view.h - 29, bw, CENTER, 14, TEXT,
                  s->laser ? "Click a limb or head to sever     Esc to exit"
                           : "Click a limb to push     Esc to exit");
        } else if (s->laser) {
            static const char *const branch[LC_REGION_COUNT] = {"Left arm", "Right arm", "Left leg",
                                                                "Right leg", "Head"};
            label(a, left, view.y + view.h - 29, bw, CENTER, 14, RED, "%s     Click to sever",
                  branch[s->aim.region]);
        } else {
            char part[64];
            const unsigned char *name =
                (const unsigned char *)(s->markerTicks && s->hitName ? s->hitName
                                                                     : s->aim.form->names[index]);
            int at = 0;
            for (int j = 0; name[j] && at < (int)sizeof part - 2; j++) {
                if (j && isupper(name[j]) && islower(name[j - 1])) {
                    part[at++] = ' ';
                }
                part[at++] = j ? tolower(name[j]) : toupper(name[j]);
            }
            part[at] = 0;
            label(a, left, view.y + view.h - 29, bw, CENTER, 14, WARNING, "%s     %s", part,
                  s->markerTicks ? "Impulse applied" : "Click to push");
        }
    }
    axes(a, v);
    toolbar(a);
    models(a);
    motions(a);
    if (animated) {
        timeline(a);
    }
    status(a);
    if (s->tools.open) {
        static const char *const choices[] = {"Impulse", "Laser"};
        fw_ui_theme_t previous = a->ui.theme;
        a->ui.theme.panel = COL(BAR);
        a->ui.theme.border = COL(EDGE);
        a->ui.theme.hover = COL(ACTIVE);
        a->ui.theme.text = COL(TEXT);
        a->ui.theme.accent = COL(accent(a));
        a->ui.theme.radius = 4;
        a->ui.theme.option.size = 14;
        a->ui.theme.motion = (fw_ui_motion_t){0};
        fw_ui_dropdown_popup(&a->ui, &s->tools, s->layout.toolField, choices, ARRAY(choices), s->laser);
        a->ui.theme = previous;
    }
}

void playground_overlay(App *a, const fw_view_t *v, float factor) {
    a->lab.camera = *v;
    float x = -a->xoff / factor, y = -a->yoff / factor, w = a->ui.width / factor, h = a->ui.height / factor;
    float cy = y + HEADER / 2, right = x + w;
    Item *game = current(a);
    fill(a, x, y, w, HEADER, BAR);
    fill(a, x, y + HEADER - 1, w, 1, LINE);
    tool(a, PG_BACK, 0, x + 5, cy, 34, FW_UI_ICON_BACK, NULL, false);
    fill(a, x + 44, cy - 10, 1, 20, EDGE);
    label(a, x + 58, cy, 134, STRONG, 17, TEXT, "Model Studio");
    icon(a, FW_UI_ICON_RIGHT, x + 194, cy - 6, 12, FAINT);
    label(a, x + 217, cy, fmaxf(0, w - 906), BODY_TEXT, 15, SUB, "%s", game->title);
    if (game->studioTools & TOOL_VIEW) {
        tool(a, PG_VIEW, 0, right - 678, cy, 141, FW_UI_ICON_FOCUS, "First person", a->round.firstPerson);
    }
    label(a, right - 546, cy, 84, RIGHT_TEXT, 14, SUB, "Bots");
    tool(a, a->lab.bots > game->min - 1 ? PG_LESS : 0, 0, right - 452, cy, 34, FW_UI_ICON_MINUS, NULL,
         false);
    box(a, right - 416, cy - 13, 40, 26, 3, FIELD);
    label(a, right - 416, cy, 40, CENTER, 15, TEXT, "%d", a->lab.bots);
    tool(a, a->lab.bots < game->max - 1 ? PG_MORE : 0, 0, right - 374, cy, 34, FW_UI_ICON_PLUS, NULL,
         false);
    fill(a, right - 330, cy - 10, 1, 20, EDGE);
    bool down = a->scene.falling & 1;
    if (game->studioTools & TOOL_FALL) {
        tool(a, (down && a->scene.ability < 1) ? 0 : PG_FALL, 0, right - 320, cy, 108, FW_UI_ICON_PERSON,
             down ? "Stand up" : "Ragdoll", down);
    }
    if (game->studioTools & TOOL_LASER) {
        tool(a, PG_LASER, 0, right - 211, cy, 92, FW_UI_ICON_FOCUS, "Laser", a->lab.laser);
    }
    fill(a, right - 109, cy - 10, 1, 20, EDGE);
    tool(a, PG_RESET, 0, right - 99, cy, 90, FW_UI_ICON_RELOAD, "Reset", false);

    float bottom = y + h - 34;
    fill(a, x, bottom, w, 34, BAR);
    fill(a, x, bottom, w, 1, LINE);
    char prompt[512];
    control_prompt(a, game->controls, prompt, sizeof prompt);
    label(a, x + 16, bottom + 17, w - 450, BODY_TEXT, 14, TEXT, "%s", prompt);
    const LcScene *s = &a->scene;
    if (*s->abilityLabel) {
        float start = right - 374;
        label(a, start, bottom + 17, 123, RIGHT_TEXT, 14, accent(a), "%s%s",
              s->abilityKey == SPRINT && s->abilityState != LC_ABILITY_ACTIVE ? "Tackle    " : "",
              s->abilityLabel);
        fill(a, start + 137, bottom + 15, 76, 4, OFF);
        fill(a, start + 137, bottom + 15, 76 * s->ability, 4, accent(a));
    }
    if (game->input.look == LOOK_DRAG) {
        label(a, right - 236, bottom + 17, 220, RIGHT_TEXT, 14, SUB,
              a->round.firstPerson ? "Right drag to look" : "Right drag to orbit");
    } else if (game->input.look == LOOK_FREE) {
        label(a, right - 236, bottom + 17, 220, RIGHT_TEXT, 14, SUB, "Mouse to look");
    }
    Hit hot = ui_hit(fw_ui_widgets_hit(&a->widgets));
    const char *hint = NULL;
    if (hot.code == PG_LESS || hot.code == PG_MORE) {
        hint = "Changing bots resets the floor";
    } else if (hot.code == PG_BACK) {
        hint = "Esc    Return to Model Studio";
    } else if (a->lab.laser) {
        hint = a->lab.feedback > a->clock ? a->lab.hint : "Click a limb or head to sever";
        float mx = a->mouseX, my = a->mouseY;
        if (my > y + HEADER && my < bottom) {
            for (int d = -1; d <= 1; d += 2) {
                stroke(a, mx + 4 * d, my, mx + 13 * d, my, 3, INK);
                stroke(a, mx, my + 4 * d, mx, my + 13 * d, 3, INK);
                stroke(a, mx + 4 * d, my, mx + 13 * d, my, 1.5f, RED);
                stroke(a, mx, my + 4 * d, mx, my + 13 * d, 1.5f, RED);
            }
        }
    }
    if (hint) {
        box(a, x + w * .5f - 155, bottom - 48, 310, 32, 4, PANEL);
        label(a, x + w * .5f - 155, bottom - 32, 310, CENTER, 14, TEXT, "%s", hint);
    }
}

void playground_input(fw_game_t *g, const fw_game_event_t *e, uint64_t click) {
    App *a = g->state;
    LcRound *r = &a->round;
    if (e->type == FW_GAME_FOCUS_LOST) {
        r->held = r->pressed = r->released = 0;
        a->orbitDrag = false;
        return;
    }
    int code = (int)(click >> 32);
    if (e->type == FW_GAME_KEY_DOWN && !e->repeat) {
        if (e->key == FW_KEY_ESCAPE || e->key == FW_KEY_F6) {
            code = PG_BACK;
        } else if (e->key == FW_KEY_L && e->action < 0) {
            code = PG_LASER;
        }
    }
    switch (code) {
    case PG_BACK:
        playground_back(g);
        return;
    case PG_LESS:
        playground_start(g, a->lab.bots - 1);
        return;
    case PG_MORE:
        playground_start(g, a->lab.bots + 1);
        return;
    case PG_RESET:
        playground_start(g, a->lab.bots);
        return;
    case PG_VIEW:
        r->firstPerson = !r->firstPerson;
        return;
    case PG_FALL:
        if (a->scene.falling & 1) {
            r->pressed |= ACTION;
        } else if (current(a)->studioTools & TOOL_LEGACY) {
            r->pressed |= RECALL;
        } else {
            r->fallRequested = true;
        }
        return;
    case PG_LASER:
        if (!(current(a)->studioTools & TOOL_LASER)) {
            return;
        }
        a->lab.laser = !a->lab.laser;
        a->lab.feedback = 0;
        return;
    }
    if (e->type == FW_GAME_POINTER_DOWN) {
        float top = -a->yoff / a->scale, bottom = 720 - top - 34;
        if (a->mouseY < top + HEADER || a->mouseY >= bottom || fw_ui_widgets_hit(&a->widgets)) {
            return;
        }
        if (e->button == 1 && a->lab.laser && a->lab.camera.viewport.width > 0) {
            bool hit = character_pick(a, fw_view_screen_ray(&a->lab.camera, e->x, e->y), true);
            SET(a->lab.hint, "%s", hit ? "Hit" : "Aim at a limb or head");
            a->lab.feedback = a->clock + RATE;
            return;
        }
    }
    gameplay_input(g, e);
}
