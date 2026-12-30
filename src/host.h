#pragma once
#include <licornus/game.h>
#include <fieldwork/game.h>
#include <fieldwork/picking.h>
#include <fieldwork/audio.h>
#include <fieldwork/ragdoll.h>
#include "manifest.h"
#include <SDL3/SDL.h>
#include "animation.h"
#include "decals.h"
#include <stdlib.h>
#include <fieldwork/reload.h>
#if FW_GAME_PLUGIN_ABI < 79
#error "Build the integrated Fieldwork SDK with sparse rotation tracks, names and overlays (see README)"
#endif
void particle_init(fw_game_t *);
void particle_frame(fw_game_t *);
bool name_input(fw_game_t *, const char *name);
#define CAP 512
#define STUDIO_SLOT CAP
#define AVATAR_BATCHES ((LC_PLAYERS + LC_FRAGMENTS) * 3)
typedef struct {
    int count;
    char id[MAX_FACES + 1][32];
} FaceList;
#define ARRAY(a) (sizeof(a) / sizeof *(a))
#define SET(dst, ...) snprintf(dst, sizeof(dst), __VA_ARGS__)
#define RATE FW_TICK_RATE
typedef struct {
    char path[620];
    const fw_part_library_t *data;
    bool optional;
} PropLibrary;
typedef struct {
    char id[48], dir[512], title[64], version[32], instructions[220], controls[160], error[240], badge[64],
        description[128];
    int min, max;
    unsigned capabilities, studioTools;
    InputMap input;
    bool dynamic, pool, played, sprint, seenIntro, blood, skinHits, studio;
    Asset effects[MAX_MIXED_EFFECTS];
    int effectCount;
    unsigned partCount;
    char parts[MAX_REQUIRED_PARTS][64];
    PropLibrary props[MAX_LIBRARIES];
    unsigned libraries;
    FaceList faces;
    bool faceRequired[MAX_FACES + 1];
    LcEntry entry;
    SDL_SharedObject *so;
    const LcGame *game;
    Asset clips[MAX_CLIPS];
    int clip_count;
    bool checked, preview, invalid[MAX_CLIPS];
} Item;
typedef struct {
    Clip clip;
    Binding binding;
} Bound;
typedef struct {
    fw_animated_model_t *model;
    const fw_rig_t *rig;
    const fw_motion_t *motion;
    Bound clips[MAX_CLIPS];
    FaceList faces;
    const fw_sprite_atlas_t *ink[30], *stubble;
    fw_overlay_t wound[LC_REGION_COUNT];
    unsigned eyes, hair;
    int fit, beard;
    bool mustache;
    int bodyPieces;
    int n;
} Avatar;
enum {
    BODY,
    OUTFIT,
    HAIR,
    BEARD,
    MOUSTACHE,
    HAT,
    SKIN,
    EYES,
    HAIR_COLOR,
    PLAYER_COLOR,
    METAL1,
    METAL2,
    LEATHER1,
    LEATHER2,
    FABRIC1,
    FABRIC2,
    MISC,
    LOGO,
    LOGO_SIZE,
    LOGO_COLOR,
    FIELDS
};
typedef struct {
    int value[FIELDS];
} Appearance;
typedef struct {
    char signature[8], name[48];
    union {
        Appearance look;
        int value[FIELDS];
    };
    int theme, music, effects, keys[11];
    int reducedMotion;
    int unlocked;
    struct {
        char id[48], title[64], description[128];
    } award[512]; // LIC01 on-disk capacity is independent of catalog size.
} Profile;
typedef enum {
    HOME,
    STUDIO,
    BROWSE,
    SETUP,
    CLOSET,
    OPTIONS,
    AWARDS,
    HOW,
    COUNTDOWN,
    LIVE,
    PAUSED,
    PLAYBACK,
    RESULT,
    BALLOT,
    CHAMPION
} Page;
typedef struct {
    fw_ragdoll_snapshot_t pose[LC_PLAYERS], limb[LC_FRAGMENTS];
} FallFrame;
typedef struct {
    int frame_count, rank, index, hero;
    FallFrame *falls;
    LcScene *frames;
    char label[128];
} Highlight;
typedef struct {
    float x, y, w, h;
    int code, arg;
} Hit;
typedef struct {
    float yaw, pitch, zoom, x, y, lastX, lastY;
    int button;
} Orbit;
void orbit_begin(Orbit *, int, float, float);
void orbit_move(Orbit *, float, float, bool);
void orbit_zoom(Orbit *, float);
void orbit_view(Orbit *, LcScene *, fw_vec3_t, float, float, float);
typedef struct {
    // One reserved Studio tool outside the Quick Play and party lists.
    Item items[CAP + 1];
    struct {
        int bots, model, tab, fit, clip;
        int firstClip, firstModel, layer, logo;
        float time;
        Orbit view;
        Decals draft;
        bool editing, finalView, laser, grid, bones, colliders;
        fw_view_t camera;
        int feedback;
        char hint[80];
    } lab;
    int total, current, page, notice_count, refreshUntil;
    char notice[256];
    Profile profile;
    char save[768];
    Decals decals;
    const fw_sprite_atlas_t *logos;
    struct {
        char id[32];
        const fw_sprite_atlas_t *atlas;
    } sheets[64];
    int sheetCount;
    Avatar avatar[LC_PLAYERS];
    // At most one renderer-owned fit per seat, independent of the number of games.
    struct Fit {
        Appearance look;
        int bodyPieces;
        unsigned color;
        fw_animated_model_t *model;
        const fw_rig_t *rig;
        const fw_motion_t *motion;
    } fits[LC_PLAYERS];
    unsigned avatars;
    fw_alloc_t *rigMemory;
    uint32_t colors[LC_PLAYERS];
    bool orbitDrag;
    LcRound round;
    void *state;
    LcScene scene;
    fw_simulation_track_t *track, *fallTrack;
    struct Falls *falls;
    FallFrame fallFrame;
    Highlight best, reel[3];
    int play, frame, roundTicks;
    Page screen, previous, interrupted;
    fw_action_map_t *bindings;
    struct Studio *studio;
    struct SecondaryDemo *secondary;
    bool party, rematch, editing, practice, scripted, headless, testing;
    int bots, target, mode, wins[LC_PLAYERS], ballot[5], choices, champion;
    unsigned seed;
    uint64_t probeStart;
    bool measuring;
    int timer, clock, wardrobe, preview, rebind, script, failed;
    bool menuArt, pointerActive, handCursor, showStatus;
    const fw_audio_clip_t *uiClick[2], *uiHover[2];
    fw_audio_playback_t hoverVoice;
    uint64_t hoverControl;
    struct {
        uint64_t id;
        int tick;
        float glow, press;
    } goldButton[64];
    int nextHover;
    Orbit previewView;
    const fw_sprite_atlas_t *blood;
    uint64_t *markTick;
    unsigned markSequence;
    uint64_t *effectTick;
    bool windAtlas;
    int effectScreen, effectGame;
    bool intro;
    float mouseX, mouseY, scale, xoff, yoff;
    fw_text_edit_t text;
    fw_ui_widgets_t widgets;

    fw_ui_canvas_t ui;
    fw_audio_t *audio;
    const fw_audio_clip_t *music, *tap, *start, *win;
    fw_audio_playback_t song;
    fw_audio_t *localAudio;
    fw_audio_playback_t speech;
    struct {
        const fw_audio_clip_t *clip;
        unsigned kind, ticks;
    } pending[16];
    unsigned pendingCount;
    const fw_audio_clip_t *localSound, *localMusic, *effects[MAX_MIXED_EFFECTS];
    int artPage;
    bool thumbs[6];
} App;
static inline bool in_playground(const App *a) { return a->screen == HOW && a->current == STUDIO_SLOT; }
bool character_pick(App *, fw_pick_ray_t, bool laser);
bool avatar_pick(const Avatar *, fw_pick_ray_t, int layer, fw_model_instance_t, const fw_skin_pose_t *,
                 fw_surface_hit_t *);
