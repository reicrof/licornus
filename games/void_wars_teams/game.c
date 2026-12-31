#define LC_WITH_VOID_WARS
#include <licornus/game.h>

enum { TEAM_COUNT = 1, FRIENDLY_FIRE };
static void settings(const LcPregameContext *c, LcSettings *out) {
    out->round.value[0] = lc_clamp(out->round.value[0], 2, c->count);
    out->round.value[1] = out->round.value[1] == 1;
}
static LcConfigureResult configure(const LcPregameContext *c, const LcTutorialAction *a, LcSettings *out) {
    if (!c->authority || a->session != c->session || a->round != c->round ||
        a->player != c->players[c->local].id) {
        return LC_REJECT_CHANGE;
    }
    if (a->id == TEAM_COUNT && a->value >= 2 && a->value <= c->count && floorf(a->value) == a->value) {
        out->round.value[0] = a->value;
    } else if (a->id == FRIENDLY_FIRE && (a->value == 0 || a->value == 1)) {
        out->round.value[1] = a->value;
    } else {
        return LC_REJECT_CHANGE;
    }
    return LC_RESTART_PRACTICE;
}
static void tutorial(const LcPregameContext *c, LcTutorial *t) {
    // Keep round controls visible before the scrolling binding reference.
    if (t->count + 4 > LC_GUIDE_BLOCKS) {
        return;
    }
    memmove(t->blocks + 4, t->blocks, t->count * sizeof *t->blocks);
    unsigned bindings = t->count;
    t->count = 0;
    LcGuideBlock *b = lc_guide_add(t, LC_GUIDE_NUMBER, "Teams");
    b->id = TEAM_COUNT;
    b->value = c->settings.round.value[0];
    b->minimum = 2;
    b->maximum = c->count;
    b->increment = 1;
    b->disabled = !c->authority || c->count == 2;
    LcRound round = lc_pregame_round(c);
    LcTeams teams;
    unsigned count = lc_teams(&teams, &round, (unsigned)b->value);
    b = lc_guide_add(t, LC_GUIDE_TEXT_BLOCK, "");
    size_t used = 0;
    for (unsigned j = 0; j < count && used < sizeof b->text; ++j) {
        used += snprintf(b->text + used, sizeof b->text - used, "%sT%u · %u HP", j ? "    " : "", j + 1,
                         30 * teams.size[j]);
    }
    for (int fire = 0; fire < 2; fire++) {
        b = lc_guide_add(t, LC_GUIDE_CHOICE,
                         fire ? "Friendly fire on, including your own base" : "Friendly fire off");
        b->id = FRIENDLY_FIRE;
        b->value = fire;
        b->selected = c->settings.round.value[1] == fire;
        b->disabled = !c->authority;
    }
    t->count += bindings;
}
static void initialize(void *data, LcRound *r, const LcPregameContext *context) {
    const LcSettings *s = context ? &context->settings : NULL;
    unsigned teams = s ? (unsigned)lc_clamp(s->round.value[0], 2, r->count) : 2;
    start_sector(data, r, teams, s && s->round.value[1] == 1);
}
LC_GAME(.id = "void_wars_teams", .state_size = sizeof(Sector), .initialize = initialize, .step = step,
        .draw = draw, .bindings = bindings, .practice = {.mode = LC_GAME_PRACTICE}, .settings = settings,
        .configure = configure, .tutorial = tutorial, .badge = "Squadron ace",
        .description = "Destroy two enemy bases or four enemy ships.")
