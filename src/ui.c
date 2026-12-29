#include "host.h"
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
    TURN,
    MODEL,
    BOTS,
    TARGET,
    MODE,
    REMATCH,
    REEL,
    SKIP,
    PAUSE,
    MOTION,
    OPEN_STUDIO
};
const char *themes[] = {"Classic",  "Forest", "Legacy Gold", "Midas' Touch",
                        "Midnight", "Ocean",  "Outrun",      "Rose"};
typedef struct {
    unsigned top, bottom, panel, accent, second, ink;
} Theme;
static const Theme themeset[] = {{0x19173c, 0x3d2769, 0x292451, 0xffd76d, 0x66ebe0, 0x231c42},
                                 {0x062928, 0x366644, 0x163b32, 0xe0ec87, 0x78e0b1, 0x0c3024},
                                 {0x2f1d18, 0x59362a, 0x412620, 0xe9bc62, 0xffeac1, 0x361c0d},
                                 {0x120e09, 0x49331a, 0x372512, 0xffcb56, 0xf9e6a2, 0x241503},
                                 {0x060c26, 0x1c2c59, 0x13204b, 0xa6b8ff, 0x95e7ff, 0x131c43},
                                 {0x052546, 0x036d88, 0x073d5b, 0x75f6df, 0xffda84, 0x083852},
                                 {0x1e0748, 0x701860, 0x301355, 0xf78cde, 0x56eeff, 0x2c083d},
                                 {0x3a172c, 0x7c345a, 0x542341, 0xffbdcf, 0xffdda4, 0x4a1a36}};
static const char *labels[] = {"Body",      "Outfit",        "Hair",      "Beard",      "Moustache",
                               "Headwear",  "Skin",          "Eyes",      "Hair color", "Player color",
                               "Metal I",   "Metal II",      "Leather I", "Leather II", "Fabric I",
                               "Fabric II", "Miscellaneous", "Logo",      "Logo size",  "Logo color"};
static const char *actions[] = {"Action", "Left",     "Right",     "Boost",  "Shield",  "Throw",
                                "Recall", "Aim left", "Aim right", "Aim up", "Aim down"};
