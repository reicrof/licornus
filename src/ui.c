#include "host.h"
#include <fieldwork/player_name.h>
#include "studio.h"
#include "catalog_names.h"
#include <stdarg.h>
enum {
    BACK = 1,
    QUICK,
    PARTY,
    WARDROBE,
    SETTINGS,
    QUIT,
    ACHIEVEMENTS,
    REFRESH,
    SELECT,
    NEXT,
    PREV,
    PLAY,
    START,
    RESUME,
    EXIT_HOME,
    REPLAY,
    CONTINUE,
    VOTE,
    THEME,
    MUSIC,
    SFX,
    BIND,
    NAME,
    FIELD,
    SHIFT,
    SWATCH,
    MODEL,
    BOTS,
    TARGET,
    MODE,
    REMATCH,
    REEL,
    SKIP,
    PAUSE,
    MOTION,
    OPEN_STUDIO,
    PRACTICE,
    GUIDE,
    GUIDE_CHANGE,
    RESULTS_TAB,
    ONLINE_HOST,
    ONLINE_JOIN,
    ONLINE_READY,
    ONLINE_START
};
const char *themes[] = {"Classic",  "Forest", "Legacy Gold", "Midas' Touch",
                        "Midnight", "Ocean",  "Outrun",      "Rose"};
typedef struct {
    unsigned top, bottom, panel, accent, second, caption, button, hover, active, text, muted, danger, focus,
        opacity;
} Theme;
#include "theme_data.inc"
static const char *labels[] = {"Body",      "Outfit",        "Hair",      "Beard",      "Moustache",
                               "Headwear",  "Skin",          "Eyes",      "Hair color", "Player color",
                               "Metal I",   "Metal II",      "Leather I", "Leather II", "Fabric I",
                               "Fabric II", "Miscellaneous", "Logo",      "Logo size",  "Logo color"};
static const char *modes[] = {"Random / no repeats", "Vote / no repeats", "Vote / repeats"};
#define T themeset[a->profile.theme]
#define WHITE T.text
#define MUTED T.muted
#define rgba(c, alpha) (((uint32_t)(c) << 8) | (alpha))
static unsigned blend(unsigned from, unsigned to, float t) {
    return fw_ui_mix(rgba(from, 255), rgba(to, 255), t) >> 8;
}
unsigned menu_color(const App *a) { return blend(T.panel, T.bottom, .36f); }
static void theme_roles(App *a) {
    fw_ui_theme_t *t = &a->ui.theme;
    t->accent = rgba(T.accent, 255);
    t->on_accent = rgba(T.top, 255);
    t->text = rgba(WHITE, 255);
    t->muted = rgba(MUTED, 255);
    t->panel = rgba(T.panel, 255);
    t->control = rgba(T.button, 255);
    t->border = rgba(T.second, 255);
    t->field = rgba(T.top, 255);
    t->hover = rgba(T.hover, 255);
    t->track = t->panel;
    t->thumb = rgba(T.second, 255);
    t->radius = a->profile.theme == 2 || a->profile.theme == 3 ? 3 : 7;
    if (a->profile.reducedMotion) {
        t->motion = (fw_ui_motion_t){0};
    }
}
static void rect(App *a, float x, float y, float w, float h, float rad, unsigned c, int opacity) {
    fw_ui_rounded_rect(&a->ui, (fw_ui_rect_t){x, y, w, h}, rad, rgba(c, opacity));
}
static void line(App *a, float x, float y, float x2, float y2, float w, unsigned c, int alpha) {
    fw_ui_line(&a->ui, x, y, x2, y2, w, rgba(c, alpha));
}
static bool type_line(App *a, const char *text, int font, float x, float cy, float width, float size,
                      unsigned ink, bool center, bool raised) {
    if (!a->menuArt || !*text) {
        return false;
    }
    float length = 0;
    for (const unsigned char *p = (const unsigned char *)text; *p; p++) {
        if (*p < 32 || *p > 126) {
            return false;
        }
        length += typeAdvance[font][*p - 32];
    }
    float scale = fminf(size / 48, width / fmaxf(1, length));
    if (center) {
        x += (width - length * scale) * .5f;
    }
    for (const char *p = text; *p; p++) {
        int index = *p - 32;
        fw_ui_rect_t src = {index % 38 * 84, 1830 + font * 216 + index / 38 * 72, 84, 72};
        fw_ui_rect_t dst = {x - 8 * scale, cy - 36 * scale, 84 * scale, 72 * scale};
        if (index) {
            if (raised) {
                fw_ui_rect_t shadow = dst;
                shadow.x += 1.33f;
                shadow.y += 2.f;
                fw_ui_image(&a->ui, shadow, src, 0x492b04ff, FW_UI_FLAT_IMAGE);
            }
            fw_ui_image(&a->ui, dst, src, rgba(ink, 255), raised ? FW_UI_EMBOSSED : FW_UI_FLAT_IMAGE);
        }
        x += typeAdvance[font][index] * scale;
    }
    return true;
}

static void label(App *a, float x, float y, float width, float size, unsigned c, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    char buf[320];
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    // Scoreboard and menu labels can include a Unicode player name.
    for (const unsigned char *p = (const unsigned char *)buf; *p; ++p) {
        if (*p < 128) {
            continue;
        }
        if (fw_ui_name(&a->ui, (fw_ui_rect_t){x, y, width, size * 1.3f}, size, 0, rgba(c, 255), buf)) {
            return;
        }
        break;
    }
    int f = size > 21 ? FW_UI_HEADING : FW_UI_BODY;
    float w = fw_ui_text_width(f, size, 0, buf);
    if (w > width) {
        size *= width / w;
    }
    if (a->profile.theme == 3 && (c == WHITE || c == T.accent || c == T.second || c == MUTED)) {
        bool raised = size > 21;
        if (type_line(a, buf, raised ? 0 : 2, x, y + size * .6f, width, size, raised ? 0xffcc54 : c, false,
                      raised)) {
            return;
        }
    }
    fw_ui_text(&a->ui, x, y, f, size, 0, rgba(c, 255), buf);
}
static void sparkle(App *a, float x, float y, float r, float angle, unsigned c, int alpha) {
    float dx = r * cosf(angle), dy = r * sinf(angle);
    line(a, x - dx, y - dy, x + dx, y + dy, r * .22f, c, alpha);
    line(a, x + 1.3f * dy, y - 1.3f * dx, x - 1.3f * dy, y + 1.3f * dx, r * .22f, c, alpha);
}
static void frame_panel(App *a, float x, float y, float w, float h) {
    bool gold = a->profile.theme == 3;
    float r = 14;
    if (gold) {
        rect(a, x, y, w, h, 14, T.panel, T.opacity);
        // Narrow molded rails follow the menu's rounded border.
        for (int i = 0; i < 2; i++) {
            fw_ui_plate(&a->ui, (fw_ui_rect_t){x + 11, y + i * (h - 4), w - 22, 4}, 1.6f, 0xa97a31ff);
            fw_ui_plate(&a->ui, (fw_ui_rect_t){x + i * (w - 4), y + 11, 4, h - 22}, 1.6f, 0xb18a3fff);
            for (int j = 0; j < 2; j++) {
                float sx = i ? 1 : -1, sy = j ? 1 : -1, cx = x + (i ? w - 13 : 13),
                      cy = y + (j ? h - 13 : 13);
                for (int k = 0; k < 8; k++) {
                    float t = k * LC_PI / 16, u = (k + 1) * LC_PI / 16;
                    line(a, cx + sx * 11 * cosf(t), cy + sy * 11 * sinf(t), cx + sx * 11 * cosf(u),
                         cy + sy * 11 * sinf(u), 4.2f, 0xb38a3e, 255);
                }
            }
        }
    } else {
        // Borders are strips so the Unity panel alpha still reveals the background.
        rect(a, x, y, w, h, r, T.panel, T.opacity);
        for (int i = 0; i < 2; i++) {
            rect(a, x + 7, y + i * (h - 3), w - 14, 3, 1, T.second, 255);
            rect(a, x + i * (w - 3), y + 7, 3, h - 14, 1, T.second, 255);
            for (int j = 0; j < 2; j++) {
                float dx = i ? -1 : 1, dy = j ? -1 : 1, cx = i ? x + w - 11 : x + 11,
                      cy = j ? y + h - 11 : y + 11;
                for (int n = 0; n < 6; n++) {
                    float t = n * LC_PI / 12, t1 = (n + 1) * LC_PI / 12;
                    line(a, cx - dx * 9.5f * cosf(t), cy - dy * 9.5f * sinf(t), cx - dx * 9.5f * cosf(t1),
                         cy - dy * 9.5f * sinf(t1), 3, T.second, 255);
                }
            }
        }
    }
}

static void backdrop(App *a) {
    int theme = a->profile.theme;
    if (a->menuArt) {
        fw_ui_rect_t src = {theme == 3 ? 1614 : 4, theme == 6 ? 914 : 4, 1600, 900};
        float factor = a->scale / a->ui.scale;
        float w = a->ui.width / factor, h = a->ui.height / factor;
        fw_ui_image(&a->ui, (fw_ui_rect_t){640 - w * .5f, 360 - h * .5f, w, h}, src, 0xffffffff,
                    FW_UI_FLAT_IMAGE);
    } else {
        rect(a, 0, 0, 1280, 720, 0, T.top, 255);
    }
    if (a->screen != HOME) {
        frame_panel(a, 22, 14, 1236, 692);
    }
}
static float cycle(float value) { return value - floorf(value); }

static void glitter(App *a, float x, float y, float w, float h, float strength) {
    float t = a->clock / (float)RATE;
    for (int j = 0; j < 48; j++) {
        float age = cycle(t * (.55f + .035f * (j % 5)) + cycle(sinf((j + 9) * 12.9898f) * 43758.5453f));
        float d = cycle(sinf((j + 71) * 12.9898f) * 43758.5453f + t * .008f) * 2 * (w + h);
        float gap = 1 + 11 * age;
        float px = d < w ? d : d < w + h ? w + gap : d < 2 * w + h ? 2 * w + h - d : -gap;
        float py = d < w ? -gap : d < w + h ? d - w : d < 2 * w + h ? h + gap : 2 * (w + h) - d;
        px += x + 2 * sinf(t * 1.1f + j * 2.3f);
        py += y - 6 * age;
        float pulse = sinf(LC_PI * age);
        float alpha = pulse * pulse * strength;
        if (alpha < .04f) {
            continue;
        }
        float r = .35f + 1.05f * cycle(sinf((j + 137) * 12.9898f) * 43758.5453f);
        rect(a, px - r * 4.5f, py - r * 4.5f, 9 * r, 9 * r, 4.5f * r, 0xffad20, alpha * 17);
        rect(a, px - r, py - r, 2 * r, 2 * r, r, 0xffde67, alpha * 210);
        if (j % 8 == 0) {
            float spin = (j & 8 ? -1.f : 1.f) * (2.4f + r);
            sparkle(a, px, py, 2.8f * r, j * .71f + age * spin, 0xfffaca, alpha * 255);
        }
    }
}

static float gold_button(App *a, uint64_t id, fw_ui_rect_t box, bool hover, bool down, bool selected) {
    unsigned slot = (unsigned)((id >> 32) * 17 + id) % ARRAY(a->goldButton);
    for (unsigned k = 0; k < ARRAY(a->goldButton); k++) {
        if (a->goldButton[slot].id == id || a->goldButton[slot].tick < a->clock - 2 ||
            !a->goldButton[slot].id) {
            break;
        }
        slot = (slot + 1) % ARRAY(a->goldButton);
    }
    if (a->goldButton[slot].id != id) {
        a->goldButton[slot].glow = a->goldButton[slot].press = 0;
        a->goldButton[slot].tick = a->clock - 1;
        a->goldButton[slot].id = id;
    }
    float dt = lc_clamp((a->clock - a->goldButton[slot].tick) / (float)RATE, 0, .2f);
    a->goldButton[slot].tick = a->clock;
    float press = lc_clamp(a->goldButton[slot].press + (down ? 12 : -12) * dt, 0, 1);
    float glow = lc_clamp(a->goldButton[slot].glow + (hover ? 5 : -3) * dt, 0, 1);
    a->goldButton[slot].press = press;
    a->goldButton[slot].glow = glow;
    if (a->profile.reducedMotion) {
        press = glow = 0;
    }
    float dy = press * .025f * box.h;
    box.x += press * .0125f * box.w;
    box.y += dy * 1.5f;
    box.w *= 1 - press * .025f;
    box.h -= dy;
    float aspect = box.w / box.h;
    int n = aspect > 6.6f ? 3 : aspect > 5.3f ? 0 : aspect > 4.f ? 4 : aspect > 1.95f ? 1 : 2;
    int widths[] = {912, 512, 160, 1200, 777};
    fw_ui_rect_t source = {1940, 920 + n * 180, widths[n], 160};
    unsigned tint = down ? 0xda8211ff : selected ? 0xffb11fff : 0xff9e1aff;
    if (!a->menuArt || !fw_ui_image(&a->ui, box, source, tint, FW_UI_RELIEF)) {
        fw_ui_plate(&a->ui, box, box.h * .15f, 0xedb74eff);
    }
    if (glow > 0) {
        glitter(a, box.x, box.y, box.w, box.h, glow);
    }
    return dy;
}

