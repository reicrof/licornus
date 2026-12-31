#include "pregame.h"
void prep_session_begin(PrepSession *s) {
    uint64_t id = s->id + 1;
    *s = (PrepSession){.id = id ? id : 1};
}
bool prep_consumed(const PrepSession *s, const char *id) {
    for (unsigned k = 0; k < s->count; ++k) {
        if (!strcmp(s->consumed[k], id)) {
            return true;
        }
    }
    return false;
}
bool prep_consume(PrepSession *s, const char *id) {
    if (!id || !*id) {
        return false;
    }
    if (prep_consumed(s, id)) {
        return true;
    }
    if (!id || !*id || strlen(id) >= sizeof s->consumed[0] || s->count >= PREP_HISTORY) {
        return false;
    }
    snprintf(s->consumed[s->count++], sizeof s->consumed[0], "%s", id);
    return true;
}
bool prep_timing_valid(LcPregameTiming t) {
    return isfinite(t.cinematic) && isfinite(t.briefing) && isfinite(t.countdown_at) && t.cinematic >= 0 &&
           t.cinematic <= LC_PRESENTATION_LIMIT && t.briefing >= 0 && t.briefing <= LC_PRESENTATION_LIMIT &&
           t.countdown_at >= -1 && t.countdown_at <= t.cinematic + t.briefing &&
           isfinite(t.repeat_countdown_at) && t.repeat_countdown_at >= -1 &&
           t.repeat_countdown_at <= t.briefing;
}
static void phase(PrepFlow *f) {
    f->phase = f->age < f->cinematic_end  ? LC_PREP_CINEMATIC
               : f->age < f->briefing_end ? LC_PREP_BRIEFING
               : f->age < f->go_at        ? LC_PREP_COUNTDOWN
                                          : LC_PREP_PLAYING;
}
void prep_flow_begin(PrepFlow *f, uint64_t session, uint64_t round, LcPregameTiming t, bool cinematic) {
    if (!prep_timing_valid(t)) {
        t = lc_pregame_timing(0, 0);
    }
    *f = (PrepFlow){.session = session, .round = round, .cinematic_end = cinematic ? t.cinematic : 0};
    f->briefing_end = f->cinematic_end + t.briefing;
    f->repeat_countdown = t.repeat_countdown_at < 0 ? t.briefing : t.repeat_countdown_at;
    f->countdown_start =
        cinematic ? (t.countdown_at < 0 ? f->briefing_end : t.countdown_at) : f->repeat_countdown;
    f->go_at = fmax(f->briefing_end, f->countdown_start + 3);
    phase(f);
}
void prep_advance(PrepFlow *f, double dt) {
    if (f->phase == LC_PREP_CLOSED || f->phase == LC_PREP_PLAYING || !isfinite(dt) || dt < 0) {
        return;
    }
    f->age += dt;
    phase(f);
}
static bool contains(const uint64_t *ids, unsigned n, uint64_t id) {
    for (unsigned k = 0; k < n; ++k) {
        if (ids[k] == id) {
            return true;
        }
    }
    return false;
}
void prep_roster(PrepFlow *f, const LcParticipant *players, unsigned count) {
    f->eligible_count = 0;
    for (unsigned k = 0; k < count && k < LC_PLAYERS; ++k) {
        const LcParticipant *p = players + k;
        if (p->id && p->human && p->participant && p->connected &&
            !contains(f->eligible, f->eligible_count, p->id)) {
            f->eligible[f->eligible_count++] = p->id;
        }
    }
    unsigned kept = 0;
    for (unsigned k = 0; k < f->vote_count; ++k) {
        if (contains(f->eligible, f->eligible_count, f->voters[k])) {
            f->voters[kept++] = f->voters[k];
        }
    }
    f->vote_count = kept;
}
bool prep_voted(const PrepFlow *f, uint64_t player) { return contains(f->voters, f->vote_count, player); }
unsigned prep_required(const PrepFlow *f) { return f->eligible_count / 2 + 1; }
bool prep_majority(const PrepFlow *f) {
    unsigned n = 0;
    for (unsigned k = 0; k < f->eligible_count; ++k) {
        n += prep_voted(f, f->eligible[k]);
    }
    return f->phase == LC_PREP_CINEMATIC && f->eligible_count && n >= prep_required(f);
}
bool prep_vote(PrepFlow *f, uint64_t session, uint64_t round, uint64_t player) {
    if (session != f->session || round != f->round || f->phase != LC_PREP_CINEMATIC ||
        !contains(f->eligible, f->eligible_count, player) || prep_voted(f, player) ||
        f->vote_count == LC_PLAYERS) {
        return false;
    }
    f->voters[f->vote_count++] = player;
    return true;
}
void prep_skip(PrepFlow *f) {
    if (!prep_majority(f)) {
        return;
    }
    double remaining = f->cinematic_end - f->age;
    f->cinematic_end -= remaining;
    f->briefing_end -= remaining;
    f->countdown_start = f->age + f->repeat_countdown;
    f->go_at = fmax(f->briefing_end, f->countdown_start + 3);
    f->skipped = true;
    phase(f);
}
LcPresentationTime prep_time(const PrepFlow *f, float dt) {
    double begin = f->phase == LC_PREP_CINEMATIC ? 0 : f->cinematic_end;
    double end = f->phase == LC_PREP_CINEMATIC ? f->cinematic_end : f->briefing_end;
    float elapsed = (float)(f->age - begin);
    return (LcPresentationTime){.phase = f->phase,
                                .elapsed = elapsed,
                                .previous = elapsed - dt,
                                .duration = (float)(end - begin),
                                .dt = dt};
}
bool prep_api_valid(const LcGame *g, char *error, size_t size) {
    const char *why = NULL;
    const LcPractice *p = &g->practice;
    const LcCinematic *c = &g->cinematic;
    if (g->actor_capacity > LC_PLAYERS) {
        why = "Scene actor capacity exceeds the shared cast limit";
    } else if ((unsigned)p->mode > LC_CUSTOM_PRACTICE || (unsigned)c->policy > LC_FIRST_PER_SESSION) {
        why = "Invalid pregame policy";
    } else if (p->state_size > 32u * 1024 * 1024 || c->state_size > 32u * 1024 * 1024 ||
               g->preparation.state_size > 32u * 1024 * 1024) {
        why = "Pregame state exceeds 32 MiB";
    } else if ((g->preparation.state_size || g->preparation.begin || g->preparation.end) &&
               !g->preparation.poll) {
        why = "Preparation needs a polling callback";
    } else if (p->mode == LC_CUSTOM_PRACTICE && (!p->step || !p->draw)) {
        why = "Custom practice needs step and draw";
    } else if ((c->policy != LC_NO_CINEMATIC || c->timing || c->begin || c->step || c->draw || c->end) &&
               (!c->timing || !c->draw)) {
        why = "Presentation needs timing and draw";
    }
    if (why) {
        snprintf(error, size, "%s", why);
    }
    return why == NULL;
}
bool prep_settings_valid(const LcSettings *s) {
    for (unsigned k = 0; k < LC_PREP_VALUES; ++k) {
        if (!isfinite(s->round.value[k]) || !isfinite(s->local.value[k])) {
            return false;
        }
    }
    return true;
}
static bool key_valid(unsigned key) {
    return !key || key == LC_KEY_SPACE || (key >= 'A' && key <= 'Z') || (key >= '0' && key <= '9') ||
           key == '[' || key == ']' || (key >= LC_KEY_ENTER && key <= LC_KEY_F12);
}
unsigned prep_key_variant(unsigned key, unsigned side) {
    switch (key) {
    case LC_KEY_SHIFT:
        return side ? LC_KEY_RIGHT_SHIFT : LC_KEY_LEFT_SHIFT;
    case LC_KEY_CONTROL:
        return side ? LC_KEY_RIGHT_CONTROL : LC_KEY_LEFT_CONTROL;
    case LC_KEY_ALT:
        return side ? LC_KEY_RIGHT_ALT : LC_KEY_LEFT_ALT;
    default:
        return side ? LC_KEY_NONE : key;
    }
}
static bool keys_overlap(unsigned a, unsigned b) {
    for (unsigned side = 0; side < 2; ++side) {
        unsigned key = prep_key_variant(a, side);
        if (key && (key == prep_key_variant(b, 0) || key == prep_key_variant(b, 1))) {
            return true;
        }
    }
    return false;
}
bool prep_bindings_valid(const LcBindings *b) {
    if (b->count > LC_ACTIONS) {
        return false;
    }
    unsigned bits = 0;
    for (unsigned k = 0; k < b->count; ++k) {
        const LcAction *a = &b->actions[k];
        if (!a->id[0] || !memchr(a->id, 0, sizeof a->id) || !a->bit || (a->bit & (a->bit - 1)) ||
            (bits & a->bit)) {
            return false;
        }
        bits |= a->bit;
        for (const char *p = a->id; *p; ++p) {
            if (!((*p >= 'a' && *p <= 'z') || (*p >= '0' && *p <= '9') || *p == '_')) {
                return false;
            }
        }
        for (unsigned j = 0; j < k; ++j) {
            if (!strcmp(a->id, b->actions[j].id)) {
                return false;
            }
        }
        for (unsigned n = 0; n < LC_ACTION_KEYS; ++n) {
            if (!key_valid(a->keys[n])) {
                return false;
            }
            for (unsigned j = 0; a->keys[n] && j <= k; ++j) {
                for (unsigned m = 0; m < (j == k ? n : LC_ACTION_KEYS); ++m) {
                    if (keys_overlap(a->keys[n], b->actions[j].keys[m])) {
                        return false;
                    }
                }
            }
        }
    }
    return !(b->startHeld & ~bits);
}
LcSurface prep_surface(float width, float height, bool embedded, LcRect *viewport) {
    if (!(width > 0 && height > 0)) {
        width = 1280;
        height = 720;
    }
    float aspect = width / height, scale = fminf(width / 1280, height / 720);
    if (embedded) {
        *viewport = (LcRect){646, 202, 594, 334.125f};
        float w = fminf(viewport->w, viewport->h * aspect), h = w / aspect;
        viewport->x += (viewport->w - w) / 2;
        viewport->y += (viewport->h - h) / 2;
        viewport->w = w;
        viewport->h = h;
        return (LcSurface){w * scale, h * scale, aspect};
    }
    return (LcSurface){width, height, aspect};
}
