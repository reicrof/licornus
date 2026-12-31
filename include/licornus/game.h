#pragma once
// Licornus game ABI. The runtime contract fixes the layouts of all shared value types.
// A game owns only its zero-initialized state, never host resources.
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <math.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#define LC_API 7
#include "input.h"
#include "audio.h"
#define LC_PLAYERS 20
#include "canvas.h"
#define LC_PI 3.14159265f
#define LC_BOXES 768
#define LC_RADIAL_LIMIT 6144
enum {
    ACTION = 1,
    LEFT = 2,
    RIGHT = 4,
    BOOST = 8,
    GUARD = 16,
    THROW = 32,
    RECALL = 64,
    AIM_LEFT = 128,
    AIM_RIGHT = 256,
    AIM_UP = 512,
    AIM_DOWN = 1024,
    SPRINT = 2048
};
typedef struct {
    float x, y, z;
} LcVec;
typedef struct {
    LcVec at;
    float yaw, scale;
    uint32_t color;
    char name[32];
} LcProp;
typedef struct {
    LcVec at, size;
    float yaw, tilt;
    uint32_t color;
} LcBox;
typedef struct {
    LcVec at;
    float yaw, scale, time;
    char clip[32];
} LcActor;
typedef enum { LC_SPARK, LC_FIRE, LC_SMOKE, LC_BLAST, LC_DUST, LC_BLOOD, LC_CUSTOM_BURST } LcEffect;
typedef struct {
    LcVec at;
    unsigned kind, color, seed;
} LcBurst;
typedef struct {
    LcVec at, color;
    float intensity, radius;
    bool shadow;
} LcPointLight;
// A seeded transient, with lifetime in seconds and velocity in world units per second.
typedef struct {
    LcVec velocity;
    float life, radius, endRadius, spread, gravity, opacity;
    unsigned count;
} LcParticles;
// Timed one-shots. Dialogue shares one voice, independent of simultaneous effects.
typedef enum { LC_EFFECT, LC_VOICE, LC_ANNOUNCEMENT } LcCueKind;
enum { LC_CUES = 6 };
typedef struct {
    char id[48];
    unsigned kind;
    float delay;
} LcCue;
typedef struct {
    unsigned count;
    LcCue cues[LC_CUES];
} LcCues;
// Semantic regions of the shared humanoid. The host resolves joints and wardrobe pieces.
typedef enum { LC_LEFT_ARM, LC_RIGHT_ARM, LC_LEFT_LEG, LC_RIGHT_LEG, LC_HEAD, LC_REGION_COUNT } LcRegion;
enum { LC_FRAGMENTS = 20 };
typedef struct {
    LcVec at;
    float yaw, pitch;
    unsigned player, region;
} LcFragment;
typedef struct {
    unsigned regions;
    LcVec velocity[LC_REGION_COUNT];
} LcSeparation;
// A bounded event journal, kept in game state and published with the scene.
// Coordinates are centimetres relative to the patch. Heading uses lc_bearing.
enum { LC_CONTACTS = 320 };
typedef struct {
    uint16_t tick;
    int16_t x, z;
    uint8_t yaw, impact;
} LcContact;
typedef struct {
    LcVec center;
    float width;
    unsigned sequence, tick;
    LcContact contacts[LC_CONTACTS];
} LcSand;
// Optional extended history for busy courses. Large detonations never
// contend with footsteps for a slot. All coordinates are in world metres.
typedef struct {
    LcVec at;
    float radius;
    unsigned tick;
} LcSandBlast;
enum { LC_LONG_CONTACTS = 2048 };
typedef struct {
    LcContact contacts[LC_LONG_CONTACTS];
    unsigned sequence, count;
    float recovery;
    LcSandBlast blast[2];
} LcSandHistory;
static inline void lc_imprint(LcSand *sand, unsigned tick, LcVec p, float heading, bool impact) {
    float x = p.x - sand->center.x, z = p.z - sand->center.z;
    if (!(sand->width > 0 && sand->width <= 500 && fabsf(x) < sand->width * .5f &&
          fabsf(z) < sand->width * .5f && fabsf(p.y - sand->center.y) < .15f && isfinite(heading))) {
        return;
    }
    sand->contacts[sand->sequence++ % LC_CONTACTS] =
        (LcContact){(uint16_t)tick, (int16_t)lroundf(x * 100), (int16_t)lroundf(z * 100),
                    (uint8_t)lroundf(remainderf(heading, 2 * LC_PI) * (128 / LC_PI)), impact};
}
// The journal covers a square of sand.width metres. For a shallow layer on
// an existing ground plane, crop it to the receiver and specify its finish.
typedef struct {
    float width, length, thickness;
    unsigned loose, packed;
} LcSandCover;
enum { LC_SAND_TRACKS = 192 };
typedef enum { LC_TRACK_SLIDE, LC_TRACK_DRAG, LC_TRACK_SKID } LcSandTrackKind;
typedef struct {
    uint16_t tick;
    int16_t ax, az, bx, bz;
    uint8_t kind, source; // The final byte was padding in the original SDK 6 layout.
} LcSandTrack;
typedef struct {
    unsigned sequence;
    LcSandTrack ring[LC_SAND_TRACKS];
} LcSandTracks;
// Ordered world stamps. Keep the ring in round state, then publish it with
// the ground prop. A replay can begin after the original hit.
enum { LC_MARKS = 128 };
typedef enum {
    LC_BLOOD_POOL = 1,
    LC_BLOOD_SPRAY,
    LC_BLOOD_DROPS,
    LC_SCORCH,
    LC_TREAD,
    LC_DART,
    LC_DART_WALL
} LcMarkKind;
typedef struct {
    LcVec at;
    float radius, rotation;
    unsigned tick, kind;
} LcMark;
typedef struct {
    unsigned sequence;
    LcMark ring[LC_MARKS];
} LcMarks;
typedef enum { LC_ABILITY_NONE, LC_ABILITY_READY, LC_ABILITY_ACTIVE, LC_ABILITY_COOLDOWN } LcAbilityState;
typedef struct {
    bool valid;
    unsigned player;
    LcRegion region; // LC_REGION_COUNT for the torso
    LcVec at, from, direction;
} LcHit;
typedef struct {
    unsigned seat; // one-based to keep ordinary props unbound
    char joint[32];
} LcAttachment;
// Local media use world metres. A shaft's position is its opening and its
// size is the opening width, vertical drop and optional slot length.
typedef enum { LC_MIST, LC_GLOW, LC_PLUME, LC_SHAFT } LcVolumeKind;
typedef struct {
    LcVolumeKind kind;
    LcVec at, size;
    unsigned color;
    float density, scatter;
} LcVolume;
// A copy of this presentation is all a replay needs. No asset pointers.
typedef struct {
    LcVec eye;
    float yaw, pitch, fov;
    LcActor actor[LC_PLAYERS];
    unsigned props;
    LcProp prop[128];
    unsigned boxes;
    LcBox box[LC_BOXES];
    char hud[96], detail[128];
    float meter;
    bool night, reticle;
    LcVec logoAt;
    float logoSize;
    // Tail extension preserves the original SDK 1 offsets used by existing packages.
    char face[LC_PLAYERS][32];
    unsigned logoFirst, logoCount;
    LcVec logoLocal;
    float logoDepth;
    // Zero-initialized options keep older games on the default perspective view.
    float orthoHeight;
    bool nameplates, blackStage;
    uint16_t nameplateFadeDistance; // World units to nearly invisible. Zero disables fading.
    unsigned charges, capacity;
    float refill;
    LcVec clickCenter;
    float clickRadius;
    float propHeight[128];
    // Transient commands are recorded with the frame that originated them.
    LcBurst bursts[32];
    unsigned burstCount;
    float ability;
    unsigned abilityKey;
    char abilityLabel[24];
    float propTilt[128];
    float propWeights[128][4];
    LcVec fallVelocity[LC_PLAYERS];
    unsigned falling;
    LcCues audio;
    LcAudioCommand tracks[LC_AUDIO_TRACKS];
    float propRotation[128][4]; // XYZW. Zero leaves the existing yaw/tilt unchanged.
    bool minimalHud;            // Let the player reveal the status panel on demand.
    char itemLabel[32];
    unsigned hidden[LC_PLAYERS], fragments;
    LcFragment fragment[LC_FRAGMENTS];
    float actorPitch[LC_PLAYERS], vitality;
    char vitalityLabel[24];
    bool bloodyCuts;
    unsigned groundProp, markTick;
    LcMarks marks;
    // Append-only SDK extension. The host owns changing collider sets and poses.
    LcSeparation separation[LC_PLAYERS];
    unsigned windTrails, windTick;
    bool floorMarks;
    unsigned hiddenActors;
    LcAbilityState abilityState;
    unsigned itemAction;
    bool itemUnavailable, customReticle;
    float reticleX, reticleY;
    // Recovery is presentation, with an explicit game-owned clock. Append only.
    unsigned recovering;
    float recoveryTime[LC_PLAYERS];
    // Compact cyclic scenery and non-humanoid player labels. Older modules
    // leave this tail zeroed, so their scenes retain their original layout.
    unsigned radialFirst, radialLength, radialCopies, labelOnly;
    bool boardView;
    LcCanvas canvas;
    unsigned mounted;
    LcAttachment mount[128];
    unsigned scoredLabels;
    int labelScore[LC_PLAYERS];
    float boardLight; // positive for flat lighting on an orthographic board
    union {
        LcPlot plot;
        LcSprites sprites;
    };
    // Repeat rigid world props with individual placements without using attachment slots.
    unsigned copies;
    struct {
        LcVec at;
        float yaw, pitch;
        unsigned source;
    } copy[256];
    LcVec sunDirection, sunColor, ambient;
    bool spriteLayer;
    // Non-participant instances share prepared wardrobe models and motion bindings.
    unsigned extras;
    struct {
        unsigned source;
        LcActor actor;
    } extra[64];
    bool freeCursor;
    float fogStart, fogEnd, fogStrength;
    LcVec fogColor;
    unsigned skyProp;
    unsigned lights;
    LcPointLight light[8];
    uint8_t radiance[LC_BOXES]; // sixteenths of linear RGB
    LcParticles particle[32];
    float bloomStrength, bloomThreshold;
    // The host zeroes the tail before calling older modules.
    unsigned plotSectors;
    struct {
        char clip[32];
        float time, weight;
    } blend[LC_PLAYERS];
    struct {
        LcVec at;
        float radius, remaining;
        unsigned color;
    } warning;
    uint32_t upperBody;
    uint8_t propGain[128];
    LcSand sand;
    bool scenery; // Include the game’s immutable world placements in this frame.
    LcSandCover sandCover;
    LcSandTracks sandTracks, bodyTracks; // Host adds solver contacts after the game draws.
    float volumeTime;
    unsigned volumes;
    LcVolume volume[10];
    LcSandHistory sandHistory;
} LcScene;

