#include "studio.h"
#include <ctype.h>
#include <stdarg.h>

enum {
    INK = 0x10151e,
    PANEL = 0x171e29,
    EDGE = 0x2c3746,
    CHIP = 0x222d3c,
    FAINT = 0x748599,
    TEXT = 0xecf3ff,
    SECOND = 0xa5b6cb,
    LIT = 0x243f45,
    GOLD = 0xffbb71,
    OFF = 0x58677d
};
static unsigned accent(const App *a) {
    const unsigned color[] = {0x60e0cd, 0xb1e587, 0xeab76c, 0xffd374,
                              0xaab9ff, 0x6dddef, 0xf4a1ed, 0xffadbd};
    return color[a->profile.theme];
}
#define C accent(a)
#define COL(rgb) (((unsigned)(rgb) << 8) | 255)
static void box(App *a, float x, float y, float w, float h, float rad, unsigned color) {
    fw_ui_rounded_rect(&a->ui, (fw_ui_rect_t){x, y, w, h}, rad, COL(color));
}
static void stroke(App *a, float x, float y, float x2, float y2, float weight, unsigned color) {
    fw_ui_line(&a->ui, x, y, x2, y2, weight, COL(color));
}
static void text(App *a, float x, float y, float max, int size, unsigned color, const char *fmt, ...) {
    char str[320];
    va_list args;
    va_start(args, fmt);
    vsnprintf(str, sizeof str, fmt, args);
    va_end(args);
    int font = size >= 19 ? FW_UI_HEADING : FW_UI_BODY;
    float w = fw_ui_text_width(font, size, 0, str);
    fw_ui_text(&a->ui, x, y, font, w > max ? size * max / w : size, 0, COL(color), str);
}
static void icon(App *a, int symbol, float x, float y, float size, unsigned color) {
    fw_ui_icon(&a->ui, symbol, x, y, size, COL(color));
}
static bool target(App *a, int code, int arg, float x, float y, float w, float h) {
    if (code && a->hitCount < (int)ARRAY(a->hits)) {
        a->hits[a->hitCount++] = (Hit){x, y, w, h, code, arg};
    }
    return code && a->mouseX >= x && a->mouseX < x + w && a->mouseY >= y && a->mouseY < y + h;
}
static void tool(App *a, int code, int arg, float x, float y, float w, float h, int sym, const char *label,
                 bool selected) {
    bool over = target(a, code, arg, x, y, w, h);
    unsigned fg = !code ? OFF : selected ? INK : over ? C : TEXT;
    box(a, x, y, w, h, 7, selected ? C : over ? EDGE : CHIP);
    if (sym >= 0) {
        icon(a, sym, x + (label ? 11 : (w - 19) / 2), y + (h - 19) / 2, 19, fg);
    }
    if (label) {
        float dx = sym < 0 ? 12 : 37;
        text(a, x + dx, y + (h - 21) / 2, w - dx - 9, 16, fg, "%s", label);
    }
}
static void readable(char *out, size_t size, const char *name) {
    snprintf(out, size, "%s", name);
    for (int i = 0; out[i]; i++) {
        if (out[i] == '_' || out[i] == '-') {
            out[i] = ' ';
        } else if (i == 0 || out[i - 1] == ' ') {
            out[i] = toupper((unsigned char)out[i]);
        }
    }
}
static void scroll(App *a, int cmd, int first, int total, int rows, int x, int selected) {
    if (total <= rows) {
        text(a, x + 43, 81, 71, 14, SECOND, "%d %s", total, total == 1 ? "item" : "items");
        return;
    }
    text(a, x, 81, 51, 14, SECOND, "%d / %d", selected + 1, total);
    tool(a, first ? cmd : 0, -rows, x + 54, 76, 28, 28, FW_UI_ICON_UP, NULL, false);
    tool(a, first + rows < total ? cmd : 0, rows, x + 87, 76, 28, 28, FW_UI_ICON_DOWN, NULL, false);
}
static void models(App *a) {
    Studio *s = a->studio;
    box(a, 0, 64, 268, 494, 0, PANEL);
    box(a, 267, 64, 1, 494, 0, EDGE);
    int start = library_start(s, s->tab), last = library_start(s, s->tab + 1);
    text(a, 20, 77, 127, 20, TEXT, "Library");
    scroll(a, ST_SCROLL_MODEL, s->firstModel - start, last - start, MODEL_ROWS, 139, s->model - start);
    const char *tabs[] = {"Models", "Parts", "Faces"};
    for (int i = 0; i < 3; i++) {
        bool enabled = library_start(s, i) < library_start(s, i + 1);
        tool(a, enabled ? ST_TAB : 0, i, 16 + i * 80, 115, 75, 32, -1, tabs[i], s->tab == i);
    }
    for (int i = 0; i < MODEL_ROWS && s->firstModel + i < last; i++) {
        int idx = s->firstModel + i;
        StudioModel *m = s->models + idx;
        float y = 157 + i * 34;
        bool active = idx == s->model && !s->finalView;
        bool over = target(a, ST_MODEL, idx, 12, y, 243, 33);
        if (active || over) {
            box(a, 12, y, 243, 33, 6, active ? LIT : CHIP);
        }
        if (active) {
            box(a, 12, y + 6, 3, 21, 1, C);
        }
        int glyph = m->kind == ST_PROP   ? FW_UI_ICON_CUBE
                    : m->kind == ST_BASE ? FW_UI_ICON_ORIGIN
                    : m->field           ? FW_UI_ICON_LAYERS
                                         : FW_UI_ICON_PERSON;
        icon(a, glyph, 24, y + 8, 17, active ? C : FAINT);
        char label[64];
        if (m->kind == ST_PROP || m->expression) {
            readable(label, sizeof label, m->name);
        } else {
            SET(label, "%s", m->name);
        }
        text(a, 51, y + 6, 198, 16, active ? C : TEXT, "%s", label);
    }
    box(a, 16, 500, 235, 1, 0, EDGE);
    text(a, 21, 518, 55, 15, SECOND, "Body");
    bool enabled = s->models[s->model].kind == ST_OUTFIT && !s->finalView;
    for (int i = 0; i < 2; i++) {
        tool(a, enabled ? ST_FIT : 0, i, 81 + i * 87, 511, 82, 34, -1, i ? "Female" : "Male",
             enabled && i == s->fit);
    }
}
static void motions(App *a) {
    Studio *s = a->studio;
    box(a, 986, 64, 294, 494, 0, PANEL);
    box(a, 986, 64, 1, 494, 0, EDGE);
    if (s->models[s->model].kind == ST_PROP) {
        const StudioModel *m = s->models + s->model;
        text(a, 1006, 77, 229, 20, TEXT, "Mesh details");
        fw_vec3_t span = fw_sub(m->max, m->min);
        const char *file = strrchr(m->path, '/');
        text(a, 1006, 132, 235, 14, SECOND, "PART LIBRARY");
        text(a, 1006, 153, 242, 18, TEXT, "%s", file ? file + 1 : m->path);
        text(a, 1006, 202, 242, 14, SECOND, "BOUNDS   /   METRES");
        text(a, 1006, 223, 246, 17, TEXT, "%.2f    x    %.2f    x    %.2f", span.x, span.y, span.z);
        box(a, 1005, 268, 254, 1, 0, EDGE);
        text(a, 1006, 283, 240, 14, SECOND, "MATERIAL PARTS    /    %u", m->count);
        for (unsigned k = 0; k < m->count && k < 7; k++) {
            icon(a, FW_UI_ICON_CUBE, 1006, 316 + k * 31, 17, FAINT);
            text(a, 1038, 313 + k * 31, 214, 16, TEXT, "%s", m->parts[k]);
        }
        return;
    }
    text(a, 1004, 77, 129, 20, TEXT, "Animations");
    if (!s->clipCount) {
        icon(a, FW_UI_ICON_CUBE, 1115, 224, 40, FAINT);
        text(a, 1040, 280, 220, 19, TEXT, a->avatars ? "No clips found" : "Rigid model");
        text(a, 1008, 318, 250, 16, SECOND, "Select a character to inspect");
        text(a, 1008, 340, 250, 16, SECOND, "animations and ragdoll physics.");
        return;
    }
    scroll(a, ST_SCROLL_CLIP, s->firstClip, s->clipCount, MOTION_ROWS, 1149, s->clip);
    int hint = -1;
    for (int j = 0; j < MOTION_ROWS && j + s->firstClip < s->clipCount; j++) {
        int k = j + s->firstClip;
        StudioMotion *c = s->clips + k;
        bool present = c->embedded || model_contains(&s->file, c->target);
        float y = 113 + j * 42;
        bool selected = k == s->clip;
        bool over = target(a, ST_CLIP, k, 999, y, 226, 41);
        if (selected || over) {
            box(a, 999, y, 266, 41, 6, selected ? LIT : CHIP);
        }
        if (selected) {
            box(a, 999, y + 7, 3, 27, 1, C);
        }
        char title[72], owner[64];
        readable(title, sizeof title, c->name);
        readable(owner, sizeof owner, c->owner);
        unsigned color = selected ? C : TEXT;
        icon(a, selected && s->playing ? FW_UI_ICON_PLAY : FW_UI_ICON_RUN, 1009, y + 12, 17,
             selected ? C : FAINT);
        text(a, 1036, y + 1, 180, 16, color, "%s", title);
        text(a, 1036, y + 21, 177, 13, SECOND, "%s", !strcmp(c->owner, "licornus") ? "Shared" : owner);
        bool enabled = !present && s->file.writable;
        bool hover = target(a, enabled ? ST_MERGE : 0, k, 1226, y + 5, 33, 31);
        if (hover) {
            hint = k;
        }
        if (!present) {
            box(a, 1228, y + 6, 29, 29, 6, hover ? C : EDGE);
        }
        icon(a, present ? FW_UI_ICON_CHECK : FW_UI_ICON_PLUS, 1233, y + 11, 19,
             present   ? C
             : hover   ? INK
             : enabled ? TEXT
                       : OFF);
    }
    box(a, 1003, 457, 260, 1, 0, EDGE);
    StudioMotion *current = s->clip < 0 ? NULL : &s->clips[s->clip];
    bool embedded = current && (current->embedded || model_contains(&s->file, current->target));
    int can = current && s->file.writable && !embedded && s->current.binding.clip;
    const char *name = strrchr(s->file.path, '/');
    text(a, 1007, 467, 248, 14, SECOND, "FINAL  /  %s", name ? name + 1 : "");
    if (hint >= 0) {
        text(a, 1007, 498, 250, 15, C, "Add %s", s->clips[hint].name);
        text(a, 1007, 519, 245, 14, SECOND, "Save to the final model");
    } else {
        tool(a, can ? ST_MERGE : 0, s->clip, 1004, 495, 258, 46,
             embedded ? FW_UI_ICON_CHECK : FW_UI_ICON_SAVE, embedded ? "Already embedded" : "Merge & save",
             can);
    }
}
static void timeline(App *a) {
    Studio *s = a->studio;
    box(a, 0, 558, 1280, 162, 0, INK);
    box(a, 0, 558, 1280, 1, 0, EDGE);
    bool active = s->duration > 0;
    tool(a, active ? ST_HOME : 0, 0, 25, 574, 38, 36, FW_UI_ICON_RELOAD, NULL, false);
    tool(a, active ? ST_STEP : 0, -1, 70, 574, 38, 36, FW_UI_ICON_STEP_BACK, NULL, false);
    tool(a, active ? ST_PLAY : 0, 0, 115, 574, 48, 36, s->playing ? FW_UI_ICON_PAUSE : FW_UI_ICON_PLAY,
         NULL, active);
    tool(a, active ? ST_STEP : 0, 1, 170, 574, 38, 36, FW_UI_ICON_STEP_FORWARD, NULL, false);
    tool(a, active ? ST_LOOP : 0, 0, 215, 574, 83, 36, -1, s->loop ? "Loop" : "Once", false);
    char speed[16];
    SET(speed, "%.2gx", s->speed);
    tool(a, active ? ST_SPEED : 0, 0, 305, 574, 74, 36, -1, speed, false);
    if (s->clip >= 0) {
        char title[72];
        readable(title, sizeof title, s->clips[s->clip].name);
        text(a, 410, 578, 290, 20, TEXT, "%s", title);
        text(a, 705, 581, 192, 15, SECOND, "%u %s    /    %u joints", s->keys,
             s->embedded    ? "samples"
             : s->keys == 1 ? "key"
                            : "keys",
             fw_rig_joint_count(a->avatar[0].rig));
    } else {
        text(a, 410, 581, 360, 16, SECOND, "Static preview");
    }
    text(a, 1009, 577, 247, 22, active ? C : FAINT, "%6.3f s   /   %6.3f s", s->time, s->duration);
    float t = active ? s->time / s->duration : 0;
    float x = 42 + t * 1196;
    for (int i = 0; i <= 80; i++) {
        float at = 42 + i * 1196 / 80.f;
        box(a, at, 632, 1, i % 10 ? 4 : 10, 0, i % 10 ? EDGE : FAINT);
        if (i % 10 == 0 && active) {
            text(a, at - 18, 678, 69, 14, SECOND, "%.2f", s->duration * i / 80);
        }
    }
    box(a, 42, 652, 1196, 5, 2, EDGE);
    if (t > 0) {
        box(a, 42, 652, x - 42, 5, 2, C);
    }
    if (active) {
        int n = s->keys > 1 ? s->keys : 1;
        for (int i = 0; i < n && n <= 100; ++i) {
            float at = 42 + (n > 1 ? 1196.f * i / (n - 1) : 0);
            box(a, at - 2, 648, 4, 13, 2, at <= x ? C : SECOND);
        }
        stroke(a, x, 629, x, 671, 2, C);
        box(a, x - 6, 625, 12, 10, 3, C);
        box(a, x - 6, 648, 12, 12, 6, TEXT);
        target(a, ST_SEEK, 0, 25, 617, 1230, 97);
    }
}
static void bones(App *a, const fw_view_t *v, float factor) {
    Studio *s = a->studio;
    const fw_rig_t *rig = a->avatar[0].rig;
    if (!s->bones || !rig || !s->pose) {
        return;
    }
    unsigned count = fw_rig_joint_count(rig);
    fw_vec3_t screen[JOINTS];
    bool visible[JOINTS] = {0};
    for (unsigned i = 0; i < count && i < JOINTS; i++) {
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
        if (parent < 0 || !visible[i] || !visible[parent]) {
            continue;
        }
        fw_vec3_t p = screen[i], q = screen[parent];
        stroke(a, p.x, p.y, q.x, q.y, 3, INK);
        stroke(a, p.x, p.y, q.x, q.y, 1.55f, C);
        box(a, p.x - 2.3f, p.y - 2.3f, 4.6f, 4.6f, 2.3f, GOLD);
    }
}
void studio_overlay(App *a, const fw_view_t *v, float factor) {
    Studio *s = a->studio;
    StudioModel *m = &s->models[s->model];
    target(a, ST_ORBIT, 0, 268, 64, 718, 494);
    bones(a, v, factor);
    box(a, 0, 0, 1280, 64, 0, INK);
    box(a, 0, 63, 1280, 1, 0, EDGE);
    tool(a, ST_BACK, 0, 16, 13, 39, 38, FW_UI_ICON_BACK, NULL, false);
    text(a, 70, 14, 180, 24, TEXT, "Model Studio");
    box(a, 249, 21, 65, 22, 5, LIT);
    text(a, 260, 23, 51, 13, C, "DEBUG");
    tool(a, ST_GRID, 0, 458, 14, 91, 36, FW_UI_ICON_GRID, "Grid", s->grid);
    tool(a, a->avatars ? ST_BONES : 0, 0, 556, 14, 108, 36, FW_UI_ICON_ORIGIN, "Bones",
         s->bones && a->avatars);
    tool(a, ST_FRAME, 0, 671, 14, 100, 36, FW_UI_ICON_FOCUS, "Frame", false);
    tool(a, a->avatars ? ST_RAGDOLL : 0, 0, 805, 14, 139, 36, FW_UI_ICON_PERSON,
         s->falling ? "Reset pose" : "Ragdoll", s->falling);
    tool(a, a->avatars ? ST_KICK : 0, 0, 951, 14, 123, 36, FW_UI_ICON_MOVE, "Impulse", false);
    tool(a, (s->file.existing || s->finalView) ? ST_FINAL : 0, 0, 1102, 14, 161, 36, FW_UI_ICON_FILE,
         s->finalView ? "View source" : "View final", s->finalView);
    models(a);
    motions(a);
    timeline(a);
    char title[80];
    if (m->kind == ST_PROP || m->expression) {
        readable(title, sizeof title, m->name);
    } else {
        SET(title, "%s", m->name);
    }
    text(a, 291, 81, 356, 20, TEXT, "%s", s->finalView ? "Final model" : title);
    char owner[64];
    readable(owner, sizeof owner, m->owner);
    text(a, 292, 109, 390, 14, SECOND, "%s", s->finalView ? "Embedded animations" : owner);
    unsigned color = s->falling ? GOLD : C;
    box(a, 832, 83, 130, 27, 6, INK);
    box(a, 844, 93, 7, 7, 4, color);
    text(a, 859, 87, 95, 14, color, "%s",
         s->falling           ? "Physics"
         : m->kind == ST_PROP ? "Rigid mesh"
         : s->playing         ? "Playing"
                              : "Paused");
    if (*s->notice) {
        box(a, 306, 507, 641, 37, 8, INK);
        text(a, 323, 516, 610, 16, s->error ? GOLD : C, "%s", s->notice);
    } else {
        box(a, 408, 511, 445, 31, 7, INK);
        text(a, 427, 517, 415, 14, SECOND, "Drag to orbit      Shift + drag to pan      Scroll to zoom");
    }
}
