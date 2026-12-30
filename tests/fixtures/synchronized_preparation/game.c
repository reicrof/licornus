#include <licornus/game.h>
#undef NDEBUG
#include <assert.h>
#ifndef FIXTURE_ID
#define FIXTURE_ID "synchronized_preparation"
#endif
#ifndef PRACTICE_MODE
#define PRACTICE_MODE LC_NO_PRACTICE
#endif
typedef struct {
    unsigned magic, polls, revision, payload;
} Prepared;
typedef struct {
    unsigned magic;
    double start;
} Practice;
typedef struct {
    unsigned payload;
    double start;
} Live;
typedef struct {
    double start;
} Presentation;
static void begin(void *data, const LcPregameContext *c) {
    Prepared *p = data;
    assert(!p->magic && c->prepared == data);
    p->magic = 0x1234;
    p->revision = c->settings.round.revision;
}
static LcLoading prepare(void *data, const LcPregameContext *c, LcSettings *draft) {
    Prepared *p = data;
    assert(p->magic == 0x1234 && c->prepared == p);
    LcLoading out = {.state = LC_LOAD_PENDING, .refresh = true};
    if (p->revision != c->settings.round.revision) {
        p->revision = c->settings.round.revision;
        p->polls = 0;
    }
    if (c->settings.round.value[0] == 2) {
        draft->round.value[0] = 0;
        out.state = LC_LOAD_FAILED;
        snprintf(out.reason, sizeof out.reason, "Delivery failed; retry");
        return out;
    }
    if (c->settings.round.value[0] == 3) {
        draft->round.value[3] = NAN;
        return out;
    }
    if (c->settings.round.value[0] == 5) {
        snprintf(out.reason, sizeof out.reason, "Waiting for the selected chart");
        return out;
    }
    if (c->settings.round.value[0] == 4) {
        p->polls = 4; // A configuration delivery can complete preparation immediately.
    } else {
        ++p->polls;
    }
    snprintf(out.reason, sizeof out.reason, "Loading shared chart: %u", p->polls);
    if (p->polls >= 4) {
        const LcAudioAsset *asset = lc_audio_asset(c, "pulse");
        assert(asset);
        if (c->resources == LC_LOAD_READY) {
            assert(asset->state == LC_LOAD_READY && asset->duration > 1.9);
            p->payload = 123;
            out.state = LC_LOAD_READY;
        }
    }
    // Externally delivered settings rebuild the guide without a UI action.
    if (p->polls == 2 && draft->round.value[3] != 7) {
        draft->round.value[3] = 7;
    }
    return out;
}
static void end(void *data, const LcPregameContext *c) {
    Prepared *p = data;
    assert(p->magic == 0x1234 && c->prepared == p);
    p->magic = 0;
    puts("PASS preflight end before release");
}
static void tutorial(const LcPregameContext *c, LcTutorial *t) {
    const Prepared *p = c->prepared;
    t->count = 0;
    char label[80];
    snprintf(label, sizeof label, "Delivered %.0f, poll %u", c->settings.round.value[3], p ? p->polls : 0);
    lc_guide_add(t, LC_GUIDE_TEXT_BLOCK, label);
}
static LcConfigureResult configure(const LcPregameContext *c, const LcTutorialAction *action,
                                   LcSettings *draft) {
    (void)c;
    if (action->id != 1 || action->value < 0 || action->value > 5) {
        return LC_REJECT_CHANGE;
    }
    draft->round.value[0] = action->value;
    return action->value >= 4 ? LC_RESTART_PRACTICE : LC_APPLY_CHANGE;
}
static bool ready(const LcPregameContext *c, const void *practice, char *reason, size_t capacity) {
    (void)reason;
    (void)capacity;
    assert(c->resources == LC_LOAD_READY && ((const Prepared *)c->prepared)->payload == 123);
    assert((practice != NULL) == (PRACTICE_MODE == LC_CUSTOM_PRACTICE));
    return true;
}
static void initialize(void *data, LcRound *r, const LcPregameContext *c) {
    const Prepared *p = c->prepared;
    assert(p && p->magic == 0x1234 && p->payload == 123);
    *(Live *)data = (Live){.payload = p->payload, .start = r->audio.clock};
}
static void step(void *data, LcRound *r) {
    assert(((Live *)data)->payload == 123);
    (void)r;
}
static void draw(const void *data, const LcRound *r, LcScene *s) {
    assert(((const Live *)data)->payload == 123);
    lc_camera(s, 0, 2, 5, 0, -.2f, .8f);
    if (r->practice) {
        s->tracks[2] = (LcAudioCommand){.action = LC_AUDIO_PLAY,
                                        .id = "pulse",
                                        .start = ((const Live *)data)->start,
                                        .gain = .1f,
                                        .loop = true};
    }
}
static void practice_begin(void *data, const LcPregameContext *c) {
    assert(((const Prepared *)c->prepared)->payload == 123);
    *(Practice *)data = (Practice){.magic = 0x5678, .start = c->round_info.audio.clock};
}
static void practice_step(void *data, const LcPregameContext *c, const LcInput *input, float dt) {
    assert(((Practice *)data)->magic == 0x5678 && ((const Prepared *)c->prepared)->magic == 0x1234);
    assert(dt > 0);
    (void)input;
}
static void practice_draw(const void *data, const LcPregameContext *c, LcScene *s,
                          LcPresentationOverlay *o) {
    (void)c;
    (void)o;
    assert(((const Practice *)data)->magic == 0x5678);
    lc_camera(s, 0, 2, 5, 0, -.2f, .8f);
    s->tracks[2] = (LcAudioCommand){.action = LC_AUDIO_PLAY,
                                    .id = "pulse",
                                    .start = ((const Practice *)data)->start,
                                    .gain = .1f,
                                    .loop = true};
}
static void practice_end(void *data, const LcPregameContext *c) {
    assert(((Practice *)data)->magic == 0x5678 && ((const Prepared *)c->prepared)->magic == 0x1234);
    ((Practice *)data)->magic = 0;
    puts("PASS practice end with preparation still alive");
}
static LcPregameTiming timing(const LcPregameContext *c) {
    (void)c;
    return (LcPregameTiming){
        .cinematic = .2f, .briefing = .15f, .countdown_at = 0, .repeat_countdown_at = 0};
}
static void presentation_begin(void *data, const LcPregameContext *c, LcPrepPhase phase) {
    assert(((const Prepared *)c->prepared)->payload == 123);
    if (phase == LC_PREP_CINEMATIC) {
        ((Presentation *)data)->start = c->round_info.audio.clock + .1;
    }
}
static void presentation_draw(const void *data, const LcPregameContext *c, const LcPresentationTime *t,
                              LcScene *s, LcPresentationOverlay *o) {
    (void)c;
    (void)o;
    lc_camera(s, 0, 2, 5, 0, -.2f, .8f);
    if (t->phase == LC_PREP_CINEMATIC) {
        double start = ((const Presentation *)data)->start;
        s->tracks[0] = (LcAudioCommand){.action = LC_AUDIO_PLAY,
                                        .id = "pulse",
                                        .start = start,
                                        .offset = .2,
                                        .gain = .1f,
                                        .loop = true};
        s->tracks[1] = (LcAudioCommand){
            .action = LC_AUDIO_PLAY, .kind = LC_AUDIO_SPEECH, .id = "pulse", .start = start, .gain = .1f};
    }
}
LC_GAME(.id = FIXTURE_ID, .state_size = sizeof(Live), .step = step, .draw = draw, .initialize = initialize,
        .configure = configure, .tutorial = tutorial, .ready = ready,
        .preparation = {.state_size = 65543, .begin = begin, .poll = prepare, .end = end},
        .practice = {.mode = PRACTICE_MODE,
                     .state_size = 65549, // Distinctive size for external allocation failure injection.
                     .begin = practice_begin,
                     .step = practice_step,
                     .draw = practice_draw,
                     .end = practice_end},
        .cinematic = {.policy = LC_FIRST_PER_SESSION,
                      .state_size = sizeof(Presentation),
                      .timing = timing,
                      .begin = presentation_begin,
                      .draw = presentation_draw},
        .badge = "", .description = "")