static void button(App *a, float x, float y, float w, float h, int code, int arg, bool hot,
                   const char *name) {
    unsigned flags = hot ? FW_UI_SELECTED : 0;
    fw_ui_rect_t box = {x, y, w, h};
    uint64_t id = ((uint64_t)code << 32) | (uint32_t)arg;
    int icon = -1;
    switch (code) {
    case PREV:
        icon = FW_UI_ICON_BACK;
        break;
    case NEXT:
        icon = FW_UI_ICON_RIGHT;
        break;
    case SHIFT:
        name = "";
        break;
    case MUSIC:
    case SFX:
    case BOTS:
    case MODE:
    case TARGET:
    case REMATCH:
        icon = arg < 0 ? FW_UI_ICON_MINUS : FW_UI_ICON_PLUS;
        name = "";
        break;
    }
    bool hover = fw_ui_region(&a->widgets, id, box, flags);
    bool down = hover && a->widgets.pressed == id;
    bool home = a->screen == HOME;
    int theme = a->profile.theme;
    bool midas = theme == 3, metal = theme == 2;
    bool composite = code == SELECT || code == NAME || code == FIELD;
    bool gold = !composite && (midas || metal);
    float r = fminf(h * .26f, 14);
    unsigned edge = hover || hot ? T.focus : T.second;
    unsigned ink = gold ? (midas ? 0x231707 : 0x100c08) : T.caption;
    float cy = y + h * .5f;
    if (gold && midas) {
        cy += gold_button(a, id, box, hover, down, hot);
    } else if (gold && a->menuArt) {
        rect(a, x, y, w, h, 3, edge, 255);
        fw_ui_image(&a->ui, (fw_ui_rect_t){x + 2, y + 2, w - 4, h - 4},
                    (fw_ui_rect_t){1614.5f, 914.5f, 63, 255},
                    down    ? 0xd2b779ff
                    : hover ? 0xfff9daff
                            : 0xffffffff,
                    FW_UI_FLAT_IMAGE);
        line(a, x + 2, y + h - 1, x + w - 2, y + h - 1, 2, 0x724a0f, 220);
    } else {
        unsigned fill = down ? T.active : hover ? T.hover : code == QUIT ? T.danger : T.button;
        if (composite && hot) {
            fill = T.accent;
        }
        if (theme == 6 && hover) {
            rect(a, x - 3, y - 3, w + 6, h + 6, r + 3, T.accent, 130);
        }
        rect(a, x, y, w, h, r, edge, 255);
        float b = h > 40 ? 2.6f : 2;
        rect(a, x + b, y + b, w - 2 * b, h - 2 * b, r - b, fill, 255);
    }
    if (icon >= 0) {
        fw_ui_icon(&a->ui, icon, x + w * .5f - 9, cy - 9, 18, rgba(ink, 255));
    }
    float left = x + 8, space = w - 16;
    if (*name) {
        float size = home && h >= 45 ? (midas ? 20 : 22) : h >= 55 ? 22 : h > 38 ? 18 : 16;
        if (!gold || !type_line(a, name, midas ? 0 : 1, left, cy, space, size, ink, true, false)) {
            int f = size >= 21 ? FW_UI_HEADING : FW_UI_BODY;
            float width = fw_ui_text_width(f, size, 0, name);
            size *= fminf(1, space / fmaxf(1, width));
            float at = left + (space - fw_ui_text_width(f, size, 0, name)) * .5f;
            if (!gold) {
                fw_ui_text(&a->ui, at + 1, cy - size * .58f + 1.5f, f, size, 0, 0x000000b0, name);
            }
            fw_ui_text(&a->ui, at, cy - size * .58f, f, size, 0, rgba(ink, 255), name);
        }
    }
    if (code == SHIFT) {
        float mid = x + w * .5f, dir = arg > 0 ? 1 : -1;
        line(a, mid - 8 * dir, cy, mid + 8 * dir, cy, 2, ink, 210);
        for (int n = -1; n <= 1; n += 2) {
            line(a, mid + 2 * dir, cy + 6 * n, mid + 8 * dir, cy, 2, ink, 210);
        }
    }
}
static void tag(App *a, int x, int y, const char *name) { label(a, x, y, 520, 16, T.second, "%s", name); }
static void heading(App *a, const char *title) {
    button(a, 48, 38, 110, 42, BACK, 0, false, "Back");
    label(a, 189, 23, a->screen == HOW ? 658 : 920, 42, WHITE, "%s", title);
    line(a, 50, 105, 1230, 105, 1, WHITE, 45);
}
static void refresh_icon(App *a) {
    bool hot = ui_region(a, REFRESH, 0, 1186, 36, 46, 46);
    bool down = hot && a->widgets.pressed == ((uint64_t)REFRESH << 32);
    if (hot) {
        rect(a, 1186, 36, 46, 46, 23, down ? T.active : T.hover, 240);
    }
    unsigned ink = hot ? T.caption : WHITE;
    float cy = down ? 60 : 59;
    // Two opposed arcs with open arrowheads, in the header's foreground color.
    for (int sign = -1; sign <= 1; sign += 2) {
        float x = 0, y = 0;
        for (int j = 0; j <= 16; j++) {
            float t = -2.89f + j * .155f;
            float nx = 1209 + sign * 11 * cosf(t), ny = cy + sign * 11 * sinf(t);
            if (j) {
                line(a, x, y, nx, ny, 2.4f, ink, 255);
            }
            x = nx;
            y = ny;
        }
        line(a, x - sign * 6, y - sign, x, y, 2.4f, ink, 255);
        line(a, x + sign, y - sign * 6, x, y, 2.4f, ink, 255);
    }
}
static void pages(App *a, int count, int pageSize, int y) {
    int end = (count - 1) / pageSize;
    if (end <= 0) {
        return;
    }
    if (a->page > end) {
        a->page = end;
    }
    button(a, 52, y, 52, 42, PREV, end, false, "");
    label(a, 122, y + 8, 130, 18, WHITE, "%d / %d", a->page + 1, end + 1);
    button(a, 218, y, 52, 42, NEXT, end, false, "");
}
static const char *player(App *a, int id) {
    if (a->online && id >= 0 && (unsigned)id < a->prep.context.count) {
        const char *name = a->prep.context.players[id].name;
        return *name ? name : "Disconnected player";
    }
    static const char *bots[] = {"Mochi", "Pico", "Ziggy", "Atlas", "Sunny", "Echo",
                                 "Flick", "Nova", "Juno", "Rio", "Indigo", "Aspen", "Basil", "Cleo",
                                 "Dune", "Ember", "Fern", "Gale", "Hazel"};
    return id < 0 ? "Draw" : id == 0 ? a->profile.name : id < LC_PLAYERS ? bots[id - 1] : "?";
}
static void home(App *a) {
    bool gold = a->profile.theme == 3;
    float height = (gold ? 568 : 604) + (a->notice_count ? 44 : 0);
    float top = (720 - height) * .5f;
    float width = gold ? 573.33f : 590;
    frame_panel(a, 640 - width * .5f, top, width, height);
    if (!gold || !type_line(a, "MAIN MENU", 0, 365, top + 57.33f, 550, 48, 0xffda85, true, true)) {
        const char *title = "MAIN MENU";
        float w = fw_ui_text_width(FW_UI_HEADING, 49, 0, title);
        label(a, 640 - w / 2, top + 34, 540, 49, T.accent, "%s", title);
    }
    if (gold) {
        fw_ui_plate(&a->ui, (fw_ui_rect_t){376, top + 100.33f, 528, 2.67f}, 1, 0xb18a3fff);
    } else {
        line(a, 372, top + 112, 908, top + 112, 2, T.accent, 255);
    }
    const char *nav[] = {a->onlineMode ? "Online games" : "Quick Play", "Party Mode", "Customize", "Settings",
                         "Achievements", "Model Studio", "Quit"};
    int code[] = {QUICK, PARTY, WARDROBE, SETTINGS, ACHIEVEMENTS, OPEN_STUDIO, QUIT};
    for (unsigned i = 0; i < ARRAY(nav); i++) {
        if (gold) {
            button(a, 526.67f, top + 122.33f + i * 60, 226.67f, 46.67f, code[i], 0, false, nav[i]);
        } else {
            button(a, 500, top + 134 + i * 63, 280, 49, code[i], 0, false, nav[i]);
        }
    }
    if (a->notice_count) {
        label(a, 377, top + height - 42, 530, 15, T.accent, "%s", a->notice);
    }
}
static const char *check_name(const App *a, fw_player_name_t *name) {
    if (a->text.failed) {
        return "Could not edit this name";
    }
    if (a->text.composition && *a->text.composition) {
        return "Finish typing before saving";
    }
    *name = fw_player_name_validate(a->text.text ? a->text.text : "", a->text.bytes);
    if (name->error != FW_NAME_OK) {
        return fw_player_name_error(name->error);
    }
    if (strlen(name->text) >= sizeof a->profile.name) {
        return "Choose a shorter name";
    }
    return NULL;
}
static void closet(App *a) {
    rect(a, 0, 0, 589, 720, 0, T.top, 250);
    label(a, 35, 22, 335, 32, WHITE, "Customize");
    button(a, 415, 24, 128, 44, BACK, 0, true, "Save");
    button(a, 35, 93, 508, 46, NAME, 0, a->editing, "");
    if (a->editing) {
        fw_player_name_t name;
        const char *error = check_name(a, &name);
        if (error) {
            label(a, 37, 139, 489, 13, T.second, "%s", error);
        }
    }
    char draft[160];
    fw_text_edit_preview(&a->text, draft, sizeof draft);
    const char *n = a->editing ? draft : a->profile.name;
    if (!fw_ui_name(&a->ui, (fw_ui_rect_t){55, 95, 404, 42}, 21, 0, rgba(a->editing ? T.top : WHITE, 255),
                    n)) {
        label(a, 55, 99, 399, 21, a->editing ? T.top : WHITE, "%s", n);
    }
    fw_ui_icon(&a->ui, FW_UI_ICON_PENCIL, 499, 103, 22, rgba(a->editing ? T.top : T.second, 255));
    line(a, 35, 204, 543, 204, 1, WHITE, 46);
    for (int i = 0; i < 3; i++) {
        float x = 35 + 170 * i;
        bool selected = a->wardrobe == i;
        button(a, x, 157, 168, 45, FIELD, i, false, ((const char *[]){"Style", "Colors", "Materials"})[i]);
        if (selected) {
            rect(a, x, 202, 168, 3, 0, T.accent, 255);
        }
    }
    int fields[][8] = {{BODY, OUTFIT, HAIR, BEARD, MOUSTACHE, HAT, LOGO, LOGO_SIZE},
                       {PLAYER_COLOR, SKIN, EYES, HAIR_COLOR, LOGO_COLOR, -1},
                       {METAL1, METAL2, LEATHER1, LEATHER2, FABRIC1, FABRIC2, MISC, -1}};
    for (int j = 0; j < 8; j++) {
        int f = fields[a->wardrobe][j];
        if (f < 0) {
            break;
        }
        int v = a->profile.value[f], y = 217 + j * 59;
        char val[64];
        option_label(f, v, val);
        if (j) {
            line(a, 35, y - 9, 543, y - 9, 1, WHITE, 28);
        }
        label(a, 37, y + 9, 161, 18, MUTED, "%s", labels[f]);
        if (a->wardrobe) {
            int count = limits[f];
            float step = 336.f / 16;
            for (int k = 0; k < count; k++) {
                float x = 211 + k * step;
                bool hover = ui_region(a, SWATCH, f * 16 + k, x - 2, y, step, 42);
                if (k == v || hover) {
                    rect(a, x - 2, y + 8, 21, 26, 5, k == v ? WHITE : T.second, 255);
                }
                rect(a, x, y + 10, 17, 22, 3, f == SKIN ? skin[k] : palette[k], 255);
            }
        } else {
            button(a, 196, y, 42, 42, SHIFT, -1 - f, false, "");
            button(a, 501, y, 42, 42, SHIFT, f + 1, false, "");
            float width = fw_ui_text_width(FW_UI_BODY, 18, 0, val);
            label(a, 245 + fmaxf(0, (248 - width) / 2), y + 9, 248, 18, WHITE, "%s", val);
        }
    }
    const char *hint = "Left orbit     Right pan     Wheel zoom";
    float width = fw_ui_text_width(FW_UI_BODY, 14, 0, hint);
    label(a, 1255 - width, 680, width + 1, 14, WHITE, "%s", hint);
}
static void settings(App *a) {
    heading(a, "Settings");
    rect(a, 34, 115, 540, 538, 18, T.top, 200);
    rect(a, 620, 115, 605, 565, 18, T.top, 207);
    tag(a, 63, 134, "THEME");
    for (int i = 0; i < 8; i++) {
        int x = 62 + i % 2 * 252, y = 173 + i / 2 * 66;
        button(a, x, y, 234, 52, THEME, i, a->profile.theme == i, themes[i]);
        rect(a, x + 193, y + 14, 22, 22, 11, themeset[i].second, 255);
    }
    for (int j = 0; j < 2; j++) {
        int y = 480 + j * 66, v = j ? a->profile.effects : a->profile.music;
        label(a, 63, y + 6, 160, 20, WHITE, "%s", j ? "Effects" : "Music");
        button(a, 223, y, 43, 40, j ? SFX : MUSIC, -1, false, "-");
        button(a, 497, y, 43, 40, j ? SFX : MUSIC, 1, false, "+");
        fw_ui_slider(&a->ui, (fw_ui_rect_t){280, y + 16, 200, 8}, v * .1f);
    }
    button(a, 63, 599, 477, 38, MOTION, 0, false,
           a->profile.reducedMotion ? "Menu animation     /     Reduced" : "Menu animation     /     Full");
    tag(a, 657, 134, "CONTROLS    /    SELECT TO REBIND");
    for (int j = 0; j < 11; j++) {
        int y = 170 + j * 46;
        label(a, 657, y + 6, 234, 18, WHITE, "%s", controls[j].label);
        button(a, 920, y, 268, 36, BIND, j, a->rebind == j,
               a->rebind == j ? "Press a key" : fw_bindings_hint(a->bindings, j));
    }
}
static void ballot_roster(App *a, int x, int y) {
    for (int i = 0; i <= a->bots; i++) {
        int top = y + (a->bots >= 12 ? 21 : 36) * i;
        rect(a, x, top + 5, 15, 15, 5, a->colors[i], 255);
        label(a, x + 27, top, 162, 17, WHITE, "%s", player(a, i));
        label(a, x + 207, top, 60, 18, T.accent, "%d", a->wins[i]);
    }
}

