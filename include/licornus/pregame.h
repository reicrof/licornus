#pragma once
/* Included by game.h after the scene/round/input types. All strings and asset IDs
 * are values. The host owns memory, rendering, input focus and phase transitions. */
enum {
    LC_GUIDE_BLOCKS = 64,
    LC_GUIDE_TEXT = 384,
    LC_PREP_VALUES = 32,
    LC_OVERLAY_ITEMS = 32,
    LC_PRESENTATION_LIMIT = 600
};
typedef enum { LC_NO_CINEMATIC, LC_FIRST_PER_SESSION } LcCinematicPolicy;
typedef enum { LC_NO_PRACTICE, LC_GAME_PRACTICE, LC_CUSTOM_PRACTICE } LcPracticeMode;
typedef enum {
    LC_PREP_TUTORIAL,
    LC_PREP_CINEMATIC,
    LC_PREP_BRIEFING,
    LC_PREP_COUNTDOWN,
    LC_PREP_PLAYING,
    LC_PREP_CLOSED
} LcPrepPhase;
typedef enum { LC_COMPLETED, LC_SKIPPED, LC_ABORTED } LcPresentationEnd;
typedef enum {
    LC_GUIDE_TEXT_BLOCK,
    LC_GUIDE_HEADING,
    LC_GUIDE_CONTROL,
    LC_GUIDE_IMAGE,
    LC_GUIDE_CARD,
    LC_GUIDE_CHOICE,
    LC_GUIDE_NUMBER
} LcGuideKind;
typedef enum {
    LC_GESTURE_PRESS,
    LC_GESTURE_HOLD,
    LC_GESTURE_RELEASE,
    LC_GESTURE_CHORD,
    LC_GESTURE_ALTERNATIVES
} LcGesture;
typedef struct {
    float x, y, w, h;
} LcRect;
typedef struct {
    uint64_t id;
    char name[48];
    uint32_t color;
    bool human, connected, participant;
} LcParticipant;
/* Plain, checkpointable game configuration. Never place handles or pointers here. */
typedef struct {
    float value[LC_PREP_VALUES];
    unsigned revision;
} LcPreparation;
typedef struct {
    LcPreparation round, local; /* round setup and persistent local preferences */
} LcSettings;
typedef enum { LC_REJECT_CHANGE, LC_APPLY_CHANGE, LC_RESTART_PRACTICE } LcConfigureResult;
typedef struct {
    float width, height, aspect; /* current surface in window pixels */
} LcSurface;
typedef struct {
    uint64_t session, round;
    const char *game_id;
    unsigned count, local, seed;
    LcParticipant players[LC_PLAYERS];
    // Embedded by value in API 6. Live round extensions must never move settings.
    LcRoundInfo round_info;
    LcSettings settings;
    LcSurface surface;
    bool authority, reduced_motion;
    const void *prepared; /* borrowed until preparation.end; never store in live state */
    const LcAudioAsset *audio_assets;
    unsigned audio_asset_count;
    LcLoadState resources; /* required host audio resources */
} LcPregameContext;
static inline LcRound lc_pregame_round(const LcPregameContext *context) {
    LcRound r = {0};
    memcpy(&r, &context->round_info, sizeof context->round_info);
    return r;
}
typedef struct {
    LcLoadState state;
    char reason[160];
    bool refresh; /* rebuild guide and bindings even when settings did not change */
} LcLoading;
typedef struct {
    unsigned state_size;
    void (*begin)(void *, const LcPregameContext *);
    // Polled on entry, tutorial ticks, accepted changes and Start, including
    // while unfocused and after READY. The clock need not advance between polls.
    // Do bounded work or poll a task; publish results only here on the host thread.
    // Draft settings pass normal host validation.
    // FAILED suspends polling; Start retries with a fresh instance.
    LcLoading (*poll)(void *, const LcPregameContext *, LcSettings *draft);
    // Exactly once after begin/creation, including cancellation. Cancel/join any
    // owned work here; never leave callbacks or borrowed pointers after return.
    void (*end)(void *, const LcPregameContext *);
} LcPreflight;
static inline const LcAudioAsset *lc_audio_asset(const LcPregameContext *c, const char *id) {
    for (unsigned i = 0; c && id && i < c->audio_asset_count; ++i) {
        if (!strcmp(c->audio_assets[i].id, id)) {
            return &c->audio_assets[i];
        }
    }
    return NULL;
}
typedef struct {
    LcGuideKind kind;
    unsigned id;
    char text[LC_GUIDE_TEXT], binding[96], image[32], detail[LC_GUIDE_TEXT];
    LcGesture gesture;
    float value, minimum, maximum, increment;
    bool disabled, selected;
} LcGuideBlock;
typedef struct {
    char objective[LC_GUIDE_TEXT];
    unsigned count;
    LcGuideBlock blocks[LC_GUIDE_BLOCKS];
} LcTutorial;
typedef struct {
    uint64_t session, round, player;
    unsigned id;
    float value;
} LcTutorialAction;
typedef enum { LC_OVERLAY_TEXT, LC_OVERLAY_IMAGE, LC_OVERLAY_RECT } LcOverlayKind;
typedef struct {
    LcOverlayKind kind;
    LcRect rect; /* normalized to the presentation/practice surface */
    char text[LC_GUIDE_TEXT], image[32];
    uint32_t color;      /* RGB; zero uses the host theme for text */
    float opacity, size; /* size in reference 720p units */
} LcOverlayItem;
typedef struct {
    unsigned count;
    LcOverlayItem items[LC_OVERLAY_ITEMS];
} LcPresentationOverlay;
typedef struct {
    LcPrepPhase phase;
    float elapsed, previous, duration, dt;
} LcPresentationTime;
/* Full timing is relative to cinematic start; repeat timing is relative to
 * briefing start and also applies after Skip. -1 starts countdown after all
 * presentation. Gameplay waits for presentation AND the three-second countdown.
 * The required briefing always follows the optional cinematic. */