// Repeat the most recently submitted group of boxes about the world Y axis.
// A replay stores one sector and the count, independent of rendering density.
static inline bool lc_radial_copies(LcScene *s, unsigned first, unsigned count) {
    if (!s || first >= s->boxes || count < 2 || count > 32 || s->radialCopies ||
        (s->boxes - first) * count > LC_RADIAL_LIMIT) {
        return false;
    }
    s->radialFirst = first;
    s->radialLength = s->boxes - first;
    s->radialCopies = count;
    return true;
}
// Opt out of mouse capture while drawing a game-owned selection panel.
static inline void lc_free_cursor(LcScene *s) { s->freeCursor = true; }
static inline void lc_fog(LcScene *s, LcVec linearColor, float start, float end, float strength) {
    if (start >= 0 && end > start && isfinite(end) && isfinite(strength) &&
        isfinite(linearColor.x + linearColor.y + linearColor.z)) {
        s->fogStart = start;
        s->fogEnd = end;
        s->fogStrength = fminf(1, fmaxf(0, strength));
        s->fogColor = linearColor;
    }
}
static inline bool lc_extra(LcScene *s, unsigned source, LcVec at, float yaw, float scale, const char *clip,
                            float seconds) {
    if (!s || source >= LC_PLAYERS || !clip || !*clip || strlen(clip) >= sizeof s->extra[0].actor.clip ||
        s->extras >= sizeof s->extra / sizeof s->extra[0] || !(scale > 0) ||
        !isfinite(at.x + at.y + at.z + yaw + scale + seconds)) {
        return false;
    }
    unsigned i = s->extras++;
    s->extra[i].source = source;
    s->extra[i].actor = (LcActor){.at = at, .yaw = yaw, .time = seconds, .scale = scale};
    strcpy(s->extra[i].actor.clip, clip);
    return true;
}
static inline bool lc_sheet(LcScene *s, const char *image, unsigned background) {
    if (!s || !image || !*image || strlen(image) >= sizeof s->sprites.image || s->plot.count) {
        return false;
    }
    strcpy(s->sprites.image, image);
    s->sprites.background = background;
    s->spriteLayer = s->canvas.images = true;
    return true;
}
static inline void lc_sunlight(LcScene *s, LcVec direction, LcVec color, LcVec ambient) {
    s->sunDirection = direction;
    s->sunColor = color;
    s->ambient = ambient;
}
static inline bool lc_prop_copy(LcScene *s, unsigned source, LcVec at, float yaw, float pitch) {
    if (!s || source >= s->props || source >= 128 || s->mount[source].seat || s->copies >= 256) {
        return false;
    }
    unsigned index = s->copies++;
    s->copy[index].source = source;
    s->copy[index].at = at;
    s->copy[index].yaw = yaw;
    s->copy[index].pitch = pitch;
    return true;
}
static inline void lc_prop_angles(LcScene *s, float pitch, float roll, bool rollFirst) {
    if (!s || !s->props || s->props > 128) {
        return;
    }
    float x = sinf(pitch * .5f), a = cosf(pitch * .5f), z = sinf(roll * .5f), b = cosf(roll * .5f);
    float *q = s->propRotation[s->props - 1];
    q[0] = x * b;
    q[1] = (rollFirst ? -x : x) * z;
    q[2] = a * z;
    q[3] = a * b;
}
static inline void lc_score_label(LcScene *s, unsigned seat, int score) {
    if (s && seat < LC_PLAYERS) {
        s->nameplates = true;
        s->scoredLabels |= 1u << seat;
        s->labelScore[seat] = score;
    }
}
static inline void lc_player_label(LcScene *s, unsigned seat, LcVec at) {
    if (s && seat < LC_PLAYERS) {
        s->nameplates = true;
        s->labelOnly |= 1u << seat;
        s->actor[seat] = (LcActor){.at = at};
    }
}
typedef struct {
#include "round_fields.inc"
} LcRoundInfo;
typedef struct {
    LcVec at;
    float nearDistance, farDistance, gain, pitch;
    char id[32];
} LcLoop;
typedef struct {
#include "round_fields.inc"
    unsigned music; // zero for music.ogg, 1..8 for musicN.ogg, or LC_MUSIC_SILENT
    int points[LC_PLAYERS];
    unsigned pointMask, winners;
    unsigned pointScale; // Integer units per displayed point. Zero keeps integer scoring.
    // Optional game-owned statistics, copied by value for recording and rewind.
    struct {
        char label[12], cell[LC_PLAYERS][16];
    } stats[4];
    unsigned place[LC_PLAYERS];
    unsigned sources;
    struct {
        LcVec at;
        float nearDistance, farDistance;
        char id[32];
    } soundAt[16];
    unsigned loops;
    LcLoop loop[LC_PLAYERS];
    /* Authority inputs use stable session slots. Disconnected humans receive neutral input. */
    bool routedInputs;
    unsigned localPlayer;
    uint32_t humans, bots;
    LcInput inputs[LC_PLAYERS];
} LcRound;
static inline void lc_stat(LcRound *r, unsigned seat, unsigned col, const char *heading, const char *fmt,
                           ...) {
    if (seat >= LC_PLAYERS || seat >= r->count || col >= 4 || !heading || !fmt) {
        return;
    }
    snprintf(r->stats[col].label, sizeof r->stats[col].label, "%s", heading);
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(r->stats[col].cell[seat], sizeof r->stats[col].cell[seat], fmt, ap);
    va_end(ap);
}
static inline void lc_place(LcRound *r, unsigned seat, unsigned place) {
    if (seat < LC_PLAYERS && seat < r->count && place <= r->count) {
        r->place[seat] = place;
    }
}
// Rank a completed round without changing its winner. Equal progress
// shares a place. A game-decided tie break still takes precedence.
static inline void lc_rank_progress(LcRound *r, const float progress[LC_PLAYERS], int winner) {
    for (unsigned i = 0; i < r->count && i < LC_PLAYERS; i++) {
        unsigned place = 1;
        if ((int)i != winner) {
            for (unsigned j = 0; j < r->count && j < LC_PLAYERS; j++) {
                place += (int)j == winner || progress[j] > progress[i];
            }
        }
        lc_place(r, i, place);
    }
}
enum { LC_MUSIC_SILENT = 9 };
static inline LcInput lc_input(const LcRound *r) {
    return (LcInput){.held = r->held,
                     .pressed = r->pressed,
                     .released = r->released,
                     .yaw = r->aimX,
                     .pitch = r->aimY,
                     .pointer = r->pointer,
                     .active = r->inputActive};
}
static inline LcInput lc_player_input(const LcRound *r, unsigned slot) {
    if (!r || slot >= r->count || slot >= LC_PLAYERS) return (LcInput){0};
    return r->routedInputs ? r->inputs[slot] : slot == 0 ? lc_input(r) : (LcInput){0};
}
static inline bool lc_player_bot(const LcRound *r, unsigned slot) {
    return r && slot < r->count && slot < LC_PLAYERS &&
           (r->routedInputs ? (r->bots & (UINT32_C(1) << slot)) != 0 : slot != 0);
}
#include "pregame.h"
#include "network.h"
typedef struct {
    LcVec at;
    float yaw, scale;
} LcPlacement;
typedef struct {
    const char *part;
    uint32_t color;
    unsigned count;
    const LcPlacement *placements;
} LcScenery;