static bool higher(const App *a, int i, int j, bool series, unsigned winners) {
    const LcRound *r = &a->round;
    if (series) {
        return a->wins[i] > a->wins[j];
    }
    bool won = (winners >> i) & 1;
    if (won != ((winners >> j) & 1)) {
        return won;
    }
    if (r->place[i] != r->place[j]) {
        return r->place[i] && (!r->place[j] || r->place[i] < r->place[j]);
    }
    return !r->place[i] && (r->pointMask & (1u << i)) && (r->pointMask & (1u << j)) &&
           r->points[i] > r->points[j];
}

static void results_screen(App *a) {
    const LcRound *r = &a->round;
    const Item *game = current(a);
    bool final = a->screen == CHAMPION;
    bool series = final || (a->party && a->sessionTab);
    unsigned winners = final ? 0 : lc_winners(r);
    int seats[LC_PLAYERS];
    for (int i = 0; i <= a->bots; ++i) {
        if (final && a->wins[i] >= a->target) {
            winners |= 1u << i;
        }
        int j = i;
        while (j && higher(a, i, seats[j - 1], series, winners)) {
            seats[j] = seats[j - 1];
            j--;
        }
        seats[j] = i;
    }
    label(a, 56, 38, 810, 19, MUTED, "%s", final ? "Party results" : game->title);
    int hero = final ? a->champion : r->winner;
    if (!winners || hero < 0) {
        label(a, 54, 63, 784, 37, T.accent, "Draw");
    } else if (winners & (winners - 1)) {
        label(a, 54, 63, 784, 37, T.accent, "Shared victory");
    } else {
        label(a, 54, 63, 784, 37, T.accent, "%s%s", player(a, hero), final ? " wins the party!" : " wins!");
    }
    if (a->party) {
        label(a, 958, 72, 260, 19, WHITE, "First to %d wins", a->target);
    }
    line(a, 52, 120, 1228, 120, 1, WHITE, 54);
    if (a->party && !final) {
        button(a, 52, 135, 220, 42, RESULTS_TAB, 0, series, "Session standings");
        button(a, 280, 135, 220, 42, RESULTS_TAB, 1, !series, "Minigame results");
    } else {
        label(a, 56, 139, 460, 23, WHITE, final ? "Session standings" : "Minigame results");
    }
    if (!series && r->badges && game->badge[0]) {
        label(a, 530, 131, 682, 18, T.accent, "%s", game->badge);
        label(a, 530, 156, 682, 15, MUTED, "%s", game->description);
    }
    unsigned cols = 0;
    for (int k = 0; k < 4; k++) {
        if (r->stats[k].label[0]) {
            cols = k + 1;
        }
    }
    bool points = !series && r->pointMask;
    float statWidth = (points ? 408 : 540) / (float)(cols ? cols : 1);
    float right = points ? 908 : 1040;
    rect(a, 52, 189, 1176, 32, 4, T.button, 125);
    label(a, 67, 194, 123, 16, WHITE, "Result");
    label(a, 212, 194, 273, 16, WHITE, "Player");
    if (series) {
        label(a, 500, 194, 230, 16, WHITE, "Wins");
        label(a, 1050, 194, 160, 16, WHITE, "To win");
    } else {
        for (unsigned k = 0; k < cols; k++) {
            label(a, 500 + k * statWidth, 194, statWidth - 10, 16, WHITE, "%s", r->stats[k].label);
        }
        if (points) {
            label(a, right, 194, 115, 16, WHITE, "Points");
        }
        if (r->badges) {
            label(a, 1050, 194, 160, 16, WHITE, "Badge");
        }
    }
    bool compact = a->bots >= 12;
    int row = compact ? 19 : 31, size = compact ? 14 : 16;
    int rank = 1;
    for (int j = 0; j <= a->bots; j++) {
        int i = seats[j], y = 225 + j * row, textY = y + (compact ? 0 : 4);
        bool won = winners & (1u << i);
        if (j && higher(a, seats[j - 1], i, series, winners)) {
            rank = j + 1;
        }
        rect(a, 52, y, 1176, row - 1, 3, won ? T.accent : WHITE, won ? 43 : j % 2 ? 10 : 17);
        if (won) {
            rect(a, 52, y, 4, row - 1, 2, T.accent, 255);
        }
        unsigned place = series ? (unsigned)rank : r->place[i] ? r->place[i] : points ? (unsigned)rank : 0;
        if (won) {
            label(a, 67, textY, 134, size, T.accent, "%s",
                  final                       ? "Champion"
                  : (winners & (winners - 1)) ? "Shared winner"
                                              : "Winner");
        } else if (place) {
            label(a, 67, textY, 134, size, WHITE, "#%u", place);
        } else {
            label(a, 67, textY, 134, size, MUTED, "%s", winners ? "Unranked" : "Draw");
        }
        rect(a, 212, y + (compact ? 2 : 8), 14, 14, 7, a->colors[i], 255);
        label(a, 238, textY, 245, size + 1, WHITE, "%s", player(a, i));
        if (series) {
            label(a, 500, textY, 64, size + 1, WHITE, "%d", a->wins[i]);
            rect(a, 560, y + (compact ? 6 : 12), 428, 6, 3, WHITE, 35);
            if (a->wins[i]) {
                rect(a, 560, y + (compact ? 6 : 12), 428 * lc_clamp((float)a->wins[i] / a->target, 0, 1), 6, 3,
                     a->colors[i], 255);
            }
            label(a, 1050, textY, 120, size + 1, WHITE, "%d", a->target - a->wins[i]);
        } else {
            for (unsigned k = 0; k < cols; k++) {
                label(a, 500 + k * statWidth, textY, statWidth - 10, size, WHITE, "%s", r->stats[k].cell[i]);
            }
            if (r->pointMask & (1u << i)) {
                label(a, right, textY, 115, size + 1, WHITE, "%.6g",
                      (double)r->points[i] / (r->pointScale ? r->pointScale : 1));
            }
            if (r->badges & (1u << i)) {
                label(a, 1050, textY, 162, size, T.accent, "%s", game->badge);
            }
        }
    }
    line(a, 52, 611, 1228, 611, 1, WHITE, 54);
    button(a, 52, 631, 202, 52, EXIT_HOME, 0, false, "Main menu");
    if (!a->party && !a->online) {
        button(a, 268, 631, 202, 52, QUICK, 0, false, "Game list");
    }
    if (!final && a->online) {
        if (lc_online_status(a->online)->host)
            button(a, 920, 631, 308, 52, ONLINE_START, 0, true, "Back to lobby");
        else label(a, 920, 642, 308, 20, T.accent, "Waiting for host’s rematch");
    } else if (!final) {
        button(a, 920, 631, 308, 52, a->party ? CONTINUE : REPLAY, 0, true,
               a->party ? "Continue" : "Play again");
    } else if (a->reel[0].frames) {
        button(a, 920, 631, 308, 52, REEL, 0, true, "Party highlights");
    }
}

// One spare row covers both partially visible edges. Only read a cover
// when its card enters the viewport, independent of catalog size.
static bool thumbnail(App *a, int index, int slot) {
    int key = index + 1;
    if (a->artworkDirty) {
        return a->covers[slot] == key;
    }
    if (abs(a->covers[slot]) != key) {
        char path[640];
        SET(path, "%s/assets/cover.r8", a->items[index].dir);
        size_t bytes = 0;
        void *pixels = lc_read(path, &bytes);
        // A transient upload failure retries on the next present.
        bool valid = pixels && bytes == 192 * 108;
        a->covers[slot] =
            !valid                                                                                  ? -key
            : fw_renderer_update_ui_artwork(a->ui.renderer, 0, slot * 108, 192, 108, pixels, bytes) ? key
                                                                                                    : 0;
        free(pixels);
    }
    return a->covers[slot] > 0;
}

enum { CATALOG_STRIDE = 155, CARD_HEIGHT = 133 };
static void catalog_grid(App *a) {
    fw_ui_scroll_t *scroll = &a->catalogScroll;
    int rows = (a->total + 1) / 2;
    fw_ui_rect_t view = {44, 119, 1192,
                         a->party || a->notice_count || a->clock < a->refreshUntil ? 485 : 556};
    float offset = fw_ui_scroll_update(scroll, view, rows * CATALOG_STRIDE - 14, a->ui.time_ms,
                                       a->profile.reducedMotion);
    unsigned first = a->ui.count, item = a->widgets.count;
    for (int k = 2 * (int)(offset / CATALOG_STRIDE); k < a->total; k++) {
        float x = 48 + k % 2 * 592, y = view.y + 4 + k / 2 * CATALOG_STRIDE - offset;
        if (y >= view.y + view.h) {
            break;
        }
        if (y + CARD_HEIGHT <= view.y) {
            continue;
        }
        Item *b = &a->items[k];
        bool included = a->party && b->pool && !b->error[0];
        if (a->catalogKeys && k == a->catalogFocus) {
            rect(a, x - 4, y - 4, 580, CARD_HEIGHT + 8, 17, T.focus, 255);
        }
        button(a, x, y, 572, CARD_HEIGHT, SELECT, k, included, "");
        unsigned fg = included || a->profile.theme == 2 ? T.top : WHITE;
        int j = k % ARRAY(a->covers);
        bool art = thumbnail(a, k, j);
        if (art) {
            rect(a, x + 13, y + 17, 174, 98, 7, 0x121129, 255);
            fw_ui_stamp(&a->ui, (fw_ui_rect_t){x + 13, y + 17, 174, 98},
                        (fw_ui_rect_t){0, j * 108, 192, 108}, rgba(0xffffff, 255));
        }
        float left = x + (art ? 204 : 23);
        label(a, left, y + 13, x + 450 - left, 25, fg, "%s", b->title);
        label(a, x + 474, y + 20, 84, 15, fg, "%d - %d", b->min, b->max);
        char detail[256];
        SET(detail, "%s", b->error[0] ? b->error : b->instructions);
        // Break once on a word boundary. Fieldwork ellipsizes the last line.
        float available = x + 549 - left;
        char *next = NULL;
        if (fw_ui_text_width(FW_UI_BODY, 16, 0, detail) > available) {
            char *split = NULL;
            for (char *p = detail; *p; p++) {
                if (*p != ' ') {
                    continue;
                }
                *p = 0;
                float width = fw_ui_text_width(FW_UI_BODY, 16, 0, detail);
                *p = ' ';
                if (width > available) {
                    break;
                }
                split = p;
            }
            if (split) {
                *split = 0;
                next = split + 1;
            }
        }
        fw_ui_label(&a->ui, (fw_ui_rect_t){left, y + 50, available, 22}, FW_UI_BODY, 16, rgba(fg, 255),
                    detail);
        if (next) {
            fw_ui_label(&a->ui, (fw_ui_rect_t){left, y + 70, available, 22}, FW_UI_BODY, 16, rgba(fg, 255),
                        next);
        }
        label(a, left, y + 97, 320, 15, fg, "%s",
              b->error[0]  ? "Unavailable"
              : a->party   ? (b->pool ? "Included" : "Add to pool")
              : b->dynamic ? "Installed"
                           : "Bundled");
    }
    fw_ui_scroll_clip(scroll, &a->ui, first, &a->widgets, item);
    fw_ui_scrollbar(&a->ui, scroll);
}