typedef struct {
    float cinematic, briefing, countdown_at, repeat_countdown_at;
} LcPregameTiming;
/* Start with sequential timing; change either marker explicitly to overlap. */
static inline LcPregameTiming lc_pregame_timing(float cinematic, float briefing) {
    return (LcPregameTiming){cinematic, briefing, -1, -1};
}
typedef struct {
    LcPracticeMode mode;
    unsigned state_size; /* custom practice only */
    void (*begin)(void *, const LcPregameContext *);
    void (*step)(void *, const LcPregameContext *, const LcInput *, float dt);
    void (*draw)(const void *, const LcPregameContext *, LcScene *, LcPresentationOverlay *);
    void (*end)(void *, const LcPregameContext *);
} LcPractice;
typedef struct {
    LcCinematicPolicy policy;
    unsigned state_size;
    LcPregameTiming (*timing)(const LcPregameContext *);
    void (*begin)(void *, const LcPregameContext *, LcPrepPhase);
    void (*step)(void *, const LcPregameContext *, const LcPresentationTime *);
    void (*draw)(const void *, const LcPregameContext *, const LcPresentationTime *, LcScene *,
                 LcPresentationOverlay *);
    void (*end)(void *, const LcPregameContext *, LcPrepPhase, LcPresentationEnd);
} LcCinematic;
/* Convenience writers are bounded and never allocate. */
static inline LcGuideBlock *lc_guide_add(LcTutorial *t, LcGuideKind kind, const char *text) {
    if (!t || t->count >= LC_GUIDE_BLOCKS) {
        return NULL;
    }
    LcGuideBlock *b = &t->blocks[t->count++];
    *b = (LcGuideBlock){.kind = kind};
    snprintf(b->text, sizeof b->text, "%s", text ? text : "");
    return b;
}
static inline void lc_guide_control(LcTutorial *t, const char *binding, const char *text,
                                    LcGesture gesture) {
    LcGuideBlock *b = lc_guide_add(t, LC_GUIDE_CONTROL, text);
    if (b) {
        b->gesture = gesture;
        snprintf(b->binding, sizeof b->binding, "%s", binding ? binding : "");
    }
}
static inline void lc_guide_image(LcTutorial *t, const char *image, const char *caption) {
    LcGuideBlock *b = lc_guide_add(t, LC_GUIDE_IMAGE, caption);
    if (b) {
        snprintf(b->image, sizeof b->image, "%s", image ? image : "");
    }
}
static inline bool lc_presentation_crossed(const LcPresentationTime *t, float at) {
    return t->previous < at && t->elapsed >= at;
}
static inline LcOverlayItem *lc_overlay_add(LcPresentationOverlay *o, LcOverlayKind kind, LcRect rect,
                                            const char *text) {
    if (!o || o->count >= LC_OVERLAY_ITEMS) {
        return NULL;
    }
    LcOverlayItem *i = &o->items[o->count++];
    *i = (LcOverlayItem){.kind = kind, .rect = rect, .opacity = 1, .size = 20};
    snprintf(kind == LC_OVERLAY_IMAGE ? i->image : i->text,
             kind == LC_OVERLAY_IMAGE ? sizeof i->image : sizeof i->text, "%s", text ? text : "");
    return i;
}