typedef struct {
    uint32_t api, size;
    const char *id, *badge, *description;
    uint32_t state_size;
    bool mouse_aim;
    void (*step)(void *, LcRound *);
    void (*draw)(const void *, const LcRound *, LcScene *);
    void (*preview)(const LcRound *, LcScene *);
    LcPractice practice;
    LcCinematic cinematic;
    // Extend the manifest tutorial with context-dependent content. Called on
    // entry, accepted configuration and preparation refresh, never discovery.
    void (*tutorial)(const LcPregameContext *, LcTutorial *);
    // Reconcile defaults and roster-dependent choices on tutorial entry/roster edits.
    // A value set with revision zero has not yet been initialized.
    void (*settings)(const LcPregameContext *, LcSettings *);
    LcConfigureResult (*configure)(const LcPregameContext *, const LcTutorialAction *, LcSettings *);
    // Optional semantic action map, resolved for the local participant from setup.
    // Empty maps use the host's shared character/action bindings.
    void (*bindings)(const LcPregameContext *, LcBindings *);
    // Called once after zeroing each practice/live state, before its first draw.
    // Copy frozen settings/prepared results into plain live state; never retain pointers.
    // Initialize rules without advancing time, scoring or emitting effects.
    void (*initialize)(void *, LcRound *, const LcPregameContext *);
    // Optional final Start gate, after preparation/resources are ready. The state
    // argument is custom practice state only, or NULL for ordinary/no practice.
    // Return false and a reason to keep the tutorial open without discarding it.
    bool (*ready)(const LcPregameContext *, const void *custom_practice, char *reason, size_t capacity);
    // Reserve at least this many scene actor slots, independent of participants.
    // Zero uses the roster size. Slots use the shared wardrobe; maximum LC_PLAYERS.
    unsigned actor_capacity;
    LcPreflight preparation;
    LcNetwork network;
    // Optional SDK 6 tail. The table belongs to the loaded module. Only the
    // enable bit is recorded, never pointers or thousands of identical poses.
    const LcScenery *scenery;
    unsigned sceneryCount;
} LcGame;
typedef struct LcRuntime LcRuntime;
typedef struct {
    unsigned api, size;
    bool (*has)(const char *id, const char *type);
    unsigned sceneSize;
    unsigned roundSize;
    const LcRuntime *runtime;
} LcHost;
typedef const LcGame *(*LcEntry)(const LcHost *);
#ifdef LC_PACKAGE
#ifdef _WIN32
#define LC_PUBLIC __declspec(dllexport)
#else
#define LC_PUBLIC __attribute__((visibility("default")))
#endif
#define LC_ENTRY licornus_game
#else
#define LC_PUBLIC
#endif
#define LC_GAME(...)                                                                                       \
    LC_PUBLIC const LcGame *LC_ENTRY(const LcHost *h) {                                                    \
        static const LcGame def = {.api = LC_API, .size = sizeof(LcGame), __VA_ARGS__};                    \
        return lc_connect(h) ? &def : NULL;                                                                \
    }