// Resolve scale first, since the key binding can be wider than its dial.
static void centered_hint(App *a, const char *text, float cx, float cy, float width, unsigned color) {
    if (a->profile.theme == 3 && type_line(a, text, 2, cx - width / 2, cy, width, 14, color, true, false)) {
        return;
    }
    float natural = fw_ui_text_width(FW_UI_BODY, 14, 0, text);
    float size = 14 * fminf(1, width / fmaxf(1, natural));
    float w = fw_ui_text_width(FW_UI_BODY, size, 0, text);
    fw_ui_text(&a->ui, cx - w / 2, cy - size * .64f, FW_UI_BODY, size, 0, rgba(color, 255), text);
}
static void play_labels(App *a, const fw_view_t *v, float factor) {
    const LcScene *s = &a->scene;
    if (s->nameplates) {
        LcLabels labels = {0};
        for (unsigned p = 0; p < a->round.count && p < LC_PLAYERS; p++) {
            const LcActor *actor = &s->actor[p];
            fw_vec3_t at;
            bool marker = s->labelOnly & (1u << p);
            if ((s->hiddenActors & (1u << p)) || (!marker && (actor->scale <= 0 || actor->at.y < -.3f)) ||
                !fw_view_project(v, fw_vec3(actor->at.x, actor->at.y + 1.96f * actor->scale, actor->at.z),
                                 &at)) {
                continue;
            }
            float x = (at.x / a->ui.scale - a->xoff) / factor;
            float y = (at.y / a->ui.scale - a->yoff) / factor - 22;
            const char *name = player(a, p);
            char scored[128];
            if (s->scoredLabels & (1u << p)) {
                SET(scored, "%s   %d", name, s->labelScore[p]);
                name = scored;
            }
            float w = lc_clamp(24 + fw_ui_text_width(FW_UI_BODY, 15, 0, name), 49, 139);
            x -= w * .5f;
            if (x < 0 || x + w > 1280 || y < 0 || y > 690 || (a->screen == HOW && y > 579)) {
                continue;
            }
            if (!lc_reserve_label(&labels, x, y, w, 24)) {
                continue;
            }
            if (marker) {
                label(a, x + 11, y + 2, w - 11, 15, a->colors[p], "%s", name);
                continue;
            }
            unsigned first = a->ui.count;
            rect(a, x, y, w, 24, 5, s->nameplateFadeDistance ? 0 : T.top,
                 s->nameplateFadeDistance ? 138 : 217);
            rect(a, x + 6, y + 8, 8, 8, 4, a->colors[p], 255);
            label(a, x + 18, y + 2, w - 23, 15, WHITE, "%s", name);
            if (s->nameplateFadeDistance) {
                float distance = hypotf(actor->at.x - s->eye.x, actor->at.z - s->eye.z);
                float fade = 1 - lc_smooth((distance / s->nameplateFadeDistance - .16f) / 1.04f);
                for (unsigned q = first; q < a->ui.count; q++) {
                    a->ui.quads[q].color[3] *= fade;
                }
            }
        }
    }
    if (*s->abilityLabel) {
        float cx = 741, cy = 393;
        unsigned ink = s->abilityKey == ACTION ? T.accent : 0x5de593;
        rect(a, cx - 34, cy - 34, 68, 68, 34, T.top, 196);
        for (int j = 0; j < 48; j++) {
            float x = 2 * LC_PI * j / 48, next = 2 * LC_PI * (j + 1) / 48;
            line(a, cx + 30 * sinf(x), cy - 30 * cosf(x), cx + 30 * sinf(next), cy - 30 * cosf(next), 3,
                 j < 48 * s->ability ? ink : WHITE, j < 48 * s->ability ? 255 : 46);
        }
        const char *hint = action_hint(a, s->abilityKey);
        centered_hint(a, hint, cx, cy, 50, WHITE);
        float w = fw_ui_text_width(FW_UI_BODY, 14, 0, s->abilityLabel);
        rect(a, cx - w / 2 - 7, cy + 37, w + 14, 23, 4, T.top, 222);
        centered_hint(a, s->abilityLabel, cx, cy + 48.5f, w + 2, ink);
    }
    if (s->capacity && a->screen == LIVE) {
        unsigned n = s->capacity < 12 ? s->capacity : 12;
        float x = 640 - 19 * n;
        rect(a, x - 18, 642, n * 38 + 32, 60, 9, T.top, 232);
        for (unsigned j = 0; j < n; j++) {
            float width = j < s->charges ? 1 : j == s->charges ? s->refill : 0;
            rect(a, x + j * 38, 658, 32, 10, 3, T.panel, 255);
            if (width > 0) {
                rect(a, x + j * 38, 658, width * 32, 10, 3, j < s->charges ? T.second : WHITE, 255);
            }
        }
        rect(a, x, 682, n * 38 - 6, 5, 2, T.panel, 255);
        if (s->meter > 0) {
            rect(a, x, 682, (n * 38 - 6) * s->meter, 5, 2, T.accent, 255);
        }
    }
}
/* Guide/overlay primitives are axis-aligned glyphs, images and flat rectangles.
 * Crop their geometry and atlas coordinates together; layout remains unchanged. */