const fw_skin_pose_t *avatar_actor_pose(const App *, unsigned, fw_model_instance_t *, fw_alloc_t *);
void falls_clear(App *);
void falls_tick(App *);
fw_pose_t *fragment_pose(const App *, unsigned, fw_model_instance_t *, fw_alloc_t *);
fw_pose_t *fall_pose(const App *, unsigned, fw_model_instance_t *, fw_alloc_t *);
unsigned menu_color(const App *);
// Pack the Licornus command and its signed argument in Fieldwork's stable control ID.
static inline Hit ui_hit(const fw_ui_item_t *item) {
    if (!item) {
        return (Hit){0};
    }
    fw_ui_rect_t b = item->box;
    return (Hit){b.x, b.y, b.w, b.h, (int)(item->id >> 32), (int32_t)item->id};
}
static inline bool ui_region(App *a, int code, int arg, float x, float y, float w, float h) {
    uint64_t id = ((uint64_t)code << 32) | (uint32_t)arg;
    return code && fw_ui_region(&a->widgets, id, (fw_ui_rect_t){x, y, w, h}, 0);
}
static inline Item *current(App *a) {
    return (a->current == STUDIO_SLOT || (a->current >= 0 && a->current < a->total)) ? &a->items[a->current]
                                                                                     : NULL;
}
static inline unsigned pick(App *a, int limit) {
    return lc_draw(&a->seed, limit > 0 ? (unsigned)limit : 0);
}
void option_label(int field, int value, char label[64]);
extern const int limits[FIELDS];
extern const unsigned palette[], skin[];
extern const char *styles[];
extern const char *themes[];
enum {
    LC_KEYS = 11,
    KEY_BOOST_EXTRA = LC_KEYS,
    KEY_GUARD_EXTRA,
    KEY_PRIMARY,
    KEY_RECALL,
    KEY_GUARD_MOUSE,
    KEY_BACK,
    KEY_COUNT
};
extern const fw_binding_t controls[KEY_COUNT];
bool apply_keys(App *, const int *);
const char *action_hint(App *, unsigned);
bool control_prompt(const App *, const char *, char *, size_t);
void gameplay_input(fw_game_t *, const fw_game_event_t *);
void pause_game(fw_game_t *, bool);
void scan(fw_game_t *);
void clear_fits(fw_game_t *);
void unload_packages(App *);
void close_catalog(App *);
bool activate(App *, int);
void report(App *, Item *, const char *, ...);
bool prepare(fw_game_t *, unsigned);
void release(fw_game_t *);
bool avatar_load(fw_game_t *, Avatar *, const char *path, const Appearance *look, unsigned color);
bool wardrobe_expression(fw_game_t *, Avatar *, const char *id);
void wardrobe_sheets(fw_game_t *, Avatar *, const Appearance *);
fw_overlays_t wardrobe_face(const Avatar *, fw_alloc_t *, int, Placement);
fw_overlays_t wardrobe_logo(const App *, fw_alloc_t *, int, Placement, float);
fw_overlays_t wardrobe_prop_logo(const App *, fw_alloc_t *, const LcScene *, unsigned);
int avatar_region(const fw_rig_t *, int joint);
int avatar_region_root(const Avatar *, unsigned region);
fw_pose_t *avatar_pose(const Binding *, float time, fw_model_instance_t, float tilt, fw_alloc_t *);
void avatar_hide(fw_pose_t *, const Avatar *, unsigned mask);
void draw_avatar(const App *, const Avatar *, fw_scene_draw_t *, fw_alloc_t *, fw_model_instance_t,
                 const fw_skin_pose_t *, const char *expression, const Decals *, int logo);
void scene(const fw_scene_context_t *, fw_scene_draw_t *);
void save(App *);
void load(App *);
void start(fw_game_t *, int);
void leave(fw_game_t *);
void skip(App *);
void countdown(App *);
void series(fw_game_t *);
void after(App *);
void choose(fw_game_t *, int);
void sample_round(App *);
void update(fw_game_t *, bool);
void record(const fw_game_t *, const fw_simulation_track_t *, void *);
void overlay(fw_game_t *, const fw_view_t *, const fw_scene_draw_t *, fw_frame_overlay_t *);
void input(fw_game_t *, const fw_game_event_t *);
void audio_change(App *);
void submit_cues(App *);
void tick_cues(App *);
void clear_cues(App *);
void stop_local(App *);
void play_feedback(App *, const fw_audio_clip_t *);
void pause_audio(App *, bool);
void round_sounds(App *);
bool start_audio(App *, Item *);
void clear_highlight(Highlight *);
void capture_highlight(App *);
void preview(fw_game_t *);
void presented(fw_game_t *, fw_frame_info_t);
void script_step(fw_game_t *);