static const char *modes[] = {"Random / no repeats", "Vote / no repeats", "Vote / repeats"};
#define T themeset[a->profile.theme]
#define WHITE 0xfffafa
#define MUTED 0xc2c3dd
#define rgba(c, alpha) (((uint32_t)(c) << 8) | (alpha))
static unsigned blend(unsigned from, unsigned to, float t) {
    unsigned out = 0;
    for (int i = 0; i < 24; i += 8) {
        out |= (unsigned)(((from >> i) & 255) * (1 - t) + ((to >> i) & 255) * t) << i;
    }
    return out;
}
static void rect(App *a, float x, float y, float w, float h, float rad, unsigned c, int opacity) {
    fw_ui_rounded_rect(&a->ui, (fw_ui_rect_t){x, y, w, h}, rad, rgba(c, opacity));
}
static void line(App *a, float x, float y, float x2, float y2, float w, unsigned c, int alpha) {
    fw_ui_line(&a->ui, x, y, x2, y2, w, rgba(c, alpha));
}
static void label(App *a, float x, float y, float width, float size, unsigned c, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    char buf[320];
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    int f = size > 21 ? FW_UI_HEADING : FW_UI_BODY;
    float w = fw_ui_text_width(f, size, 0, buf);
    if (w > width) {
        size *= width / w;
    }
    if (a->profile.theme == 3 && size > 21 && c != T.ink) {
        float light = lc_clamp(1 - fabsf(a->mouseX - (x + w / 2)) / 340, 0, 1);
        fw_ui_text(&a->ui, x + 1, y + 2, f, size, 0, 0x87521bff, buf);
        // Move a specular band over individual letters as the pointer moves.
        if (strspn(buf, " .!-0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz/") ==
            strlen(buf)) {
            float at = x;
            for (char *ch = buf; *ch; ch++) {
                char letter[2] = {*ch, 0};
                float d = fabsf(at - a->mouseX + .18f * (a->mouseY - y));
                float glint = .25f * light + .75f * lc_clamp(1 - d / 90, 0, 1);
                fw_ui_text(&a->ui, at, y - 1, f, size, 0, rgba(blend(0xe69e30, 0xffffee, glint), 255),
                           letter);
                at += fw_ui_text_width(f, size, 0, letter);
            }
            return;
        }
        c = blend(c, 0xfff8db, light);
    }
    fw_ui_text(&a->ui, x, y, f, size, 0, rgba(c, 255), buf);
}
static void sparkle(App *a, float x, float y, float r, unsigned c, int alpha) {
    line(a, x - r, y, x + r, y, r * .22f, c, alpha);
    line(a, x, y - r * 1.3f, x, y + r * 1.3f, r * .22f, c, alpha);
}
static void backdrop(App *a) {
    float t = a->profile.reducedMotion ? 0 : a->clock / 60.f;
    for (int i = 0; i < 90; i++) {
        rect(a, 0, i * 8, 1280, 8.2f, 0, blend(T.top, T.bottom, i / 90.f), 255);
    }
    int theme = a->profile.theme;
    if (theme == 6 || theme == 0 || theme == 4 || theme == 2 || theme == 3) {
        for (int j = 0; j < 8; j++) {
            rect(a, 480 + j * 28, 54 + j * 28, 720 - j * 56, 720 - j * 56, 360 - j * 28, T.second, 5);
        }
        for (int i = 0; i < 110; i++) {
            float x = (i * 983) % 1275, y = (i * i * 247) % 710;
            float pulse = 1.7f + sinf(i + t);
            if (i % 8 == 0) {
                sparkle(a, x, y, 2 + pulse, T.accent, 140);
            } else {
                rect(a, x, y, pulse, pulse, 1, T.second, 170);
            }
        }
    }
    if (theme == 1 || theme == 5 || theme == 7) {
        for (int j = 0; j < 8; j++) {
            for (int x = 0; x < 1280; x += 16) {
                float y = 355 + j * 50 + sin(x * .008 + j + t * .45) * 36;
                rect(a, x, y, 17, 375, 0, blend(T.top, T.second, j * .04), 95);
            }
        }
        for (int k = 0; k < 45; k++) {
            float x = (k * 379) % 1300 + 23 * sinf(k + t * .8f), y = fmodf(k * 139 + t * 30, 760);
            if (theme == 5) {
                y = 740 - y;
            }
            line(a, x, y, x + 7 * cosf(k + t), y + 6, theme == 7 ? 7 : 4, T.accent, 112);
        }
    }
    if (theme == 6) {
        for (int i = 0; i < 54; i++) {
            float span = sqrtf(162 * 162 - powf(i * 6 - 162, 2));
            if (i < 27 || i % 3) {
                rect(a, 870 - span, 100 + i * 6, span * 2, 6, 0, blend(0xffda58, 0xff298e, i / 54.f), 245);
            }
        }
        for (int x = -1280; x <= 2560; x += 90) {
            line(a, 700 + (x - 700) * .15, 424, x, 720, 1.4, T.second, 118);
        }
        for (int i = 0; i < 16; i++) {
            float y = 424 + powf(fmodf(i + t, 16) / 16, 2) * 300;
            line(a, 0, y, 1280, y, 1.3, T.second, 135);
        }
    }
}
static bool hover(App *a, float x, float y, float w, float h) {
    return a->mouseX >= x && a->mouseX < x + w && a->mouseY >= y && a->mouseY < y + h;
}
static void hit(App *a, float x, float y, float w, float h, int code, int arg) {
    if (a->hitCount < (int)ARRAY(a->hits)) {
        a->hits[a->hitCount++] = (Hit){x, y, w, h, code, arg};
    }
}
static void button(App *a, float x, float y, float w, float h, int code, int arg, bool hot,
                   const char *name) {
    bool over = hover(a, x, y, w, h);
    unsigned fill = hot ? T.accent : over ? blend(T.panel, T.second, .25) : T.panel;
    float r = a->profile.theme == 2 || a->profile.theme == 3 ? 4 : 12;
    rect(a, x, y + 4, w, h, r, 0x080822, 140);
    rect(a, x, y, w, h, r, over ? T.second : hot ? T.accent : blend(fill, WHITE, .20), 255);
    rect(a, x + 1.5, y + 1.5, w - 3, h - 3, r - 1, fill, 255);
    if (a->profile.theme == 3 || a->profile.theme == 2) {
        float p = lc_clamp(a->mouseX, x + 6, x + w - 6);
        line(a, x + 4, y + 4, x + w - 4, y + 4, 1.4, T.accent, 130);
        line(a, x + 4, y + h - 4, x + w - 4, y + h - 4, 1.3, 0x241203, 215);
        if (a->profile.theme == 3) {
            line(a, p - 4, y + 3, p + 4, y + h - 4, 7, 0xffedbd, over ? 104 : 20);
        }
    }
    float size = h >= 55 ? 25 : 18;
    label(a, x + (w <= 46 ? 12 : 18), y + h / 2 - size * .67, w - (w <= 46 ? 18 : 32), size,
          hot ? T.ink : WHITE, "%s", name);
    hit(a, x, y, w, h, code, arg);
}
static void tag(App *a, int x, int y, const char *name) { label(a, x, y, 520, 16, T.second, "%s", name); }
static void heading(App *a, const char *title) {
    button(a, 48, 38, 110, 42, BACK, 0, false, "<  Back");
    label(a, 189, 23, 920, 42, WHITE, "%s", title);
    line(a, 50, 105, 1230, 105, 1, WHITE, 45);
}
static void pages(App *a, int count, int pageSize, int y) {
    int end = (count - 1) / pageSize;
    if (end <= 0) {
        return;
    }
    if (a->page > end) {
        a->page = end;
    }
    button(a, 52, y, 52, 42, PREV, end, false, "<");
    label(a, 122, y + 8, 130, 18, WHITE, "%d / %d", a->page + 1, end + 1);
    button(a, 218, y, 52, 42, NEXT, end, false, ">");
}
static const char *player(App *a, int id) {
    static const char *bots[] = {"Mochi", "Pico", "Ziggy", "Atlas", "Sunny", "Echo",
                                 "Flick", "Nova", "Juno",  "Rio",   "Indigo"};
    return id < 0 ? "Draw" : id == 0 ? a->profile.name : id < LC_PLAYERS ? bots[id - 1] : "?";
}
static void home(App *a) {
    tag(a, 68, 43, "L I C O R N U S     /     PARTY ARCADE");
    button(a, 945, 35, 275, 45, WARDROBE, 0, false, a->profile.name);
    label(a, 65, 111, 670, 78, T.accent, "LICORNUS");
    label(a, 70, 222, 570, 21, WHITE, "One player   /   Up to 11 bot rivals");
    const char *nav[] = {"Quick Play", "Party Mode", "Customize", "Achievements", "Settings", "Quit"};
    int code[] = {QUICK, PARTY, WARDROBE, ACHIEVEMENTS, SETTINGS, QUIT};
    for (int i = 0; i < 6; i++) {
        int x = 70 + (i > 1 ? (i % 2) * 253 : 0), y = i < 2 ? 296 + i * 82 : 470 + (i - 2) / 2 * 63;
        button(a, x, y, i < 2 ? 491 : 238, i < 2 ? 68 : 49, code[i], 0, i == 0, nav[i]);
        if (i < 2) {
            fw_ui_icon(&a->ui, FW_UI_ICON_RIGHT, x + 433, y + 19, 28, rgba(i == 0 ? T.ink : T.accent, 255));
        }
    }
    // Hand-drawn carnival medallion, shooting star and striped horn.
    float fly = a->profile.reducedMotion ? 0 : 6 * sinf(a->clock * .026f);
    for (int i = 0; i < 3; i++) {
        rect(a, 734 + i * 9, 148 + i * 9 + fly, 420 - 18 * i, 420 - 18 * i, 210 - i * 9,
             i == 0   ? T.second
             : i == 1 ? T.top
                      : T.panel,
             255);
    }
    for (int i = 0; i < 22; i++) {
        float q = i * LC_PI / 11;
        rect(a, 941 + 184 * cosf(q), 355 + fly + 184 * sinf(q), 6, 6, 3, T.accent, 230);
    }
    for (int i = 0; i < 3; i++) {
        line(a, 754, 489 + fly + i * 20, 954, 313 + fly + i * 20, 14, i == 1 ? T.accent : T.second, 210);
    }
    for (int i = 0; i < 110; i++) {
        line(a, 893 + i * .91, 404 + fly - i * 1.91, 976 + i * .17, 420 + fly - i * 2.05, 3.5,
             (i / 18) % 2 ? T.second : T.accent, 255);
    }
    sparkle(a, 994, 205 + fly, 20, WHITE, 255);
    sparkle(a, 1055, 322 + fly, 28, T.accent, 255);
    sparkle(a, 858, 305 + fly, 13, T.second, 250);
    line(a, 865, 428 + fly, 1018, 458 + fly, 23, WHITE, 255);
    label(a, 812, 600, 330, 20, T.second, "%d GAMES     /     %s", a->total, themes[a->profile.theme]);
    button(a, 69, 634, 186, 42, REFRESH, 0, false, "Refresh games");
    button(a, 269, 634, 231, 42, OPEN_STUDIO, 0, false, "Model Studio    /    F6");
    label(a, 519, 641, 697, 17, a->notice_count ? T.accent : MUTED, "%s", a->notice);
}
static void closet(App *a) {
    rect(a, 0, 0, 589, 720, 0, T.top, 250);
    button(a, 35, 26, 132, 44, BACK, 0, true, "Save");
    label(a, 198, 23, 365, 29, WHITE, "My character");
    button(a, 35, 93, 508, 46, NAME, 0, a->editing, a->editing ? "" : "");
    char draft[80];
    fw_text_edit_preview(&a->text, draft, sizeof draft);
    const char *n = a->editing ? draft : a->profile.name;
    if (!fw_ui_name(&a->ui, (fw_ui_rect_t){55, 95, 404, 42}, 21, 0, rgba(a->editing ? T.ink : WHITE, 255),
                    n)) {
        label(a, 55, 99, 399, 21, a->editing ? T.ink : WHITE, "%s", n);
    }
    fw_ui_icon(&a->ui, FW_UI_ICON_PENCIL, 499, 103, 22, rgba(a->editing ? T.ink : T.second, 255));
    for (int i = 0; i < 3; i++) {
        button(a, 35 + 172 * i, 160, 162, 41, FIELD, i, a->wardrobe == i,
               ((const char *[]){"Style", "Colors", "Materials"})[i]);
    }
    int fields[][8] = {{BODY, OUTFIT, HAIR, BEARD, MOUSTACHE, HAT, LOGO, LOGO_SIZE},
                       {PLAYER_COLOR, SKIN, EYES, HAIR_COLOR, LOGO_COLOR, -1},
                       {METAL1, METAL2, LEATHER1, LEATHER2, FABRIC1, FABRIC2, MISC, -1}};
    for (int j = 0; j < 8; j++) {
        int f = fields[a->wardrobe][j];
        if (f < 0) {
            break;
        }
        int v = a->profile.value[f], y = 222 + j * 59;
        char val[64];
        if (f == BODY) {
            SET(val, "%s", v ? "Female" : "Male");
        } else if (f == OUTFIT) {
            SET(val, "%s", styles[v]);
        } else if (f == BEARD || f == MOUSTACHE) {
            SET(val, "%s", facial_names[f == BEARD ? Beards[v] : Mustaches[v]]);
        } else if (f == LOGO) {
            SET(val, "%s", logo_names[v]);
        } else if (f == HAT) {
            SET(val, "%s",
                ((const char *[]){"Outfit default", "Knight helm", "Cap", "Full helmet", "None"})[v]);
        } else if (!v && (f == HAIR || f == BEARD || f == MOUSTACHE || f == LOGO)) {
            SET(val, "None");
        } else if (f == LOGO_SIZE) {
            SET(val, "%d%%", 50 + 25 * v);
        } else {
            SET(val, "%02d", v + ((f >= SKIN && f <= MISC) || f == LOGO_COLOR));
        }
        label(a, 37, y + 10, 150, 18, MUTED, "%s", labels[f]);
        button(a, 194, y, 42, 42, SHIFT, -1 - f, false, "-");
        button(a, 501, y, 42, 42, SHIFT, f + 1, false, "+");
        if (a->wardrobe && f != SKIN) {
            rect(a, 254, y + 5, 35, 33, 6, palette[v], 255);
        }
        label(a, a->wardrobe ? 306 : 251, y + 9, 238, 18, WHITE, "%s", val);
    }
    button(a, 664, 619, 116, 48, TURN, -1, false, "< Turn");
    button(a, 797, 619, 268, 48, MODEL, 0, false, a->preview < 0 ? "Character preview" : current(a)->title);
    button(a, 1081, 619, 119, 48, TURN, 1, false, "Turn >");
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
        rect(a, 280, y + 16, 200, 8, 4, T.panel, 255);
        if (v) {
            rect(a, 280, y + 16, v * 20, 8, 4, T.second, 255);
        }
    }
    button(a, 63, 599, 477, 38, MOTION, 0, false,
           a->profile.reducedMotion ? "Menu animation     /     Reduced" : "Menu animation     /     Full");
    tag(a, 657, 134, "CONTROLS    /    SELECT TO REBIND");
    for (int j = 0; j < 11; j++) {
        int y = 170 + j * 46;
        label(a, 657, y + 6, 234, 18, WHITE, "%s", actions[j]);
        button(a, 920, y, 268, 36, BIND, j, a->rebind == j,
               a->rebind == j ? "Press a key" : fw_binding_key_name(a->profile.keys[j]));
    }
}
static void roster(App *a, int x, int y, bool score) {
    for (int i = 0; i <= a->bots; i++) {
        int top = y + 36 * i;
        rect(a, x, top + 5, 15, 15, 5, a->colors[i], 255);
        label(a, x + 27, top, 162, 17, WHITE, "%s", player(a, i));
        if (score) {
            label(a, x + 207, top, 60, 18, T.accent, "%d", a->wins[i]);
        }
    }
}
static void thumbnails(App *a) {
    if (a->artPage == a->page) {
        return;
    }
    a->artPage = a->page;
    memset(a->thumbs, 0, sizeof a->thumbs);
    for (int j = 0; j < 6 && a->page * 6 + j < a->total; j++) {
        Item *i = &a->items[a->page * 6 + j];
        char path[640];
        SET(path, "%s/assets/cover.r8", i->dir);
        size_t bytes;
        void *pixels = lc_read(path, &bytes);
        if (bytes == 192 * 108) {
            a->thumbs[j] =
                fw_renderer_update_ui_artwork(a->ui.renderer, 0, j * 108, 192, 108, pixels, bytes);
        }
        free(pixels);
    }
}
static void screens(App *a) {
    Item *i = current(a);
    int n = a->profile.unlocked;
    switch (a->screen) {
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
        pages(a, a->total, 6, 631);
        thumbnails(a);
        for (int j = 0; j < 6 && a->page * 6 + j < a->total; j++) {
            int k = a->page * 6 + j, x = 50 + j % 2 * 602, y = 130 + j / 2 * 155;
            Item *b = &a->items[k];
            button(a, x, y, 572, 133, SELECT, k, a->party && b->pool && !b->error[0], "");
            unsigned fg = a->party && b->pool && !b->error[0] ? T.ink : WHITE;
            if (a->thumbs[j]) {
                rect(a, x + 13, y + 17, 174, 98, 7, 0x121129, 255);
                fw_ui_stamp(&a->ui, (fw_ui_rect_t){x + 13, y + 17, 174, 98},
                            (fw_ui_rect_t){0, j * 108, 192, 108}, rgba(T.second, 255));
            }
            int dx = a->thumbs[j] ? 180 : 0;
            label(a, x + 23 + dx, y + 14, 422 - dx, 27, fg, "%s", b->title);
            label(a, x + 466, y + 24, 90, 16, fg, "%d - %d", b->min, b->max);
            char detail[256];
            SET(detail, "%s", b->error[0] ? b->error : b->instructions);
            char *line2 = NULL;
            if (strlen(detail) > 44) {
                line2 = strchr(detail + 34, ' ');
                if (line2) {
                    *line2++ = 0;
                }
            }
            label(a, x + 24 + dx, y + 51, 523 - dx, 16, fg, "%s", detail);
            if (line2) {
                label(a, x + 24 + dx, y + 70, 523 - dx, 16, fg, "%s", line2);
            }
            label(a, x + 24 + dx, y + 96, 505 - dx, 15, fg, "%s",
                  b->error[0]  ? "Unavailable"
                  : a->party   ? (b->pool ? "Included" : "Add to pool")
                  : b->dynamic ? "Installed"
                               : "Bundled");
        }
        if (a->party) {
            button(a, 945, 621, 276, 54, PLAY, 0, true, "Party setup   >");
        }
        if (a->notice_count || !a->total) {
            label(a, 303, 637, 627, 17, T.accent, "%s", a->notice);
        }
        break;
    case SETUP:
        heading(a, a->party ? "Party setup" : i ? i->title : "Setup");
        for (int j = 0; j < (a->party ? 4 : 1); j++) {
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
        button(a, 532, 531, 507, 65, PLAY, 1, true, "How to play   >");
        if (a->notice_count) {
            label(a, 290, 637, 849, 18, T.accent, "%s", a->notice);
        }
        break;
    case HOW:
        rect(a, 0, 0, 1280, 116, 0, T.top, 245);
        heading(a, i->title);
        rect(a, 40, 135, 323, 477, 16, T.top, 224);
        tag(a, 65, 160, "PRACTICE   /   ROSTER");
        roster(a, 65, 197, false);
        rect(a, 0, 604, 1280, 116, 0, T.top, 249);
        rect(a, 728, 143, 499, 65, 10, T.top, 230);
        label(a, 750, 146, 454, 22, WHITE, "%s", a->scene.hud);
        label(a, 750, 176, 454, 16, T.second, "%s", a->scene.detail);
        label(a, 49, 613, 802, 22, WHITE, "%s", i->instructions);
        label(a, 49, 651, 813, 19, T.accent, "%s   /   Action = %s", i->controls,
              fw_binding_key_name(a->profile.keys[0]));
        button(a, 915, 628, 317, 60, START, 0, true, "Start round   >");
        // Keep the displayed keys in sync with the profile after a rebind.
        for (int k = 0; k < (i->game->mouse_aim ? 7 : 1); k++) {
            int x = 384 + 115 * k;
            rect(a, x, 561, 109, 38, 6, T.top, 217);
            label(a, x + 7, 565, 57, 15, T.second, "%s", actions[k]);
            label(a, x + 72, 565, 32, 16, WHITE, "%s", fw_binding_key_name(a->profile.keys[k]));
        }
        break;
    case LIVE:
    case COUNTDOWN:
        rect(a, 363, 22, 554, 113, 18, T.top, 228);
        label(a, 392, 28, 495, 34, WHITE, "%s", a->scene.hud);
        label(a, 394, 78, 490, 17, T.second, "%s", a->scene.detail);
        rect(a, 396, 111, 478, 7, 3, T.panel, 255);
        if (a->scene.meter > 0) {
            rect(a, 396, 111, a->scene.meter * 478, 7, 3, T.accent, 255);
        }
        if (a->scene.reticle) {
            for (int sign = -1; sign <= 1; sign += 2) {
                line(a, 640 + sign * 5, 232, 640 + sign * 15, 232, 2, WHITE, 240);
                line(a, 640, 232 + sign * 5, 640, 232 + sign * 15, 2, WHITE, 240);
            }
        }
        button(a, 1125, 35, 112, 43, PAUSE, 0, false, "Pause");
        if (a->screen == COUNTDOWN) {
            rect(a, 559, 257, 164, 164, 82, T.top, 230);
            label(a, 611, 266, 114, 104, T.accent, "%d", (a->timer + 59) / 60);
        }
        break;
    case PAUSED:
        label(a, 460, 137, 452, 49, WHITE, "Paused");
        button(a, 460, 270, 367, 65, RESUME, 0, true, "Resume");
        button(a, 460, 358, 367, 62, SETTINGS, 0, false, "Settings");
        button(a, 460, 445, 367, 62, EXIT_HOME, 0, false, "Leave match");
        break;
    case PLAYBACK: {
        Highlight *h = a->play < 0 ? &a->best : a->reel + a->play;
        rect(a, 0, 572, 1280, 150, 0, T.top, 230);
        tag(a, 68, 595, a->play < 0 ? "PLAY OF THE GAME" : "PARTY HIGHLIGHTS");
        label(a, 68, 630, 940, 33, WHITE, "%s", h->label);
        button(a, 1041, 622, 178, 53, SKIP, 0, true, "Skip   >");
        break;
    }
    case RESULT:
    case CHAMPION: {
        bool final = a->screen == CHAMPION;
        int w = final ? a->champion : a->round.winner;
        tag(a, 78, 97, final ? "PARTY CHAMPION" : "ROUND RESULTS");
        label(a, 75, 152, 671, 66, T.accent, "%s%s", player(a, w), w < 0 ? "" : " wins!");
        if (!final) {
            label(a, 78, 269, 605, 27, WHITE, "%s", i->title);
            int row = 0;
            for (int j = 0; j <= a->bots; j++) {
                if (a->round.badges & (1u << j)) {
                    label(a, 78 + (row / 6) * 300, 340 + 32 * (row % 6), 282, 18, T.second, "%s  /  %s",
                          player(a, j), i->badge);
                    row++;
                }
            }
            if (row) {
                label(a, 78, 535, 650, 18, MUTED, "%s", i->description);
            }
        }
        tag(a, 829, 94, "STANDINGS   /   WINS");
        roster(a, 829, 148, true);
        if (!final) {
            button(a, 78, 601, 310, 62, a->party ? CONTINUE : REPLAY, 0, true,
                   a->party ? "Continue   >" : "Play again");
        }
        if (final && a->reel[0].frames) {
            button(a, 78, 601, 310, 62, REEL, 0, true, "Party highlights");
        }
        button(a, 413, 601, 253, 62, EXIT_HOME, 0, false, "Main menu");
        if (!a->party) {
            button(a, 705, 601, 249, 62, QUICK, 0, false, "Game list");
        }
        break;
    }
    case BALLOT:
        label(a, 167, 64, 857, 49, T.accent, a->choices == 1 ? "Up next" : "Cast your vote");
        tag(a, 171, 145, "ONE TICKET PER PLAYER");
        for (int j = 0; j < a->choices; j++) {
            int index = a->ballot[j];
            button(a, 170, 212 + j * 79, 575, 62, VOTE, j, j == 0,
                   index < 0 ? "Random game" : a->items[index].title);
        }
        roster(a, 853, 152, true);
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
static void logo(App *a, float x, float y, float size) {
    int id = a->profile.value[LOGO];
    if (!id) {
        return;
    }
    bool tintable = id == 1 || id == 2 || id == 7 || id == 8 || id == 10;
    unsigned rgb = palette[a->profile.value[LOGO_COLOR]];
    float d = size / 32;
    for (int i = 0; i < 1024; i++) {
        uint8_t *p = a->logos[id - 1] + 4 * i;
        if (p[3] < 20) {
            continue;
        }
        unsigned c = tintable ? rgb : (unsigned)(p[0] << 16 | p[1] << 8 | p[2]);
        rect(a, x + d * (i % 32 - 16), y + d * (i / 32 - 16), d + .35f, d + .35f, 0, c, p[3]);
    }
}
void overlay(fw_game_t *g, const fw_view_t *v, const fw_scene_draw_t *s, fw_frame_overlay_t *out) {
    (void)v;
    (void)s;
    App *a = g->state;
    fw_ui_canvas_t *u = &a->ui;
    fw_game_ui_begin_workspace(g, u);
    a->hitCount = 0;
    float factor = fminf(u->width / 1280, u->height / 720);
    a->scale = u->scale * factor;
    a->xoff = (u->width - 1280 * factor) * .5f;
    a->yoff = (u->height - 720 * factor) * .5f;
    if (a->screen != HOW && a->screen != CLOSET && a->screen != COUNTDOWN && a->screen != LIVE &&
        a->screen != PLAYBACK && a->screen != STUDIO) {
        backdrop(a);
    }
    if (a->screen == STUDIO) {
        studio_overlay(a, v, factor);
    } else {
        screens(a);
    }
    if (a->screen == CLOSET || a->screen == LIVE || a->screen == HOW || a->screen == PLAYBACK) {
        LcActor p = a->scene.actor[0];
        fw_vec3_t pixel;
        float ca = cosf(p.yaw), sa = sinf(p.yaw);
        LcVec anchor = a->scene.logoSize
                           ? a->scene.logoAt
                           : (LcVec){p.at.x + .17f * sa, p.at.y + 1.115f * p.scale, p.at.z + .17f * ca};
        if ((a->scene.logoSize || (p.scale && cosf(p.yaw - v->camera.yaw) > .4f)) &&
            fw_view_project(v, fw_vec3(anchor.x, anchor.y, anchor.z), &pixel)) {
            float size =
                (a->scene.logoSize ? a->scene.logoSize : .16f) * (.5f + .25f * a->profile.value[LOGO_SIZE]);
            logo(a, (pixel.x / u->scale - a->xoff) / factor, (pixel.y / u->scale - a->yoff) / factor,
                 size / fw_view_units_per_pixel(v, pixel.z) / a->scale);
        }
    }
    for (unsigned j = 0; j < u->count; j++) {
        fw_ui_quad_t *q = u->quads + j;
        q->rect.x = q->rect.x * factor + a->xoff;
        q->rect.y = q->rect.y * factor + a->yoff;
        q->rect.w *= factor;
        q->rect.h *= factor;
        q->radius *= factor;
    }
    a->xoff *= u->scale;
    a->yoff *= u->scale;
    out->ui = u;
    if (a->scripted) {
        fw_renderer_capture_next(g->renderer, true);
    }
}

static void end_name(fw_game_t *g, bool accept) {
    App *a = g->state;
    if (!a->editing) {
        return;
    }
    if (accept && a->text.bytes > 0 && a->text.bytes < sizeof a->profile.name) {
        SET(a->profile.name, "%s", a->text.text);
    }
    fw_game_text_input(g, NULL);
    a->editing = false;
}
static void act(fw_game_t *g, int code, int arg) {
    App *a = g->state;
    Profile *p = &a->profile;
    if (code != NAME) {
        end_name(g, true);
    }
    if (a->tap && a->audio) {
        fw_audio_play(a->audio, 1, a->tap, .37f, false);
    }
    switch (code) {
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
            leave(g);
        }
        a->party = code == PARTY;
        a->screen = BROWSE;
        a->page = 0;
        break;
    case REFRESH:
        scan(a);
        break;
    case QUIT:
        fw_game_exit(g, 0);
        break;
    case WARDROBE:
        a->screen = CLOSET;
        a->preview = -1;
        a->current = -1;
        a->turn = 0;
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
        if (a->items[arg].error[0]) {
            SET(a->notice, "%s", a->items[arg].error);
            a->notice_count++;
            break;
        }
        if (a->party) {
            a->items[arg].pool = !a->items[arg].pool;
        } else {
            a->current = arg;
            a->screen = SETUP;
            a->bots = lc_clamp(a->bots, a->items[arg].min - 1, a->items[arg].max - 1);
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
        a->bots = lc_clamp(a->bots + arg, 1, LC_PLAYERS - 1);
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
    case START:
        countdown(a);
        break;
    case PAUSE:
        a->screen = PAUSED;
        a->round.held = a->round.pressed = 0;
        break;
    case RESUME:
        a->screen = a->timer > 0 ? COUNTDOWN : LIVE;
        break;
    case REPLAY:
        series(g);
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
        skip(a);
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
            fw_text_edit_set(&a->text, p->name);
            a->editing = fw_game_text_input(g, &a->text);
        }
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
    case TURN:
        a->turn += arg * .52f;
        break;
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
    a->hitCount = 0;
}
void input(fw_game_t *g, const fw_game_event_t *e) {
    App *a = g->state;
    if (e->type == FW_GAME_CLOSE) {
        fw_game_exit(g, 0);
        return;
    }
    if (a->screen == STUDIO) {
        studio_input(g, e);
        return;
    }
    if (a->screen == HOME && e->type == FW_GAME_KEY_DOWN && e->key == FW_KEY_F6 && !e->repeat) {
        studio_open(g);
        return;
    }
    if (e->type == FW_GAME_FOCUS_LOST) {
        a->round.held = a->round.pressed = 0;
        if (a->screen == LIVE) {
            a->screen = PAUSED;
        }
        return;
    }
    if (e->repeat) {
        return;
    }
    if (e->type == FW_GAME_POINTER_MOVE || e->type == FW_GAME_POINTER_DOWN) {
        a->mouseX = (e->x - a->xoff) / fmaxf(.01f, a->scale);
        a->mouseY = (e->y - a->yoff) / fmaxf(.01f, a->scale);
        if (e->type == FW_GAME_POINTER_DOWN && e->button == 1) {
            for (int j = a->hitCount - 1; j >= 0; j--) {
                Hit h = a->hits[j];
                if (hover(a, h.x, h.y, h.w, h.h)) {
                    act(g, h.code, h.arg);
                    return;
                }
            }
        }
    }
    if (e->type == FW_GAME_KEY_DOWN) {
        if (a->editing) {
            if (e->key == FW_KEY_ESCAPE || e->key == FW_KEY_RETURN || e->key == FW_KEY_TAB) {
                end_name(g, e->key != FW_KEY_ESCAPE);
            }
            return;
        }
        if (a->rebind >= 0) {
            if (e->key != FW_KEY_ESCAPE && e->key != FW_KEY_RETURN && e->key != FW_KEY_NONE) {
                for (int k = 0; k < 11; k++) {
                    if (a->profile.keys[k] == (int)e->key) {
                        a->profile.keys[k] = a->profile.keys[a->rebind];
                    }
                }
                a->profile.keys[a->rebind] = e->key;
            }
            a->rebind = -1;
            return;
        }
        if (e->key == FW_KEY_ESCAPE) {
            act(g, BACK, 0);
            return;
        }
        if (e->key == FW_KEY_RETURN) {
            if (a->screen == HOW) {
                act(g, START, 0);
            } else if (a->screen == PLAYBACK) {
                act(g, SKIP, 0);
            } else if (a->screen == RESULT) {
                act(g, a->party ? CONTINUE : REPLAY, 0);
            } else if (a->screen == HOME) {
                act(g, QUICK, 0);
            }
            return;
        }
    }
    if (a->screen != HOW && a->screen != LIVE) {
        return;
    }
    bool aim = current(a) && current(a)->game && current(a)->game->mouse_aim;
    if (aim && e->type == FW_GAME_POINTER_MOVE) {
        a->round.aimX += e->dx * .005f;
        a->round.aimY -= e->dy * .005f;
    }
    unsigned bit = 0;
    if (e->type == FW_GAME_POINTER_DOWN || e->type == FW_GAME_POINTER_UP) {
        bit = aim              ? (e->button == 1   ? THROW
                                  : e->button == 3 ? RECALL
                                                   : GUARD)
              : e->button == 1 ? ACTION
                               : 0;
    }
    if (aim && (e->type == FW_GAME_KEY_DOWN || e->type == FW_GAME_KEY_UP)) {
        if ((int)e->key == 225) {
            bit = BOOST;
        }
        if ((int)e->key == 224 || e->key == FW_KEY_C) {
            bit = GUARD;
        }
    }
    if (e->type == FW_GAME_KEY_DOWN || e->type == FW_GAME_KEY_UP) {
        for (int k = 0; k < 11; k++) {
            if ((int)e->key == a->profile.keys[k]) {
                bit = 1u << k;
            }
        }
    }
    if (e->type == FW_GAME_KEY_DOWN || e->type == FW_GAME_POINTER_DOWN) {
        a->round.pressed |= bit;
        a->round.held |= bit;
    } else {
        a->round.released |= bit;
        a->round.held &= ~bit;
    }
}