static void clip_content(fw_ui_canvas_t *ui, unsigned first, LcRect bounds) {
    unsigned count = ui->count;
    ui->count = first;
    for (unsigned k = first; k < count; ++k) {
        fw_ui_quad_t q = ui->quads[k];
        fw_ui_rect_t r = q.rect;
        float x = fmaxf(r.x, bounds.x), y = fmaxf(r.y, bounds.y);
        float right = fminf(r.x + r.w, bounds.x + bounds.w);
        float bottom = fminf(r.y + r.h, bounds.y + bounds.h);
        if (!(right > x && bottom > y && r.w > 0 && r.h > 0)) {
            continue;
        }
        q.rect = (fw_ui_rect_t){x, y, right - x, bottom - y};
        q.uv.x += q.uv.w * (x - r.x) / r.w;
        q.uv.y += q.uv.h * (y - r.y) / r.h;
        q.uv.w *= q.rect.w / r.w;
        q.uv.h *= q.rect.h / r.h;
        ui->quads[ui->count++] = q;
    }
}
static float guide_text(App *a, float x, float y, float width, float size, unsigned color, const char *text,
                        float top, float bottom) {
    unsigned first = a->ui.count;
    char line[512];
    size_t used = 0;
    while (*text) {
        const char *end = text;
        while (*end && *end != ' ' && *end != '\n') {
            ++end;
        }
        size_t length = (size_t)(end - text);
        if (used && (used + length + 2 >= sizeof line ||
                     fw_ui_text_width(FW_UI_BODY, size, 0, line) + length * size * .56f > width)) {
            if (y + size * 2 > top && y - size < bottom) {
                label(a, x, y, width, size, color, "%s", line);
            }
            y += size + 8;
            used = 0;
        }
        size_t copy = length < sizeof line - used - 2 ? length : sizeof line - used - 2;
        memcpy(line + used, text, copy);
        used += copy;
        line[used] = 0;
        text = end;
        if (*text == '\n') {
            if (y + size * 2 > top && y - size < bottom) {
                label(a, x, y, width, size, color, "%s", line);
            }
            y += size + 8;
            used = 0;
            ++text;
        } else if (*text == ' ') {
            line[used++] = ' ';
            line[used] = 0;
            ++text;
        }
    }
    if (used) {
        if (y + size * 2 > top && y - size < bottom) {
            label(a, x, y, width, size, color, "%s", line);
        }
        y += size + 8;
    }
    clip_content(&a->ui, first, (LcRect){x, top, width, bottom - top});
    return y;
}
static bool hud_image(App *a, const char *id, LcRect box, float opacity, unsigned color, unsigned tile) {
    Item *i = current(a);
    if (!i || !i->pregameAtlas) {
        return false;
    }
    for (unsigned k = 0; k < i->imageCount; ++k) {
        if (!strcmp(id, i->images[k])) {
            float aspect = i->imageAspect[k];
            if (aspect <= 0) {
                return false;
            }
            float sw = fminf(512, 512 * aspect), sh = sw / aspect;
            bool fit = !tile;
            unsigned grid = tile >> 8, frame = tile & 255;
            float u = (k % 4) * 512, v = (k / 4) * 512;
            if (grid > 1 && grid <= 16 && frame < grid * grid) {
                sw = floorf(sw / grid);
                sh = floorf(sh / grid);
                u += (frame % grid) * sw;
                v += (frame / grid) * sh;
            }
            float w = fit ? fminf(box.w, box.h * aspect) : box.w, h = fit ? w / aspect : box.h;
            return fw_ui_image(&a->ui,
                               (fw_ui_rect_t){box.x + (box.w - w) / 2, box.y + (box.h - h) / 2, w, h},
                               (fw_ui_rect_t){u, v, sw, sh},
                               rgba(color, (int)(255 * lc_clamp(opacity, 0, 1))), FW_UI_FLAT_IMAGE);
        }
    }
    return false;
}
static bool guide_image(App *a, const char *id, LcRect box, float opacity) {
    return hud_image(a, id, box, opacity, 0xffffff, 0);
}
static void sprite_layer(App *a, LcRect area, float sx, float sy) {
    const Item *item = current(a);
    const LcSprites *layer = &a->scene.sprites;
    if (!item || !item->pregameAtlas || !memchr(layer->image, 0, sizeof layer->image)) {
        return;
    }
    unsigned slot = 0;
    while (slot < item->imageCount && strcmp(item->images[slot], layer->image)) {
        slot++;
    }
    if (slot == item->imageCount || item->imageAspect[slot] <= 0) {
        return;
    }
    for (unsigned k = 0; k < layer->count && k < LC_SPRITES; k++) {
        const LcSprite *p = &layer->items[k];
        if (p->u + p->sw > 512 || p->v + p->sh > 512 || p->w <= 0 || p->h <= 0) {
            continue;
        }
        fw_ui_image(&a->ui,
                    (fw_ui_rect_t){area.x + p->x * (sx / 4), area.y + p->y * (sy / 4), p->w * (sx / 4),
                                   p->h * (sy / 4)},
                    (fw_ui_rect_t){(slot % 4) * 512 + p->u, (slot / 4) * 512 + p->v, p->sw, p->sh},
                    rgba(p->rgb, p->rgb >> 24), FW_UI_FLAT_IMAGE);
    }
}
static void canvas_label(App *a, const LcInk *p, float x, float y, float w, float size, const char *text) {
    if (p->kind == LC_INK_CENTER_NAME || p->kind == LC_INK_CENTER) {
        float width = fw_ui_text_width(size > 21 ? FW_UI_HEADING : FW_UI_BODY, size, 0, text);
        x += fmaxf(w - width, 0) * .5f;
    }
    unsigned first = a->ui.count;
    label(a, x, y, w, size, p->color, "%s", text);
    if (p->alpha < 255) {
        for (unsigned i = first; i < a->ui.count; i++) {
            uint8_t *alpha = &a->ui.quads[i].color[3];
            *alpha = (uint8_t)((*alpha * p->alpha + 127) / 255);
        }
    }
}
static void plot_line(App *a, const LcStroke *p, float x, float y, float u, float v, float width,
                      int alpha) {
    unsigned first = a->ui.count;
    line(a, x, y, u, v, width, p->rgb, alpha);
    // Fieldwork lines are capsules. Cut their extensions back to the actual
    // endpoints for joined strokes, including the halo, keeping shader AA.
    if ((p->rgb & LC_FLUSH_ENDS) && a->ui.count > first) {
        fw_ui_quad_t *q = a->ui.quads + first;
        q->rect.x += width * .5f;
        q->rect.w = fmaxf(.01f, q->rect.w - width);
        q->radius = .001f;
    }
}
static void game_canvas(App *a, LcRect area) {
    const LcCanvas *c = &a->scene.canvas;
    const LcPlot *plot = &a->scene.plot;
    if (!c->count && !plot->count && !a->scene.spriteLayer) {
        return;
    }
    float sx = area.w / 1280, sy = area.h / 720, scale = fminf(sx, sy);
    unsigned start = a->ui.count;
    if (plot->background) {
        unsigned veil = plot->background >> 24;
        rect(a, area.x, area.y, area.w, area.h, 0, plot->background, veil ? veil : 255);
    }
    if (a->scene.spriteLayer) {
        sprite_layer(a, area, sx, sy);
    } else {
        // Expand repeated line art only in the renderer, as for radial props.
        unsigned sectors = a->scene.plotSectors;
        if (sectors < 2 || sectors > 32 || plot->count > LC_RADIAL_LIMIT / sectors) {
            sectors = 1;
        }
        for (unsigned j = 0; j < sectors; j++) {
            float angle = 2 * LC_PI * j / sectors;
            for (unsigned k = 0; k < plot->count && k < LC_STROKES; k++) {
                const LcStroke *p = plot->strokes + k;
                LcXZ from = lc_rotate((LcXZ){p->x / 8.f - 640, p->y / 8.f - 360}, angle);
                LcXZ to = lc_rotate((LcXZ){p->u / 8.f - 640, p->v / 8.f - 360}, angle);
                float x = area.x + (640 + from.x) * sx, y = area.y + (360 + from.z) * sy;
                float x2 = area.x + (640 + to.x) * sx, y2 = area.y + (360 + to.z) * sy;
                float width = fmaxf(.7f, p->weight * (scale / 16));
                if (p->glow) {
                    plot_line(a, p, x, y, x2, y2, width + 6 * scale, p->glow / 3);
                    plot_line(a, p, x, y, x2, y2, width + 2.5f * scale, p->glow);
                }
                plot_line(a, p, x, y, x2, y2, width, p->alpha);
            }
        }
    }
    for (unsigned k = 0; k < c->count && k < sizeof c->ink / sizeof *c->ink; k++) {
        const LcInk *p = &c->ink[k];
        float x = area.x + p->x * sx, y = area.y + p->y * sy, w = p->w * sx, h = p->h * sy,
              size = p->size * scale;
        if (!isfinite(x + y + w + h + size) || size < 0) {
            continue;
        }
        if (p->kind == LC_INK_LINE) {
            line(a, x, y, area.x + w, area.y + h, size, p->color, p->alpha);
        } else if (p->kind == LC_INK_RECT) {
            rect(a, x, y, w, h, size, p->color, p->alpha);
        } else if (p->kind == LC_INK_NAME || p->kind == LC_INK_CENTER_NAME) {
            if (p->offset < a->round.count && p->offset < LC_PLAYERS) {
                canvas_label(a, p, x, y, w, size, player(a, p->offset));
            }
        } else if (p->offset < sizeof c->strings &&
                   memchr(c->strings + p->offset, 0, sizeof c->strings - p->offset)) {
            const char *str = c->strings + p->offset;
            if (p->kind == LC_INK_IMAGE) {
                hud_image(a, str, (LcRect){x, y, w, h}, p->alpha / 255.f, p->color,
                          (unsigned)lc_clamp(p->size, 0, 4351));
            } else if (p->kind == LC_INK_TEXT || p->kind == LC_INK_CENTER) {
                canvas_label(a, p, x, y, w, size, str);
            }
        }
    }
    clip_content(&a->ui, start, area);
}
static void presentation_overlay(App *a, LcRect area) {
    LcPresentationOverlay *o = &a->prep.overlay;
    for (unsigned k = 0; k < o->count && k < LC_OVERLAY_ITEMS; ++k) {
        LcOverlayItem *item = &o->items[k];
        LcRect r = {area.x + item->rect.x * area.w, area.y + item->rect.y * area.h, item->rect.w * area.w,
                    item->rect.h * area.h};
        if (!isfinite(r.x) || !isfinite(r.y) || !isfinite(r.w) || !isfinite(r.h) || r.w <= 0 || r.h <= 0 ||
            r.x + r.w <= area.x || r.y + r.h <= area.y || r.x >= area.x + area.w ||
            r.y >= area.y + area.h) {
            continue;
        }
        unsigned first = a->ui.count;
        if (item->kind == LC_OVERLAY_IMAGE) {
            guide_image(a, item->image, r, item->opacity);
        } else if (item->kind == LC_OVERLAY_RECT) {
            rect(a, r.x, r.y, r.w, r.h, 0, item->color, (int)(255 * lc_clamp(item->opacity, 0, 1)));
        } else {
            guide_text(a, r.x, r.y, r.w, lc_clamp(item->size, 10, 80) * (area.h / 720),
                       item->color ? item->color : WHITE, item->text, r.y, r.y + r.h);
            for (unsigned n = first; n < a->ui.count; ++n) {
                a->ui.quads[n].color[3] *= lc_clamp(item->opacity, 0, 1);
            }
        }
        clip_content(&a->ui, first, area);
    }
}
/* World overlays fill the render surface. Navigation keeps its safe 16:9 area. */
static LcRect presentation_area(const App *a) {
    float factor = a->scale / a->ui.scale;
    return (LcRect){-a->xoff / factor, -a->yoff / factor, a->ui.width / factor, a->ui.height / factor};
}
static void scene_reticle(App *a, LcRect area, bool embedded) {
    const LcScene *s = &a->scene;
    if (!s->reticle) {
        return;
    }
    float x = s->customReticle ? area.x + s->reticleX * area.w : embedded ? area.x + area.w / 2 : 640;
    float y = s->customReticle ? area.y + s->reticleY * area.h
              : embedded       ? area.y + area.h * (232.f / 720)
                               : 232;
    float scale = embedded ? area.h / 720 : 1;
    for (int sign = -1; sign <= 1; sign += 2) {
        LcRect strokes[] = {{x + (sign * 10 - 6) * scale, y - scale, 12 * scale, 2 * scale},
                            {x - scale, y + (sign * 10 - 6) * scale, 2 * scale, 12 * scale}};
        for (unsigned k = 0; k < ARRAY(strokes); ++k) {
            LcRect r = strokes[k];
            float left = fmaxf(r.x, area.x), top = fmaxf(r.y, area.y);
            float right = fminf(r.x + r.w, area.x + area.w);
            float bottom = fminf(r.y + r.h, area.y + area.h);
            if (right > left && bottom > top) {
                rect(a, left, top, right - left, bottom - top, scale, WHITE, 240);
            }
        }
    }
}
static void countdown_overlay(App *a) {
    const PrepFlow *f = &a->prep.flow;
    if (a->screen != COUNTDOWN || f->age < f->countdown_start || f->age >= f->countdown_start + 3) {
        return;
    }
    int digit = (int)ceil(3 - (f->age - f->countdown_start));
    // Outline the digit itself for contrast. Leave the scene visible through the ring.
    for (int j = 0; j < 96; ++j) {
        float x = 2 * LC_PI * j / 96, next = 2 * LC_PI * (j + 1) / 96;
        line(a, 640 + 80 * sinf(x), 339 - 80 * cosf(x), 640 + 80 * sinf(next), 339 - 80 * cosf(next), 3,
             T.accent, 224);
    }
    fw_ui_rect_t src = {192, (digit - 1) * 192, 192, 192};
    if (a->countdownArt) {
        for (int k = 0; k < 8; ++k) {
            float t = k * LC_PI / 4;
            fw_ui_stamp(&a->ui, (fw_ui_rect_t){576 + 2 * cosf(t), 276 + 2 * sinf(t), 128, 128}, src,
                        rgba(T.top, 102));
        }
    }
    if (!a->countdownArt ||
        !fw_ui_stamp(&a->ui, (fw_ui_rect_t){576, 275, 128, 128}, src, rgba(T.accent, 255))) {
        char text[4];
        SET(text, "%d", digit);
        float width = fw_ui_text_width(FW_UI_HEADING, 86, 0, text);
        label(a, 640 - width / 2, 288, width, 86, T.accent, "%s", text);
    }
}
static void tutorial_screen(App *a) {
    Item *i = current(a);
    PregameHost *p = &a->prep;
    bool practice = i->game->practice.mode != LC_NO_PRACTICE;
    float contentWidth = practice ? 541 : 1136;
    if (!practice) {
        backdrop(a);
    } else {
        // The embedded scene is already under the UI. Leave its full
        // 16:9 rectangle clear, including when the guide is scrolled.
        LcRect v = p->viewport;
        rect(a, 0, 0, v.x, 720, 0, T.panel, 255);
        rect(a, v.x, 0, 1280 - v.x, v.y, 0, T.panel, 255);
        rect(a, v.x, v.y + v.h, 1280 - v.x, 720 - v.y - v.h, 0, T.panel, 255);
        rect(a, v.x + v.w, v.y, 1280 - v.x - v.w, v.h, 0, T.panel, 255);
        line(a, 621, 132, 621, 599, 1, WHITE, 42);
    }
    heading(a, i->title);
    label(a, 48, 127, 388, 23, T.accent, "How to play");
    if (!a->party) {
        label(a, 883, 45, 130, 18, WHITE, "Bot rivals");
        button(a, 1022, 38, 42, 42, BOTS, -1, false, "");
        label(a, 1080, 46, 34, 19, T.accent, "%d", a->bots);
        button(a, 1120, 38, 42, 42, BOTS, 1, false, "");
    }
    if (p->loading.state != LC_LOAD_READY || p->context.resources != LC_LOAD_READY) {
        const char *status = p->context.resources == LC_LOAD_FAILED
                                 ? "Audio loading failed. Start to retry."
                             : *p->loading.reason ? p->loading.reason
                                                  : "Loading preparation resources...";
        label(a, 48, 153, contentWidth, 14, T.accent, "%s", status);
    }
    fw_ui_scroll_t *scroll = &p->guideScroll;
    float top = 172, bottom = 596;
    fw_ui_rect_t view = {40, top, contentWidth + 26, bottom - top};
    float offset =
        fw_ui_scroll_update(scroll, view, scroll->limit + view.h, a->ui.time_ms, a->profile.reducedMotion);
    unsigned firstQuad = a->ui.count, firstItem = a->widgets.count;
    float y =
        guide_text(a, 48, top - offset, contentWidth, 21, WHITE, p->guide.objective, top, bottom) + 18;
    for (unsigned k = 0; k < p->guide.count; ++k) {
        LcGuideBlock *b = &p->guide.blocks[k];
        if (b->kind == LC_GUIDE_IMAGE || (b->kind == LC_GUIDE_CARD && *b->image)) {
            if (y + 200 > top && y < bottom) {
                unsigned first = a->ui.count;
                guide_image(a, b->image, (LcRect){40, y, contentWidth, 200}, 1);
                clip_content(&a->ui, first, (LcRect){40, top, contentWidth, bottom - top});
            }
            y += 212;
        }
        if (b->kind == LC_GUIDE_CONTROL) {
            char keys[384];
            control_prompt(a, b->binding, keys, sizeof keys);
            static const char *gestures[] = {"Press", "Hold", "Release", "Together", "Either"};
            char prompt[512];
            SET(prompt, "%s  %s", gestures[b->gesture <= LC_GESTURE_ALTERNATIVES ? b->gesture : 0], keys);
            if (y + 33 > top && y < bottom) {
                rect(a, 48, y, 129, 32, 6, T.accent, 32);
                label(a, 58, y + 5, 109, 17, T.accent, "%s", prompt);
            }
            y = fmaxf(y + 34,
                      guide_text(a, 192, y + 3, contentWidth - 144, 18, WHITE, b->text, top, bottom));
        } else {
            y = guide_text(a, 48, y, contentWidth, b->kind == LC_GUIDE_HEADING ? 22 : 18,
                           b->kind == LC_GUIDE_HEADING ? T.accent : WHITE, b->text, top, bottom);
        }
        if (b->kind == LC_GUIDE_CARD || b->kind == LC_GUIDE_CHOICE || b->kind == LC_GUIDE_NUMBER) {
            if (y + 40 > top && y < bottom) {
                if (b->kind == LC_GUIDE_NUMBER) {
                    label(a, 108, y + 3, 150, 20, b->disabled ? T.second : WHITE, "%g", b->value);
                    if (!b->disabled) {
                        button(a, 40, y, 48, 38, GUIDE_CHANGE, (int)k * 2, false, "-");
                        button(a, 270, y, 48, 38, GUIDE_CHANGE, (int)k * 2 + 1, false, "+");
                    }
                } else if (b->disabled) {
                    label(a, 40, y + 3, 280, 20, T.second, "%s",
                          b->kind == LC_GUIDE_CHOICE
                              ? (b->selected ? "Selected (locked)" : "Not selected (locked)")
                              : "Details unavailable");
                } else {
                    button(a, 40, y, 280, 38, GUIDE, (int)k, b->selected,
                           b->kind == LC_GUIDE_CARD ? "Details"
                           : b->selected            ? "Selected"
                                                    : "Select");
                }
            }
            y += 48;
        }
        if ((int)k == p->guideDetail || b->kind != LC_GUIDE_CARD) {
            y = guide_text(a, 40, y, contentWidth, 16, T.second, b->detail, top, bottom);
        }
        y += 16;
    }
    fw_ui_scroll_update(scroll, view, y + offset - top, a->ui.time_ms, a->profile.reducedMotion);
    fw_ui_scroll_clip(scroll, &a->ui, firstQuad, &a->widgets, firstItem);
    fw_ui_scrollbar(&a->ui, scroll);
    line(a, 48, 616, 1232, 616, 1, WHITE, 45);
    if (practice) {
        label(a, 646, 127, 260, 23, T.accent, "Practice");
        label(a, 646, 164, 575, 16, MUTED, "%s",
              p->focused ? "Press Esc to return to the instructions"
                         : "Click the preview to try the controls");
        game_canvas(a, p->viewport);
        presentation_overlay(a, p->viewport);
        scene_reticle(a, p->viewport, true);
        label(a, 646, 552, 594, 18, WHITE, "%s", a->scene.hud);
        button(a, 646, 632, 240, 52, PRACTICE, 0, p->focused, p->focused ? "End practice" : "Try controls");
    }
    if (a->onlineMode && i->game->network.playable) {
        button(a, 902, 632, 158, 52, ONLINE_HOST, 0, true, "Host online");
        button(a, 1074, 632, 158, 52, ONLINE_JOIN, 0, false, "Join online");
    } else {
        button(a, 912, 632, 320, 52, START, 0, true, "Start round");
    }
    if (a->notice_count) {
        label(a, 646, 698, 594, 14, T.accent, "%s", a->notice);
    }
}