static inline void lc_win(LcRound *r, int p) {
    if (r->winner == -1) {
        r->winner = p;
    }
}
// The original winner field still signals completion to older hosts and tests.
static inline unsigned lc_winners(const LcRound *r) {
    if (r->winner < 0 || r->winner >= LC_PLAYERS) {
        return 0;
    }
    return r->winners ? r->winners : (1u << r->winner);
}
static inline void lc_share_win(LcRound *r, unsigned seats) {
    if (r->winner != -1 || r->count > LC_PLAYERS) {
        return;
    }
    r->winners = seats & ((1u << r->count) - 1);
    for (unsigned k = 0; k < r->count; ++k) {
        if (r->winners & (1u << k)) {
            lc_win(r, k);
            return;
        }
    }
    lc_win(r, -2);
}
static inline void lc_points(LcRound *r, unsigned seat, int points) {
    if (seat < r->count && seat < LC_PLAYERS) {
        r->pointMask |= 1u << seat;
        r->points[seat] = points;
    }
}
static inline unsigned lc_leaders(const LcRound *r, unsigned eligible) {
    unsigned leaders = 0;
    int best = 0;
    for (unsigned k = 0; k < r->count && k < LC_PLAYERS; ++k) {
        if (!(eligible & r->pointMask & (1u << k))) {
            continue;
        }
        if (!leaders || r->points[k] > best) {
            best = r->points[k];
            leaders = 0;
        }
        if (r->points[k] == best) {
            leaders |= 1u << k;
        }
    }
    return leaders;
}
static inline void lc_badge(LcRound *r, unsigned p) {
    if (p < r->count) {
        r->badges |= 1u << p;
    }
}
static inline void lc_highlight(LcRound *r, int p, const char *name, int rank) {
    if (rank > r->rank) {
        r->rank = rank;
        r->hero = p;
        snprintf(r->event, sizeof r->event, "%s", name);
    }
}
// A single name remains the SDK 1 wire format for a single cue. Commas
// cannot occur in manifest IDs. Never truncate an ID into a different cue.
static inline bool lc_sound_at(LcRound *r, const char *id, LcVec at, float nearDistance,
                               float farDistance) {
    if (!id || !*id || strlen(id) >= sizeof r->soundAt[0].id || r->sources >= 16 ||
        !(nearDistance > 0 && farDistance > nearDistance) || !isfinite(farDistance) || !isfinite(at.x) ||
        !isfinite(at.y) || !isfinite(at.z)) {
        return false;
    }
    unsigned k = r->sources++;
    r->soundAt[k].at = at;
    r->soundAt[k].nearDistance = nearDistance;
    r->soundAt[k].farDistance = farDistance;
    strcpy(r->soundAt[k].id, id);
    return true;
}
// Submit each active voice every step. The host owns playback and fades released slots.
static inline bool lc_loop_at(LcRound *r, unsigned slot, const char *id, LcVec at, float nearDistance,
                              float farDistance, float gain, float pitch) {
    if (slot >= LC_PLAYERS || !id || !*id || strlen(id) >= sizeof r->loop[0].id ||
        !(nearDistance > 0 && farDistance > nearDistance && gain >= 0 && gain <= 1 && pitch >= .25f &&
          pitch <= 4) ||
        !isfinite(farDistance) || !isfinite(at.x + at.y + at.z)) {
        return false;
    }
    LcLoop *voice = r->loop + slot;
    *voice = (LcLoop){
        .at = at, .nearDistance = nearDistance, .farDistance = farDistance, .gain = gain, .pitch = pitch};
    strcpy(voice->id, id);
    r->loops |= 1u << slot;
    return true;
}
static inline bool lc_try_sound(LcRound *r, const char *id) {
    if (!id || !*id || strchr(id, ',')) {
        return false;
    }
    size_t n = strlen(r->sound), size = strlen(id);
    if (n + (n != 0) + size >= sizeof r->sound) {
        return false;
    }
    if (n) {
        r->sound[n++] = ',';
    }
    memcpy(r->sound + n, id, size + 1);
    return true;
}
static inline void lc_sound(LcRound *r, const char *id) { (void)lc_try_sound(r, id); }
// Emit once on a fresh scene. Skipping a cinematic cancels its outstanding cues.
static inline bool lc_cue(LcCues *out, const char *id, LcCueKind kind, float delay) {
    if (!id || !*id || strlen(id) >= sizeof out->cues[0].id || out->count >= LC_CUES ||
        !(delay >= 0 && delay <= 10) || (unsigned)kind > LC_ANNOUNCEMENT) {
        return false;
    }
    LcCue *cue = &out->cues[out->count++];
    cue->kind = kind;
    cue->delay = delay;
    memcpy(cue->id, id, strlen(id) + 1);
    return true;
}
// Keep the SDK 1 sequence stable for bundled and separately installed games.
static inline unsigned lc_draw(unsigned *seed, unsigned n) {
    *seed = 1664525 * *seed + 1013904223;
    return n ? (unsigned)(((uint64_t)*seed * n) >> 32) : 0;
}
static inline unsigned lc_rand(LcRound *r, unsigned n) { return lc_draw(&r->seed, n); }
static inline float lc_clamp(float x, float lo, float hi) { return fmaxf(lo, fminf(hi, x)); }
static inline void lc_camera(LcScene *s, float x, float y, float z, float yaw, float pitch, float fov) {
    s->eye = (LcVec){x, y, z};
    s->yaw = yaw;
    s->pitch = pitch;
    s->fov = fov;
}
static inline void lc_look_at(LcScene *s, LcVec eye, LcVec point, float fov) {
    float dx = point.x - eye.x, dy = point.y - eye.y, dz = point.z - eye.z;
    lc_camera(s, eye.x, eye.y, eye.z, atan2f(dx, -dz), atan2f(dy, hypotf(dx, dz)), fov);
}
static inline LcBox *lc_box(LcScene *s, float x, float y, float z, float w, float h, float d,
                            uint32_t color) {
    if (s->boxes >= LC_BOXES) {
        return NULL;
    }
    LcBox *b = &s->box[s->boxes++];
    *b = (LcBox){{x, y, z}, {w, h, d}, 0, 0, color};
    return b;
}
static inline LcBox *lc_segment(LcScene *s, LcVec a, LcVec b, float width, uint32_t color) {
    float dx = b.x - a.x, dy = a.y - b.y, dz = b.z - a.z, span = hypotf(dx, dz);
    if (!(width > 0) || !(span > 0 || fabsf(dy) > 0)) {
        return NULL;
    }
    LcBox *box = lc_box(s, (a.x + b.x) * .5f, (a.y + b.y) * .5f, (a.z + b.z) * .5f, width,
                        width, hypotf(span, dy), color);
    if (box) {
        box->yaw = atan2f(dx, dz);
        box->tilt = atan2f(dy, span);
    }
    return box;
}
static inline void lc_beam(LcScene *s, float ax, float az, float bx, float bz, float y, float width,
                           float height, uint32_t color) {
    float dx = bx - ax, dz = bz - az;
    LcBox *b = lc_box(s, (ax + bx) * .5f, y, (az + bz) * .5f, width, height, hypotf(dx, dz) + width, color);
    if (b) {
        b->yaw = atan2f(dx, dz);
    }
}
static inline bool lc_mark(LcMarks *m, unsigned tick, LcMarkKind kind, LcVec at, float radius,
                           float rotation) {
    if (!(radius > 0) || !isfinite(radius) || !isfinite(rotation) || !isfinite(at.x) || !isfinite(at.y) ||
        !isfinite(at.z) || kind < LC_BLOOD_POOL || kind > LC_DART_WALL ||
        (m->sequence && tick < m->ring[(m->sequence - 1) % LC_MARKS].tick)) {
        return false;
    }
    m->ring[m->sequence++ % LC_MARKS] = (LcMark){at, radius, rotation, tick, kind};
    return true;
}
// Call immediately after successfully adding the stationary floor prop.
static inline void lc_ground_marks(LcScene *s, unsigned tick, const LcMarks *m) {
    s->groundProp = s->props;
    s->markTick = tick;
    if (m) {
        s->marks = *m;
    }
}

