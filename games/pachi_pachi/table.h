static const unsigned wood = 0x582f15;
static void chair(LcScene *s, unsigned i, float x, float z, float yaw, float age, int direction,
                  float now) {
    lc_trapdoor(s, x, z, yaw, age / .25f);
    if (age >= .25f && age < 2.4f) {
        unsigned tick = (unsigned)(age * 60);
        if (tick % 8 == 0) {
            lc_burst(s, LC_FIRE, x, -.59f, z, 0xff6209, tick + i);
        }
        if (age >= 1.55f && tick % 12 == 0) {
            lc_burst(s, LC_SMOKE, x, -.2f, z, 0x6f7480, tick + i);
        }
        if (age >= 1.1f && age < 1.92f) {
            lc_confetti(s, x, z, age - 1.1f, 0, true);
        }
    }
    if (age >= 1.1f) {
        return;
    }
    float fall = lc_clamp((age - .25f) / .85f, 0, 1), y = -3.4f * fall * fall;
    LcBox *seat = lc_box(s, x, y + .22f, z, .65f, .15f, .65f, wood);
    LcBox *back = lc_box(s, x + .3f * sinf(yaw), y + .55f, z + .3f * cosf(yaw), .65f, .7f, .12f, wood);
    if (seat && back) {
        seat->yaw = back->yaw = yaw;
    }
    const char *pose = age >= 0        ? "fall_seated"
                       : direction < 0 ? "point_left"
                       : direction > 0 ? "point_right"
                                       : "seated";
    lc_actor(s, i, x, y, z, yaw + LC_PI, pose, now);
    lc_face(s, i, age >= 0 ? "scared" : direction ? "focused" : "smile");
}
static void base(LcScene *s) {
    s->blackStage = s->minimalHud = true;
    lc_box(s, 0, -15, 0, 240, .1f, 240, 0x010101);
}
static void prompt(const Table *t, const LcRound *r, LcScene *s) {
    LcCanvas *c = &s->canvas;
    bool mine = t->phase == SELECTING && !t->selector;
    bool move = waiting(t, 0);
    int who = t->phase == FINISHED    ? t->winner
              : t->phase == SELECTING ? (mine ? t->choice : t->selector)
                                      : t->target;
    const char *title = t->phase == FINISHED    ? (who < 0 ? "DRAW" : "LAST HANDS STANDING")
                        : mine                  ? "YOUR TURN"
                        : move                  ? "REACT NOW"
                        : t->phase == HOLDING   ? "HOLD YOUR HANDS!"
                        : t->phase == SELECTING ? "CHOOSING"
                                                : "RECEIVER CONFIRMED";
    char hint[80];
    if (t->seats[0].out) {
        snprintf(hint, sizeof hint, "%s", r->practice ? "Space to retry" : "Eliminated");
    } else if (mine) {
        snprintf(hint, sizeof hint, "A / D to choose    Space to send");
    } else if (move) {
        snprintf(hint, sizeof hint, "%s   %s", needed(t, 0) < 0 ? "A" : "D",
                 t->seats[0].moves ? "TOWARD" : "AWAY");
    } else {
        snprintf(hint, sizeof hint, "%u points", t->seats[0].score);
    }
    unsigned color = t->phase == SELECTING ? 0xffba1e : 0x3dff85;
    lc_heading(s, "%s     %s", title, hint);
    float left = 412;
    // The far receiver's marker can sit behind the prompt. Move the
    // prompt to the opposite edge for that choice.
    float top = who >= 0 && cosf(who * 2 * LC_PI / t->count) < -.8f ? 592 : 16;
    lc_panel(c, left, top, 456, 98, 7, 0x131922, 242);
    lc_panel(c, left + 12, top + 13, 6, 71, 3, color, mine ? 190 + 60 * sinf(6 * r->time) : 255);
    lc_text(c, left + 30, top + 10, 301, 18, color, "%s", title);
    if (t->phase < HOLDING) {
        lc_text(c, left + 362, top + 10, 81, 24, 0xffffff, "%.1fs", fmaxf(0, t->until - r->time));
        lc_panel(c, left + 1, top + 94, 454 * lc_clamp((t->until - r->time) / window(t), 0, 1), 4, 2, color,
                 255);
    }
    if (who >= 0 && (unsigned)who < r->count) {
        lc_name(c, left + 30, top + 32, 308, 24, 0xffffff, who);
    } else if (who >= 0) {
        lc_text(c, left + 30, top + 32, 220, 24, 0xffffff, "Guest");
    }
    lc_text(c, left + 30, top + 62, 390, move ? 22 : 17, 0xfff9ee, "%s", hint);
    lc_text(c, 30, 663, 300, 17, 0xffffff, "%d still seated     %u points     %.0f s", t->alive,
            t->seats->score, ceilf(fmaxf(0, 120 + t->start - r->time)));
}
static void draw(const void *data, const LcRound *r, LcScene *s) {
    const Table *t = data;
    float radius = fmaxf(2.6f, t->count * .31f);
    base(s);
    lc_stage_lighting(s, radius, r->tick, 0x236e94);
    lc_look_at(s, (LcVec){0, radius * 1.6f + 2, radius * 1.8f + 2}, (LcVec){0, .7f, 0}, .85f);
    s->orthoHeight = 2 * (radius + 2);
    s->nameplates = true;
    lc_radial_prop(s, "table", .8f, radius - .6f, wood);
    s->propHeight[s->props - 1] = .24f;
    lc_radial_prop(s, "table", .35f, .3f, wood);
    s->propHeight[s->props - 1] = .7f;
    for (int i = 0; i < t->count; ++i) {
        const Seat *p = t->seats + i;
        float yaw = 2 * LC_PI * i / t->count, x = radius * sinf(yaw), z = radius * cosf(yaw);
        int dir = t->phase != SELECTING && p->moves ? (p->moves == 1 ? 1 : -1) * away(t, i) : 0;
        chair(s, i, x, z, yaw, p->out ? r->time - p->dropped : -1, dir, r->time);
        if (p->out) {
            continue;
        }
        lc_score_label(s, i, p->score);
        if (t->phase == FINISHED && i == t->winner) {
            lc_confetti(s, x, z, 2.5f + r->time - t->until, r->color[i], false);
        }
        bool selected = t->phase == SELECTING && t->selector == 0 && i == t->choice;
        if (selected || ((t->phase == REACTING || t->phase == HOLDING) && i == t->target)) {
            lc_beacon(s, (LcVec){x, 2.12f, z}, selected ? 0xffba1e : 0x3dff85, .7f, .75f);
            if (lc_prop(s, "pointer", x, 2.55f + .06f * sinf(r->time * 7), z, 0, 1,
                        selected ? 0xffba1e : 0x3dff85)) {
                s->propTilt[s->props - 1] = s->pitch;
            }
        }
    }
    prompt(t, r, s);
}
static LcPregameTiming intro_timing(const LcPregameContext *ctx) {
    (void)ctx;
    return lc_pregame_timing(13, 0);
}
static void intro_draw(const void *data, const LcPregameContext *ctx, const LcPresentationTime *t,
                       LcScene *s, LcPresentationOverlay *overlay) {
    (void)data;
    (void)ctx;
    (void)overlay;
    float age = t->elapsed;
    base(s);
    lc_stage_lighting(s, 3, (unsigned)(age * 60), 0x236e94);
    lc_look_at(s, (LcVec){0, 4, 10}, (LcVec){0, .9f, -1.2f}, .85f);
    s->orthoHeight = 6.4f;
    lc_box(s, 0, 0, -24, 100, 80, .1f, 0x010101);
    for (int i = 0; i < 4; i++) {
        float x = (1.5f - i) * 1.75f, z = -1.8f + .075f * x * x;
        int dir = i == 1 ? (age < 5.5f ? 0 : age < 7.5f ? -1 : 1) : i == 0 && age > 3.35f && age < 4.35f;
        chair(s, i, x, z, LC_PI - x * .05236f, i == 3 ? age - 9 : -1, dir, age);
        if ((i == 0 && age < 4) || i == 2 || (i == 1 && age >= 4) || (i == 3 && age >= 4 && age < 10.1f)) {
            const char *role = i == 0   ? "SENDER"
                               : i == 2 ? (age < 4 ? "CHOOSE" : "RECEIVER")
                               : i == 3 ? (age < 9 ? "REACT" : "MISSED")
                                        : (age < 5.5f   ? "REACT"
                                           : age < 7.5f ? "AWAY"
                                                        : "TOWARD");
            lc_text(&s->canvas, 600 + x * 112.5f, 149 + 5 * x * x, 113, 17, 0xffffff, "%s", role);
        }
        if (i == (age < 1.5f ? 1 : 2)) {
            lc_prop(s, "pointer", x, 2, z, 0, 1, age >= 4 ? 0x3dff85 : 0xffba1e);
        }
    }
    for (int k = -8; k <= 8; ++k) {
        float x = k * .48f;
        LcBox *b = lc_box(s, x, .65f, -1.13f + .075f * x * x, .575f, .12f, .85f, wood);
        if (b) {
            b->yaw = -atanf(.15f * x);
        }
    }
    const float at[] = {4, 5.5f, 7.5f, 9, 9.25f, 9.25f};
    const char *cue[] = {"pachi1_1", "pachi2_2", "pachi2_3", "door", "cry3", "flame"};
    for (int i = 0; i < 6; i++) {
        if (lc_presentation_crossed(t, at[i])) {
            lc_cue(&s->audio, cue[i], LC_EFFECT, 0);
        }
    }
    const char *tip = age < 4      ? "Choose who receives the pachi-pachi."
                      : age < 5.5f ? "The receiver's neighbors make two hand moves."
                      : age < 7.5f ? "First, move hands away from the receiver."
                      : age < 9    ? "Then move hands toward the receiver."
                                   : "Miss a reaction and you fall!";
    lc_text(&s->canvas, 270, 95, 745, 26, 0xffdf74, "%s", tip);
}