static void online_room(App *a) {
    const LcOnlineStatus *s = lc_online_status(a->online);
    if (!s) return;
    heading(a, current(a)->title);
    fw_net_stats_t stats = fw_net_session_telemetry(lc_online_transport(a->online));
    const char *code = fw_net_room_name(lc_online_transport(a->online));
    label(a, 65, 128, 1110, 23, T.accent, "%s  /  %s", s->host ? "Hosting" : "Joining",
        *code ? code : online_destination());
    label(a, 65, 170, 1110, 19, WHITE, "%s", current(a)->instructions);
    char prompt[384]; control_prompt(a, current(a)->controls, prompt, sizeof prompt);
    label(a, 65, 204, 1110, 18, T.second, "%s", prompt);
    fw_players_t *players = lc_online_players(a->online);
    const fw_player_t *self = fw_player_local(players);
    for (unsigned k = 0; k < players->capacity; ++k) {
        const fw_player_t *p = fw_player_at(&players->roster, k);
        if (!p) continue;
        float x = 70 + (k / 10) * 595, y = 258 + (k % 10) * 28;
        label(a, x, y, 382, 18, WHITE, "%s%s", fw_name_text(&p->name),
            self && p->id == self->id ? " (you)" : "");
        label(a, x + 390, y, 165, 17, T.accent, "%s", p->flags & FW_PLAYER_RESERVED ? "Reconnecting" :
            s->phase == LC_ON_LOADING ? (s->loaded & (1u << k) ? "Loaded" : "Loading") :
            s->ready & (1u << k) ? "Ready" : "Not ready");
    }
    const char *message = s->phase == LC_ON_FAILED ? s->reason :
        stats.state == FW_NET_RECONNECTING ? "Reconnecting to the room…" :
        !self || (!s->host && !s->connected) ? "Connecting…" :
        a->prep.context.resources != LC_LOAD_READY ? "Loading local resources…" :
        s->phase == LC_ON_LOADING ? "Waiting for every player to load the round" :
        s->phase == LC_ON_LOBBY ? "Ready up. The host starts once everyone is ready." : "Synchronizing round…";
    label(a, 65, 554, 1130, 20, T.accent, "%s", message);
    if (s->phase == LC_ON_LOBBY && self && a->prep.context.resources == LC_LOAD_READY) {
        button(a, 65, 610, 270, 55, ONLINE_READY, 0, true,
            s->ready & (1u << self->slot) ? "Not ready" : "Ready");
        if (s->host && s->can_start) button(a, 365, 610, 270, 55, ONLINE_START, 0, true, "Start round");
    }
    button(a, 935, 610, 280, 55, EXIT_HOME, 0, false, "Leave room");
}
static void screens(App *a) {
    int n = a->profile.unlocked;
    switch (a->screen) {
    case ONLINE_ROOM:
        online_room(a);
        break;
    case STUDIO:
        break;
    case HOME:
        home(a);
        break;
    case CLOSET:
        closet(a);
        break;
    case OPTIONS:
        settings(a);
        break;
    case BROWSE:
        heading(a, a->party ? "Choose the party pool" : "Quick Play");
        refresh_icon(a);
        catalog_grid(a);
        if (a->party) {
            button(a, 945, 621, 276, 54, PLAY, 0, true, "Party setup");
        }
        if (a->notice_count || !a->total || a->clock < a->refreshUntil) {
            label(a, 303, 637, 627, 17, T.accent, "%s", a->notice);
        }
        break;
    case SETUP:
        heading(a, "Party setup");
        for (int j = 0; j < 4; j++) {
            int codes[] = {BOTS, TARGET, MODE, REMATCH};
            const char *names[] = {"Bot rivals", "Wins needed", "Game selection", "Rematches"};
            int y = 169 + j * 82;
            label(a, 204, y, 233, 25, WHITE, "%s", names[j]);
            button(a, 534, y, 54, 46, codes[j], -1, false, "-");
            button(a, 983, y, 54, 46, codes[j], 1, false, "+");
            if (j < 2) {
                label(a, 648, y + 5, 270, 22, T.second, "%d", j ? a->target : a->bots);
            } else {
                label(a, 628, y + 5, 330, 22, T.second, "%s",
                      j == 2       ? modes[a->mode]
                      : a->rematch ? "Allowed"
                                   : "Off");
            }
        }
        button(a, 532, 531, 507, 65, PLAY, 1, true, "How to play");
        if (a->notice_count) {
            label(a, 290, 637, 849, 18, T.accent, "%s", a->notice);
        }
        break;
    case HOW:
        tutorial_screen(a);
        break;
    case LIVE:
    case COUNTDOWN:
        if (a->screen == COUNTDOWN && a->intro) {
            presentation_overlay(a, presentation_area(a));
            unsigned votes = 0;
            for (unsigned k = 0; k < a->prep.flow.eligible_count; ++k) {
                votes += prep_voted(&a->prep.flow, a->prep.flow.eligible[k]);
            }
            char skipLabel[64];
            SET(skipLabel, "Skip  %u / %u", votes, prep_required(&a->prep.flow));
            countdown_overlay(a);
        if (a->online && fw_net_session_telemetry(lc_online_transport(a->online)).state == FW_NET_RECONNECTING)
            label(a, 480, 30, 600, 24, T.accent, "Reconnecting… controls are neutral");
            button(a, 1000, 630, 224, 48, SKIP, 0, false, skipLabel);
            break;
        }
        if (!a->scene.minimalHud || a->showStatus) {
            float w = a->scene.boardView ? 219 : 405;
            rect(a, 25, 23, w + 39, 78, 8, T.top, 226);
            label(a, 43, 28, w + 3, 23, WHITE, "%s", a->scene.hud);
            label(a, 44, 59, w - 3, 16, T.second, "%s", a->scene.detail);
            rect(a, 44, 88, w, 4, 2, T.panel, 255);
            if (a->scene.meter > 0) {
                rect(a, 44, 88, a->scene.meter * w, 4, 2, T.accent, 255);
            }
        }
        if (*a->scene.vitalityLabel) {
            float fraction = lc_clamp(a->scene.vitality, 0, 1);
            rect(a, 36, 623, 226, 62, 8, T.top, 226);
            label(a, 52, 631, 196, 18, WHITE, "%s    %.0f%%", a->scene.vitalityLabel,
                  ceilf(100 * fraction));
            rect(a, 52, 662, 194, 7, 3, WHITE, 52);
            if (fraction > 0) {
                rect(a, 52, 662, 194 * fraction, 7, 3, 0xff545c, 255);
            }
        }
        if (*a->scene.itemLabel) {
            rect(a, 948, 609, 296, 77, 8, T.top, 235);
            label(a, 966, 613, 255, 23, WHITE, "%s", a->scene.itemLabel);
            if (!a->scene.itemUnavailable) {
                const char *hint = action_hint(a, a->scene.itemAction);
                if (*hint) {
                    label(a, 966, 646, 255, 16, T.accent, "%s to use", hint);
                } else if (!a->scene.itemAction) {
                    label(a, 966, 646, 255, 16, T.accent, "Click to use");
                }
            }
        }
        scene_reticle(a, presentation_area(a), false);
        if (a->screen == COUNTDOWN) {
            presentation_overlay(a, presentation_area(a));
        }
        countdown_overlay(a);
        if (a->screen == LIVE && current(a)->input.look == LOOK_CAPTURED && !a->scene.freeCursor) {
            rect(a, 1110, 35, 136, 40, 6, T.top, 223);
            label(a, 1123, 43, 116, 17, WHITE, "Esc    Pause");
        } else {
            button(a, 1125, 35, 112, 43, PAUSE, 0, false, a->online ? "Menu" : "Pause");
        }
        break;
    case PAUSED: {
        // Board games also draw in the UI pass. Dim them after that pass.
        LcRect area = presentation_area(a);
        rect(a, area.x, area.y, area.w, area.h, 0, 0x05050a, 142);
        frame_panel(a, 406, 125, 468, 432);
        const float width = 368, x = 640 - width * .5f;
        if (a->profile.theme != 3 || !type_line(a, "Paused", 0, x, 195, width, 48, 0xffda85, true, true)) {
            float w = fw_ui_text_width(FW_UI_HEADING, 48, 0, "Paused");
            label(a, 640 - w * .5f, 166, width, 48, WHITE, "Paused");
        }
        button(a, x, 270, width, 64, RESUME, 0, true, "Resume");
        if (a->online) label(a, x, 230, 620, 18, T.accent, "The online round continues");
        button(a, x, 358, width, 64, SETTINGS, 0, false, "Settings");
        button(a, x, 446, width, 64, EXIT_HOME, 0, false, "Leave match");
        break;
    }
    case PLAYBACK: {
        Highlight *h = a->play < 0 ? &a->best : a->reel + a->play;
        rect(a, 0, 572, 1280, 150, 0, T.top, 230);
        tag(a, 68, 595, a->play < 0 ? "PLAY OF THE GAME" : "PARTY HIGHLIGHTS");
        if (h->hero >= 0 && h->hero <= a->bots) {
            label(a, 68, 630, 940, 30, WHITE, "%s   /   %s", player(a, h->hero), h->label);
        } else {
            label(a, 68, 630, 940, 33, WHITE, "%s", h->label);
        }
        button(a, 1041, 622, 178, 53, SKIP, 0, true, "Skip");
        break;
    }
    case RESULT:
    case CHAMPION:
        results_screen(a);
        break;
    case BALLOT:
        label(a, 167, 64, 857, 49, T.accent, a->choices == 1 ? "Up next" : "Cast your vote");
        tag(a, 171, 145, "ONE TICKET PER PLAYER");
        for (int j = 0; j < a->choices; j++) {
            int index = a->ballot[j];
            button(a, 170, 212 + j * 79, 575, 62, VOTE, j, j == 0,
                   index < 0 ? "Random game" : a->items[index].title);
        }
        ballot_roster(a, 853, 152);
        break;
    case AWARDS:
        heading(a, "Achievements");
        pages(a, n, 6, 631);
        if (!n) {
            label(a, 82, 188, 942, 23, WHITE, "Earn a round badge to unlock your first achievement.");
        }
        for (int j = 0; j < 6 && a->page * 6 + j < n; j++) {
            int k = a->page * 6 + j;
            rect(a, 60, 127 + j * 79, 1150, 70, 10, T.panel, 245);
            fw_ui_icon(&a->ui, FW_UI_ICON_CHECK, 78, 145 + j * 79, 29, rgba(T.second, 255));
            label(a, 122, 145 + j * 79, 295, 22, T.accent, "%s", a->profile.award[k].title);
            label(a, 445, 148 + j * 79, 713, 18, WHITE, "%s", a->profile.award[k].description);
        }
        break;
    }
}
static void menu_pointer(fw_game_t *g) {
    App *a = g->state;
    bool show = a->menuArt && a->profile.theme == 3 && a->pointerActive && a->screen != STUDIO &&
                !in_playground(a) && a->screen != LIVE && a->screen != PLAYBACK;
    // Only opt-in games own the pointer. Never change device state in scripted tests.
    if (!a->testing) {
        bool requested = (a->screen == LIVE || (a->screen == HOW && a->prep.focused)) && current(a) &&
                         current(a)->input.look == LOOK_CAPTURED && !a->scene.freeCursor && !a->inputLost &&
                         fw_window_focused(g->window);
        if ((requested || a->gameplayCapture) && requested != fw_window_captured(g->window)) {
            fw_window_capture(g->window, requested);
        }
        a->gameplayCapture = requested && fw_window_captured(g->window);
        show =
            show && fw_window_focused(g->window) && SDL_GetMouseFocus() && !fw_window_captured(g->window);
        if (show != a->handCursor) {
            if (show) {
                a->handCursor = SDL_CursorVisible() && SDL_HideCursor();
            } else if (SDL_ShowCursor()) {
                a->handCursor = false;
            }
        }
        show = show && a->handCursor;
    }
    if (show) {
        float x = a->mouseX, y = a->mouseY;
        for (int k = 9; k > 0; k--) {
            float r = k * 1.7f;
            rect(a, x - r, y - r, 2 * r, 2 * r, r, 0xffb326, 7);
        }
        fw_ui_image(&a->ui, (fw_ui_rect_t){x - 3.764f, y - 21.065f, 48, 72},
                    (fw_ui_rect_t){1712, 914, 192, 288}, 0xffffffff, FW_UI_FLAT_IMAGE);
        sparkle(a, x, y, 4, a->profile.reducedMotion ? 0 : a->clock * (1.6f / RATE), 0xfffac0, 255);
    }
}