// Multiply the latest prop's linear tint for luminous trim. Zero means authored gain.
static inline void lc_prop_gain(LcScene *s, float gain) {
    if (s && s->props && s->props <= 128 && isfinite(gain) && gain > 0) {
        s->propGain[s->props - 1] = (uint8_t)lc_clamp(gain * 16 + .5f, 1, 255);
    }
}
// Project a hazard onto the floor registered with lc_ground_marks.
// A fixed perimeter shows the danger area. The inner ring counts down.
static inline bool lc_ground_warning(LcScene *s, LcVec at, float radius, float remaining, unsigned color) {
    if (!s || !s->groundProp || s->groundProp > s->props || !(radius > 0) ||
        !isfinite(at.x + at.y + at.z + radius + remaining)) {
        return false;
    }
    s->warning.at = at;
    s->warning.radius = radius;
    s->warning.remaining = lc_clamp(remaining, 0, 1);
    s->warning.color = color;
    return true;
}

static inline void lc_burst(LcScene *s, LcEffect kind, float x, float y, float z, unsigned color,
                            unsigned seed) {
    if (s->burstCount < sizeof s->bursts / sizeof *s->bursts) {
        s->bursts[s->burstCount++] = (LcBurst){{x, y, z}, kind, color, seed};
    }
}
// step writes the presentation tick into game state. Live draw observes the next clock.
// A zero-initialized stamp is inactive, including in the opening.
static inline unsigned lc_event_tick(const LcRound *r) { return r->tick + 1; }
static inline bool lc_event_now(const LcRound *r, unsigned stamp) {
    return stamp && stamp == r->tick && r->time >= 0;
}
// Stream velocity-aligned particles past the shoulders of a running actor.
static inline void lc_wind_trail(LcScene *s, unsigned player, unsigned tick) {
    if (player < LC_PLAYERS) {
        s->windTrails |= 1u << player;
        s->windTick = tick;
    }
}
static inline void lc_item(LcScene *s, const char *label, unsigned actions, bool ready) {
    snprintf(s->itemLabel, sizeof s->itemLabel, "%s", label);
    s->itemAction = actions;
    s->itemUnavailable = !ready;
}
static inline void lc_reticle(LcScene *s, float x, float y) {
    s->reticle = s->customReticle = true;
    s->reticleX = lc_clamp(x, 0, 1);
    s->reticleY = lc_clamp(y, 0, 1);
}
static inline void lc_vitality(LcScene *s, float fraction, const char *label) {
    s->vitality = lc_clamp(fraction, 0, 1);
    snprintf(s->vitalityLabel, sizeof s->vitalityLabel, "%s", label);
}
static inline void lc_ability(LcScene *s, unsigned key, float fraction, const char *label) {
    s->abilityKey = key;
    s->ability = lc_clamp(fraction, 0, 1);
    snprintf(s->abilityLabel, sizeof s->abilityLabel, "%s", label);
}
static inline bool lc_prop(LcScene *s, const char *name, float x, float y, float z, float yaw, float scale,
                           unsigned color) {
    if (s->props >= 128 || !name || strlen(name) >= 32 || !(scale > 0)) {
        return false;
    }
    LcProp *p = &s->prop[s->props++];
    *p = (LcProp){.at = {x, y, z}, .yaw = yaw, .scale = scale, .color = color};
    strcpy(p->name, name);
    return true;
}
// Offsets, scale and prop rotations are expressed in joint-local space.
// Invalid joints and removed limbs suppress the prop for this frame.
static inline bool lc_attach(LcScene *s, unsigned seat, const char *joint, const char *part, LcVec offset,
                             float yaw, float scale, unsigned rgb) {
    if (!s || seat >= LC_PLAYERS || !joint || !*joint || strlen(joint) >= sizeof s->mount[0].joint ||
        !lc_prop(s, part, offset.x, offset.y, offset.z, yaw, scale, rgb)) {
        return false;
    }
    LcAttachment *m = &s->mount[s->props - 1];
    m->seat = seat + 1;
    strcpy(m->joint, joint);
    s->mounted |= 1u << seat;
    return true;
}
// One camera-centered background, unpickable and excluded from shadow and probe passes.
static inline bool lc_sky(LcScene *s, const char *name, float radius, unsigned color) {
    if (!s || s->skyProp || !lc_prop(s, name, s->eye.x, s->eye.y, s->eye.z, 0, radius, color)) {
        return false;
    }
    s->skyProp = s->props;
    return true;
}
static inline void lc_bloom(LcScene *s, float strength, float threshold) {
    if (s && strength >= 0 && threshold >= 0 && isfinite(strength + threshold)) {
        s->bloomStrength = strength;
        s->bloomThreshold = threshold;
    }
}
static inline bool lc_point_light(LcScene *s, LcPointLight light) {
    if (!s || s->lights >= 8 || !(light.intensity > 0 && light.radius > 0) ||
        !isfinite(light.at.x + light.at.y + light.at.z + light.color.x + light.color.y + light.color.z +
                  light.intensity + light.radius)) {
        return false;
    }
    s->light[s->lights++] = light;
    return true;
}
// Give the most recently submitted box or segment an unshadowed emissive surface.
static inline bool lc_emission(LcScene *s, float intensity) {
    if (!s || !s->boxes || s->boxes > LC_BOXES || !(intensity > 0) || !isfinite(intensity)) {
        return false;
    }
    s->radiance[s->boxes - 1] = (uint8_t)lc_clamp(intensity * 16 + .5f, 1, 255);
    return true;
}
// Add an emissive underlay to a completed full-screen plot. The ordinary
// canvas still supplies antialiased cores and labels at presentation resolution.
static inline void lc_neon_plot(LcScene *s, float bloom) {
    if (!s || s->spriteLayer || s->boxes || !s->plot.background) {
        return;
    }
    lc_camera(s, 0, 6, 0, 0, -LC_PI * .5f, .8f);
    s->orthoHeight = 36;
    s->boardView = s->blackStage = true;
    lc_bloom(s, bloom, 1.05f);
    lc_box(s, 0, -1, 0, 180, .02f, 40, s->plot.background);
    lc_emission(s, .075f);
    s->plot.background |= 0x99000000u;
    for (unsigned j = 0; j < s->plot.count && j < LC_STROKES && s->boxes < LC_BOXES; j++) {
        LcStroke *p = s->plot.strokes + j;
        if (p->glow < 32 || p->alpha < 65) {
            continue;
        }
        float x = p->x / 160.f - 32, z = p->y / 160.f - 18, u = p->u / 160.f - 32, v = p->v / 160.f - 18;
        float w = fmaxf(1.35f, p->weight / 16.f) * .05f;
        LcBox *b = lc_box(s, (x + u) * .5f, .001f * j, (z + v) * .5f, w, .001f, hypotf(x - u, z - v),
                          p->rgb & 0xffffff);
        if (!b) {
            break;
        }
        b->yaw = atan2f(u - x, v - z);
        lc_emission(s, p->glow * p->alpha / 3000.f);
    }
}
static inline bool lc_emit(LcScene *s, LcVec at, unsigned color, unsigned seed, LcParticles p) {
    if (!s || s->burstCount >= 32 || !p.count || p.count > 256 ||
        !(p.life > 0 && p.life <= 30 && p.radius > 0 && p.endRadius >= 0 && p.opacity >= 0 &&
          p.opacity <= 1 && p.spread >= 0) ||
        !isfinite(p.velocity.x + p.velocity.y + p.velocity.z + p.radius + p.endRadius + p.gravity +
                  p.spread + at.x + at.y + at.z)) {
        return false;
    }
    s->particle[s->burstCount] = p;
    lc_burst(s, LC_CUSTOM_BURST, at.x, at.y, at.z, color, seed);
    return true;
}
static inline void lc_ion_wrist(LcScene *s, unsigned seat, float scale, unsigned color) {
    for (int j = 0; j < 2; j++) {
        lc_attach(s, seat, "RightHand", j ? "disc1" : "disc0", (LcVec){.06f, 0, .12f}, 0, scale,
                  j ? color : 0xadb4cd);
    }
}
// Use one zeroed group per material, part and scale for this draw only.
typedef struct {
    unsigned first;
} LcPropGroup;
static inline bool lc_repeat(LcScene *s, LcPropGroup *group, const char *part, LcVec at, float yaw,
                             float pitch, float scale, unsigned color) {
    if (!s || !group) {
        return false;
    }
    if (group->first) {
        return lc_prop_copy(s, group->first - 1, at, yaw, pitch);
    }
    if (!lc_prop(s, part, at.x, at.y, at.z, yaw, scale, color)) {
        return false;
    }
    group->first = s->props;
    s->propTilt[s->props - 1] = pitch;
    return true;
}
// A rigid track stores equally spaced keys in model space. Placement and
// facing apply to the whole model. Replays retain the sampled transforms only.
typedef struct {
    LcVec at;
    float rotation[4];
} LcPartKey;
// Scale a prop around its vertical axis without stretching its height.
static inline void lc_radial_prop(LcScene *s, const char *name, float y, float scale, unsigned color) {
    if (lc_prop(s, name, 0, y, 0, 0, scale, color)) {
        s->propHeight[s->props - 1] = 1;
    }
}
static inline void lc_charges(LcScene *s, unsigned remaining, unsigned capacity, float fraction) {
    s->capacity = capacity > 12 ? 12 : capacity;
    s->charges = remaining;
    s->refill = lc_clamp(fraction, 0, 1);
}
// Paint the player's mark on a group of co-located props, in their local
// coordinates. The projector faces the rear (-Z) and replaces the chest mark.
static inline void lc_prop_logo(LcScene *s, unsigned first, LcVec center, float size, float depth) {
    if (!s || first >= s->props || !(size > 0 && depth > 0)) {
        return;
    }
    s->logoFirst = first;
    s->logoCount = s->props - first;
    s->logoLocal = center;
    s->logoSize = size;
    s->logoDepth = depth;
}
static inline void lc_hide_region(LcScene *s, unsigned player, LcRegion part) {
    if (player < LC_PLAYERS && (unsigned)part < LC_REGION_COUNT) {
        s->hidden[player] |= 1u << part;
    }
}
static inline bool lc_fragment(LcScene *s, unsigned player, LcRegion region, LcVec pivot, float yaw,
                               float pitch) {
    if (s->fragments >= LC_FRAGMENTS || player >= LC_PLAYERS || (unsigned)region >= LC_REGION_COUNT) {
        return false;
    }
    s->fragment[s->fragments++] = (LcFragment){pivot, yaw, pitch, player, region};
    return true;
}
#include "debris.h"