void overlay(fw_game_t *g, const fw_view_t *v, const fw_scene_draw_t *s, fw_frame_overlay_t *out) {
    (void)v;
    (void)s;
    App *a = g->state;
    if (a->artworkDirty && (a->scripted || fw_window_focused(g->window))) {
        memset(a->covers, 0, sizeof a->covers);
        load_digits(g);
        a->artworkDirty = false;
    }
    preparation_atlas(g);
    fw_ui_canvas_t *u = &a->ui;
    fw_game_ui_begin_workspace(g, u);
    fw_renderer_ui_light(
        g->renderer,
        a->profile.reducedMotion ? u->width * .45f : (a->mouseX * a->scale + a->xoff) / u->scale,
        a->profile.reducedMotion ? u->height * .28f : (a->mouseY * a->scale + a->yoff) / u->scale);
    theme_roles(a);
    fw_ui_widgets_begin(&a->widgets, u);
    float factor = fminf(u->width / 1280, u->height / 720);
    a->scale = u->scale * factor;
    a->widgets.scale = a->scale;
    a->xoff = (u->width - 1280 * factor) * .5f;
    a->yoff = (u->height - 720 * factor) * .5f;
    if (a->screen != HOW && a->screen != CLOSET && a->screen != COUNTDOWN && a->screen != LIVE &&
        a->screen != PLAYBACK && a->screen != STUDIO && a->screen != PAUSED) {
        backdrop(a);
    }
    if (a->scripted && getenv("LC_COVER") && a->screen == LIVE) {
        // Clean offscreen game frame for the library card.
    } else if (in_playground(a)) {
        playground_overlay(a, v, factor);
    } else if (a->screen == STUDIO) {
        studio_overlay(a, v, factor);
    } else {
        if (a->screen == LIVE || a->screen == PLAYBACK || a->screen == COUNTDOWN || a->screen == PAUSED) {
            game_canvas(a, presentation_area(a));
        }
        if (a->screen == LIVE) {
            play_labels(a, v, factor);
        }
        screens(a);
    }
    fw_ui_widgets_end(&a->widgets);
    menu_pointer(g);
    for (unsigned j = 0; j < u->count; j++) {
        fw_ui_quad_t *q = u->quads + j;
        q->rect.x = q->rect.x * factor + a->xoff;
        q->rect.y = q->rect.y * factor + a->yoff;
        q->rect.w *= factor;
        q->rect.h *= factor;
        q->radius *= factor;
        if (q->clip_top) {
            q->clip_top = (uint16_t)roundf(q->clip_top * factor + a->yoff);
        }
        if (q->clip_bottom) {
            q->clip_bottom = q->clip_bottom * factor + a->yoff;
        }
    }
    a->xoff *= u->scale;
    a->yoff *= u->scale;
    out->ui = u;
    preparation_post(g, v, out);
    if (a->scripted || online_capture_pending(a)) {
        fw_renderer_capture_next(g->renderer, true);
    }
}

static bool end_name(fw_game_t *g, bool accept) {
    App *a = g->state;
    if (!a->editing) {
        return true;
    }
    if (accept) {
        fw_player_name_t name;
        if (check_name(a, &name)) {
            return false;
        }
        memcpy(a->profile.name, name.text, strlen(name.text) + 1);
    }
    name_input(g, NULL);
    a->editing = false;
    return true;
}
static void act(fw_game_t *g, int code, int arg) {
    App *a = g->state;
    Profile *p = &a->profile;
    if (code != NAME && !end_name(g, true)) {
        return;
    }
    switch (code) {
    case ONLINE_HOST:
    case ONLINE_JOIN:
        online_open_app(g, a->current, code == ONLINE_HOST);
        break;
    case ONLINE_READY:
    case ONLINE_START:
        online_action(g, code == ONLINE_START);
        break;
    case OPEN_STUDIO:
        studio_open(g);
        break;
    case BACK:
        if (a->screen == OPTIONS) {
            save(a);
            a->screen = a->previous;
            a->rebind = -1;
        } else if (a->screen == CLOSET) {
            save(a);
            leave(g);
        } else if (a->screen == HOW && !a->party) {
            PrepSession session = a->prep.session;
            leave(g);
            a->prep.session = session;
            a->screen = BROWSE;
        } else if (a->screen == SETUP) {
            a->screen = BROWSE;
        } else if (a->screen == PLAYBACK) {
            skip(a);
        } else if (a->screen == LIVE || a->screen == COUNTDOWN) {
            act(g, PAUSE, 0);
        } else if (a->screen == PAUSED) {
            act(g, RESUME, 0);
        } else if (a->screen != HOME) {
            leave(g);
        }
        break;
    case QUICK:
    case PARTY:
        if (a->screen == RESULT) {
            PrepSession session = a->prep.session;
            leave(g);
            a->prep.session = session;
        }
        a->party = code == PARTY;
        a->screen = BROWSE;
        a->page = 0;
        break;
    case REFRESH:
        release(g);
        scan(g);
        a->refreshUntil = a->clock + RATE * 2;
        break;
    case QUIT:
        fprintf(stderr, "Licornus: Quit selected on Home.\n");
        fw_game_exit(g, 0);
        break;
    case WARDROBE:
        a->screen = CLOSET;
        a->preview = -1;
        a->current = -1;
        a->previewView = (Orbit){.zoom = 1};
        preview(g);
        break;
    case ACHIEVEMENTS:
        a->page = 0;
        a->screen = AWARDS;
        break;
    case SETTINGS:
        a->previous = a->screen;
        a->screen = OPTIONS;
        break;
    case SELECT:
        if (arg < 0 || arg >= a->total) {
            break;
        }
        a->catalogFocus = arg;
        if (a->items[arg].error[0]) {
            SET(a->notice, "%s", a->items[arg].error);
            a->notice_count++;
            break;
        }
        if (a->party) {
            a->items[arg].pool = !a->items[arg].pool;
        } else {
            a->current = arg;
            a->bots = lc_clamp(a->bots, a->items[arg].min - 1, a->items[arg].max - 1);
            start(g, arg);
        }
        break;
    case PREV:
    case NEXT:
        a->page = (a->page + arg + 1 + (code == PREV ? -1 : 1)) % (arg + 1);
        break;
    case PLAY:
        if (!arg) {
            a->screen = SETUP;
        } else {
            series(g);
        }
        break;
    case BOTS:
        if (a->screen == HOW && !a->party && current(a)) {
            int count = lc_clamp(a->bots + arg, current(a)->min - 1, current(a)->max - 1);
            if (count != a->bots) {
                preparation_roster(g, count);
            }
        } else {
            int maximum = 2;
            for (int k = 0; k < a->total; ++k) {
                if (!a->items[k].error[0] && a->items[k].max > maximum) maximum = a->items[k].max;
            }
            a->bots = lc_clamp(a->bots + arg, 1, maximum - 1);
        }
        break;
    case TARGET:
        a->target = lc_clamp(a->target + arg, 1, 25);
        break;
    case MODE:
        a->mode = (a->mode + arg + 3) % 3;
        break;
    case REMATCH:
        a->rematch = !a->rematch;
        break;
    case PRACTICE:
        preparation_focus(a, !a->prep.focused);
        break;
    case GUIDE:
    case GUIDE_CHANGE:
        if (a->screen == HOW) {
            unsigned index = code == GUIDE_CHANGE ? (unsigned)arg / 2 : (unsigned)arg;
            if (index >= a->prep.guide.count) {
                break;
            }
            LcGuideBlock *b = &a->prep.guide.blocks[index];
            if (b->disabled) {
                break;
            }
            if (b->kind == LC_GUIDE_CARD) {
                a->prep.guideDetail = a->prep.guideDetail == (int)index ? -1 : (int)index;
            } else {
                preparation_action(
                    g, b->id,
                    code == GUIDE_CHANGE
                        ? lc_clamp(b->value + ((arg % 2) ? 1 : -1) * (b->increment > 0 ? b->increment : 1),
                                   b->minimum, b->maximum)
                        : b->value);
            }
        }
        break;
    case START:
        countdown(g);
        break;
    case PAUSE:
        pause_game(g, true);
        break;
    case RESUME:
        pause_game(g, false);
        break;
    case REPLAY:
        if (a->online) { online_action(g, true); break; }
        if (a->screen == CHAMPION) {
            series(g);
        } else {
            start(g, a->current);
        }
        break;
    case RESULTS_TAB:
        a->sessionTab = !arg;
        break;
    case CONTINUE:
        after(a);
        if (a->screen == BALLOT && a->choices == 1) {
            choose(g, 0);
        }
        break;
    case VOTE:
        choose(g, arg);
        break;
    case REEL:
        a->play = 0;
        a->frame = 0;
        a->current = a->reel[0].index;
        if (prepare(g, a->bots + 1)) {
            a->screen = PLAYBACK;
        }
        break;
    case SKIP:
        if (a->online) {
            lc_online_skip(a->online);
        } else if (a->screen == COUNTDOWN && a->intro) {
            preparation_vote(g);
        } else {
            skip(a);
        }
        break;
    case EXIT_HOME:
        leave(g);
        break;
    case THEME:
        p->theme = arg;
        break;
    case MOTION:
        p->reducedMotion = !p->reducedMotion;
        break;
    case MUSIC:
        p->music = lc_clamp(p->music + arg, 0, 10);
        audio_change(a);
        break;
    case SFX:
        p->effects = lc_clamp(p->effects + arg, 0, 10);
        audio_change(a);
        break;
    case BIND:
        a->rebind = arg;
        break;
    case NAME:
        if (a->editing) {
            end_name(g, true);
        } else {
            a->editing = name_input(g, p->name);
        }
        break;
    case SWATCH:
        p->value[arg / 16] = arg % 16;
        preview(g);
        break;
    case FIELD:
        a->wardrobe = arg;
        break;
    case SHIFT: {
        int f = abs(arg) - 1;
        p->value[f] = (p->value[f] + limits[f] + (arg > 0 ? 1 : -1)) % limits[f];
        preview(g);
        break;
    }
    case MODEL: {
        int k = a->preview + 1;
        a->preview = -1;
        a->current = -1;
        for (; k < a->total; k++) {
            if (a->items[k].preview && activate(a, k) && current(a)->game->preview) {
                a->preview = k;
                break;
            }
        }
        a->current = a->preview;
        preview(g);
        break;
    }
    }
    a->widgets.count = 0;
    a->widgets.pressed = 0;
}
static void menu_sound(App *a, const fw_game_event_t *event, uint64_t click) {
    if (!a->audio) {
        return;
    }
    const fw_ui_item_t *item = fw_ui_widgets_hit(&a->widgets);
    uint64_t id = item && !(item->flags & FW_UI_DISABLED) ? item->id : 0;
    if (a->screen == STUDIO) {
        int tool = (int)(id >> 32);
        if (tool == ST_ORBIT || tool == ST_SEEK || tool == ST_DRAG || tool == ST_SCROLL_MODEL ||
            tool == ST_SCROLL_CLIP) {
            id = 0;
        }
    }
    if (event->type == FW_GAME_FOCUS_LOST) {
        a->hoverControl = 0;
    }
    if (!click && event->type != FW_GAME_POINTER_MOVE) {
        return;
    }
    bool changed = a->hoverControl != id;
    a->hoverControl = id;
    if (!click && (!id || !changed)) {
        return;
    }
    int gold = a->profile.theme == 3;
    if (gold) {
        if (!click && a->clock < a->nextHover) {
            return;
        }
        if (a->hoverVoice) {
            fw_audio_stop(a->audio, a->hoverVoice);
        }
        a->nextHover = a->clock + (click ? 9 : 6);
    }
    const fw_audio_clip_t *clip = click ? a->uiClick[gold] : a->uiHover[gold];
    if (!clip) {
        if (click && a->tap) {
            fw_audio_play(a->audio, 1, a->tap, .37f, false);
        }
        return;
    }
    fw_audio_playback_t voice = fw_audio_play(a->audio, 1, clip, gold ? (click ? .8f : .42f) : 1, false);
    if (!click) {
        a->hoverVoice = voice;
    }
}