// Keep issuing this each frame while down. Licornus inherits the actor's
// motion. Add only the extra world-space kick (m/s) to apply on release.
static inline void lc_fall(LcScene *s, unsigned player, LcVec velocity) {
    if (player < LC_PLAYERS) {
        s->falling |= 1u << player;
        s->fallVelocity[player] = velocity;
    }
}
static inline void lc_actor(LcScene *s, unsigned p, float x, float y, float z, float yaw, const char *clip,
                            float t) {
    if (!s || p >= LC_PLAYERS || !clip || strlen(clip) >= 32) {
        return;
    }
    s->actor[p] = (LcActor){.at = {x, y, z}, .scale = 1, .yaw = yaw, .time = t};
    snprintf(s->actor[p].clip, 32, "%s", clip);
}
// Use the same world transform and blend parent-relative joint poses.
static inline void lc_blend_actor(LcScene *s, unsigned player, const char *clip, float time, float weight) {
    if (!s || player >= LC_PLAYERS || !clip || strlen(clip) >= 32 || !isfinite(time + weight)) {
        return;
    }
    s->upperBody &= ~(1u << player);
    strcpy(s->blend[player].clip, clip);
    s->blend[player].time = time;
    s->blend[player].weight = lc_clamp(weight, 0, 1);
}
// Layer a one-shot from the spine down its descendants while preserving the root and legs.
static inline void lc_upper_body(LcScene *s, unsigned seat, const char *clip, float time, float weight) {
    if (!s || seat >= LC_PLAYERS || !clip || strlen(clip) >= 32 || !isfinite(time + weight)) {
        return;
    }
    lc_blend_actor(s, seat, clip, time, weight);
    s->upperBody |= 1u << seat;
}
static inline void lc_face(LcScene *s, unsigned player, const char *expression) {
    if (s && player < LC_PLAYERS) {
        snprintf(s->face[player], sizeof s->face[player], "%s",
                 expression && strlen(expression) < 32 ? expression : "");
    }
}
// These HUD slots share the host's typography and colors in practice and play.
static inline void lc_heading(LcScene *s, const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    vsnprintf(s->hud, sizeof s->hud, fmt, args);
    va_end(args);
}
static inline void lc_detail(LcScene *s, const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    vsnprintf(s->detail, sizeof s->detail, fmt, args);
    va_end(args);
}
static inline void lc_meter(LcScene *s, float f) { s->meter = lc_clamp(f, 0, 1); }