static void shortcut(fw_game_t *g, const fw_game_event_t *e, int code, int arg) {
    menu_sound(g->state, e, 1);
    act(g, code, arg);
}
static bool scroll_input(fw_game_t *g, fw_game_event_t e) {
    App *a = g->state;
    bool catalog = a->screen == BROWSE;
    if (!catalog && (a->screen != HOW || in_playground(a) || a->gameplayCapture)) {
        return false;
    }
    fw_ui_scroll_t *s = catalog ? &a->catalogScroll : &a->prep.guideScroll;
    e.x /= fmaxf(.01f, a->scale);
    e.y /= fmaxf(.01f, a->scale);
    if (catalog && e.type == FW_GAME_KEY_DOWN && a->total) {
        int k = a->catalogFocus;
        int page = 2 * (int)(s->view.h / CATALOG_STRIDE);
        switch (e.key) {
        case FW_KEY_LEFT:
            k--;
            break;
        case FW_KEY_RIGHT:
            k++;
            break;
        case FW_KEY_UP:
            k -= 2;
            break;
        case FW_KEY_DOWN:
            k += 2;
            break;
        case FW_KEY_HOME:
            k = 0;
            break;
        case FW_KEY_END:
            k = a->total - 1;
            break;
        case FW_KEY_PAGE_UP:
            k -= page;
            break;
        case FW_KEY_PAGE_DOWN:
            k += page;
            break;
        case FW_KEY_RETURN:
            if (!e.repeat) {
                fw_ui_scroll_reveal(s, k / 2 * CATALOG_STRIDE, CARD_HEIGHT + 8);
                shortcut(g, &e, SELECT, k);
            }
            return true;
        default:
            return false;
        }
        a->catalogKeys = true;
        a->catalogFocus = lc_clamp(k, 0, a->total - 1);
        fw_ui_scroll_reveal(s, a->catalogFocus / 2 * CATALOG_STRIDE, CARD_HEIGHT + 8);
        return true;
    }
    if (catalog && (e.type == FW_GAME_POINTER_MOVE || e.type == FW_GAME_POINTER_DOWN ||
                    e.type == FW_GAME_POINTER_WHEEL)) {
        a->catalogKeys = false;
    }
    if (fw_ui_scroll_event(s, &e, catalog ? 88 : 56, !catalog && !a->prep.focused)) {
        if (catalog && (e.type == FW_GAME_POINTER_WHEEL || e.type == FW_GAME_POINTER_MOVE ||
                        e.type == FW_GAME_POINTER_DOWN)) {
            // Subsequent key navigation starts from the visible rows.
            int row = (int)ceilf(s->target / CATALOG_STRIDE);
            int last = (int)((s->target + s->view.h - CARD_HEIGHT - 8) / CATALOG_STRIDE);
            a->catalogFocus = 2 * (int)lc_clamp(a->catalogFocus / 2, row, last) + a->catalogFocus % 2;
            if (a->catalogFocus >= a->total) {
                a->catalogFocus = a->total - 1;
            }
        }
        if (e.type == FW_GAME_POINTER_DOWN && !catalog) {
            preparation_focus(a, false);
        }
        a->widgets.pressed = 0;
        return true;
    }
    return false;
}

void input(fw_game_t *g, const fw_game_event_t *e) {
    App *a = g->state;
    controls_observe(a, e);
    if (e->type == FW_GAME_FOCUS_LOST) {
        // These keys describe GPU contents. A restored atlas can be empty.
        memset(a->covers, 0, sizeof a->covers);
        a->artworkDirty = true;
    }
    if (e->type == FW_GAME_CLOSE) {
        fprintf(stderr, "Licornus: received a window close request%s.\n",
                a->screen == STUDIO ? " in Model Studio" : "");
        fw_game_exit(g, 0);
        return;
    }
    if (a->screen == HOW && !in_playground(a) && a->prep.focused && e->type == FW_GAME_KEY_DOWN &&
        (e->key == FW_KEY_ESCAPE || (e->key == FW_KEY_TAB && !controls_key(a, LC_KEY_TAB)))) {
        preparation_focus(a, false);
        return;
    }
    fw_game_event_t local = *e;
    local.x -= a->xoff;
    local.y -= a->yoff;
    if (scroll_input(g, local)) {
        return;
    }
    bool captured = a->widgets.pressed != 0;
    bool practiceKeyboard =
        ((a->screen == HOW && !in_playground(a) && a->prep.focused) || a->screen == LIVE) &&
        (e->type == FW_GAME_KEY_DOWN || e->type == FW_GAME_KEY_UP);
    bool capturedPointer =
        a->gameplayCapture && (e->type == FW_GAME_POINTER_DOWN || e->type == FW_GAME_POINTER_MOVE ||
                               e->type == FW_GAME_POINTER_UP || e->type == FW_GAME_POINTER_WHEEL);
    uint64_t click = practiceKeyboard || capturedPointer ? 0 : fw_ui_widgets_event(&a->widgets, &local);
    menu_sound(a, e, click);
    if (e->type == FW_GAME_FOCUS_LOST) {
        a->pointerActive = false;
        a->orbitDrag = false;
        a->round.fallRequested = false;
        a->round.hit.valid = a->round.laser.hit = false;
        if (current(a) && current(a)->input.look == LOOK_DELTA) {
            a->round.aimX = a->round.aimY = 0;
        }
    } else if (e->type == FW_GAME_POINTER_MOVE || e->type == FW_GAME_POINTER_DOWN) {
        a->pointerActive = true;
    }
    if (e->type == FW_GAME_POINTER_DOWN || e->type == FW_GAME_POINTER_MOVE ||
        e->type == FW_GAME_POINTER_UP || e->type == FW_GAME_POINTER_WHEEL) {
        a->mouseX = local.x / fmaxf(.01f, a->scale);
        a->mouseY = local.y / fmaxf(.01f, a->scale);
    }
    if (a->screen == HOW && !in_playground(a)) {
        LcRect r = a->prep.viewport;
        bool inside =
            a->mouseX >= r.x && a->mouseX < r.x + r.w && a->mouseY >= r.y && a->mouseY < r.y + r.h;
        if (!a->headless && !capturedPointer && e->type == FW_GAME_POINTER_DOWN && !click) {
            preparation_focus(a, inside && current(a)->game->practice.mode != LC_NO_PRACTICE);
        }
        if (e->type == FW_GAME_FOCUS_LOST) {
            preparation_focus(a, false);
        }
    }
    if (in_playground(a)) {
        playground_input(g, e, click);
        return;
    }
    if (a->screen == STUDIO) {
        studio_input(g, e, click);
        return;
    }
    if (a->screen == CLOSET) {
        Orbit *v = &a->previewView;
        bool viewport = a->mouseX >= 589 && a->mouseX < 1280 && a->mouseY >= 0 && a->mouseY < 720 &&
                        !fw_ui_widgets_hit(&a->widgets);
        if (e->type == FW_GAME_FOCUS_LOST || e->type == FW_GAME_POINTER_UP) {
            v->button = 0;
        }
        if (viewport && e->type == FW_GAME_POINTER_DOWN && (e->button == 1 || e->button == 3)) {
            orbit_begin(v, e->button, a->mouseX, a->mouseY);
            return;
        }
        if (e->type == FW_GAME_POINTER_MOVE && v->button) {
            orbit_move(v, a->mouseX, a->mouseY, true);
        }
        if (viewport && e->type == FW_GAME_POINTER_WHEEL) {
            orbit_zoom(v, e->dy);
        }
        if (!a->editing && e->type == FW_GAME_KEY_DOWN && !e->repeat && e->key == FW_KEY_P) {
            shortcut(g, e, MODEL, 0);
            return;
        }
        if (!a->editing && e->type == FW_GAME_KEY_DOWN && e->key == FW_KEY_F) {
            *v = (Orbit){.zoom = 1};
        }
    }
    if (click) {
        act(g, (int)(click >> 32), (int32_t)click);
        return;
    }
    if (e->button == 1 && ((e->type == FW_GAME_POINTER_DOWN && a->widgets.pressed) ||
                           (e->type == FW_GAME_POINTER_UP && captured))) {
        return;
    }
    if (a->screen == HOME && e->type == FW_GAME_KEY_DOWN && e->key == FW_KEY_F6 && !e->repeat) {
        studio_open(g);
        return;
    }
    if (e->type == FW_GAME_FOCUS_LOST) {
        a->round.held = a->round.pressed = a->round.released = 0;
        pause_game(g, true);
        return;
    }
    if (e->repeat) {
        return;
    }
    if (e->type == FW_GAME_KEY_DOWN) {
        if (a->screen == LIVE && a->scene.minimalHud && e->key == FW_KEY_P) {
            if (!controls_key(a, 'P')) {
                a->showStatus = !a->showStatus;
                return;
            }
        }
        if (a->editing) {
            if (e->key == FW_KEY_ESCAPE || e->key == FW_KEY_RETURN || e->key == FW_KEY_TAB) {
                end_name(g, e->key != FW_KEY_ESCAPE);
            }
            return;
        }
        if (a->rebind >= 0) {
            if (e->key != FW_KEY_ESCAPE && e->key != FW_KEY_RETURN && e->key != FW_KEY_NONE) {
                int keys[LC_KEYS];
                memcpy(keys, a->profile.keys, sizeof keys);
                for (int k = 0; k < LC_KEYS; k++) {
                    if (keys[k] == e->key) {
                        keys[k] = keys[a->rebind];
                    }
                }
                keys[a->rebind] = e->key;
                if (apply_keys(a, keys)) {
                    memcpy(a->profile.keys, keys, sizeof keys);
                } else {
                    report(a, NULL, "Reserved or unsupported key");
                }
            }
            a->rebind = -1;
            return;
        }
        if (e->key == FW_KEY_ESCAPE) {
            shortcut(g, e, BACK, 0);
            return;
        }
        bool gameEnter =
            controls_key(a, LC_KEY_ENTER) && (a->screen == LIVE || (a->screen == HOW && a->prep.focused));
        if (e->key == FW_KEY_RETURN && !gameEnter) {
            if (a->screen == ONLINE_ROOM) {
                shortcut(g, e, lc_online_status(a->online)->host ? ONLINE_START : ONLINE_READY, 0);
            } else if (a->screen == HOW && a->onlineMode && current(a)->game->network.playable) {
                shortcut(g, e, ONLINE_HOST, 0);
            } else if (a->screen == HOW) {
                shortcut(g, e, START, 0);
            } else if (a->screen == PLAYBACK || (a->screen == COUNTDOWN && a->intro)) {
                shortcut(g, e, SKIP, 0);
            } else if (a->screen == RESULT) {
                shortcut(g, e, a->party ? CONTINUE : REPLAY, 0);
            } else if (a->screen == HOME) {
                shortcut(g, e, QUICK, 0);
            }
            return;
        }
    }
    if (a->screen == COUNTDOWN) {
        controls_countdown(a, e);
    }
    if (a->screen != HOW && a->screen != LIVE) {
        return;
    }
    if (a->screen == HOW) {
        if (!a->prep.focused) {
            return;
        }
        fw_game_event_t mapped = preparation_pointer(a, e);
        gameplay_input(g, &mapped);
    } else {
        gameplay_input(g, e);
    }
}