static inline void lc_bind_movement(LcBindings *b) {
    lc_bind(b, "left", LEFT, 'A', LC_KEY_LEFT);
    lc_bind(b, "right", RIGHT, 'D', LC_KEY_RIGHT);
    lc_bind(b, "up", BOOST, 'W', LC_KEY_UP);
    lc_bind(b, "down", GUARD, 'S', LC_KEY_DOWN);
}
#include "geometry.h"
#include "sand.h"
#include "atmosphere.h"
#include "ion.h"
#include "character.h"
#include "camera.h"
#include "runtime.h"

// The first member of each team is slot zero. Return the number of teams dealt.
typedef struct {
    unsigned side[LC_PLAYERS], slot[LC_PLAYERS], members[LC_PLAYERS], size[LC_PLAYERS];
} LcTeams;
static inline unsigned lc_teams(LcTeams *out, LcRound *r, unsigned sides) {
    if (!out || !r || !sides || sides > r->count || r->count > LC_PLAYERS) {
        return 0;
    }
    *out = (LcTeams){0};
    unsigned order[LC_PLAYERS];
    lc_shuffle(&r->seed, order, r->count);
    for (unsigned j = 0; j < r->count; j++) {
        unsigned i = order[j], team = j % sides;
        out->side[i] = team;
        out->slot[i] = out->size[team]++;
        out->members[team] |= 1u << i;
    }
    return sides;
}

// Opt-in mode families stay out of the ABI and unrelated translation units.
#ifdef LC_WITH_VOID_WARS
#include "void_wars/match.h"
#endif
