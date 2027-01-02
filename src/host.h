#pragma once
#include <licornus/game.h>
#include "camera_placement.h"
#include "replay_scene.h"
#include <fieldwork/game.h>
#include <fieldwork/world.h>
#include <fieldwork/picking.h>
#include <fieldwork/audio.h>
#include <fieldwork/ragdoll.h>
#include "manifest.h"
#include "pregame.h"
#include "online.h"
#include <SDL3/SDL.h>
#include "animation.h"
#include "recovery.h"
#include "decals.h"
#include <stdlib.h>
#include <fieldwork/reload.h>
#if FW_GAME_PLUGIN_ABI < 86
#error "Build the integrated Fieldwork SDK with surface layer overlays (see README)"
#endif
void particle_init(fw_game_t *);
void particle_frame(fw_game_t *);
bool name_input(fw_game_t *, const char *name);
enum { FIT_MALE, FIT_FEMALE };
// The shared walk variant is host-owned and never uses a game manifest slot.
enum { AVATAR_CLIPS = MAX_CLIPS + 1, COVER_SLOTS = 10 };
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
typedef size_t (*LcNetworkEncoder)(const void *, bool (*)(void *, const void *, size_t), void *);
typedef struct {
    char id[48], dir[512], title[64], version[32], instructions[220], controls[160], error[240], badge[64],
        description[128];
    int min, max;
    unsigned capabilities, studioTools;
    InputMap input;
    bool dynamic, pool, played, sprint, blood, impacts, warning, skinHits, studio, humanoid, ion,
        sandEvents;
    Asset effects[MAX_MIXED_EFFECTS];
    int effectCount;
    unsigned partCount;
    char parts[MAX_REQUIRED_PARTS][64];
    PropLibrary props[MAX_LIBRARIES];
    unsigned libraries;
    FaceList faces;
    bool faceRequired[MAX_FACES + 1];
    LcTutorial *tutorial;
    LcCinematicPolicy cinematic;
    char collection[32], images[MAX_IMAGES][32];
    unsigned imageCount;
    float imageAspect[MAX_IMAGES];
    const fw_sprite_atlas_t *pregameAtlas;
    LcEntry entry;
    LcNetworkEncoder network_encode;
    SDL_SharedObject *so;
    const LcGame *game;
    Asset clips[AVATAR_CLIPS];
    int clip_count, declaredClips;
    bool checked, preview, invalid[AVATAR_CLIPS];
} Item;
typedef struct {
    Clip clip;
    Binding binding;
    const Binding *playback; // Selected once per fitted avatar. Does not own the tracks.
} Bound;
typedef struct {
    fw_animated_model_t *model;
    const fw_rig_t *rig;
    const fw_motion_t *motion;
    Bound clips[AVATAR_CLIPS];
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
typedef struct {
    char id[48];
    LcPreparation values;
} GamePreferences;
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
    CHAMPION,
    ONLINE_ROOM
} Page;
typedef struct {
    fw_ragdoll_snapshot_t source, previous;
    float start;
    unsigned missing;
    LcActor target;
    float pitch;
    RecoveryChoice choice;
} RecoveryFrame;
typedef struct {
    fw_ragdoll_snapshot_t pose[LC_PLAYERS], limb[LC_FRAGMENTS];
    RecoveryFrame recovery[LC_PLAYERS];
} FallFrame;
enum { LC_PENDING_CUES = 16 };
typedef struct {
    unsigned kind, ticks;
    int slot;
} PendingCue;
typedef struct {
    int frame_count, rank, index, hero, tick;
    uint64_t first_sample;
    int copied;
    FallFrame *falls;
    ReplayFrame *frames;
    SandClip *sand;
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
    PrepSession session;
    PrepFlow flow;
    LcPregameContext context;
    LcTutorial guide;
    LcPresentationOverlay overlay;
    void *presentation, *practiceState, *preflight;
    bool preflightActive, practiceStarted;
    LcLoading loading;
    bool presentationActive, customPracticeActive, focused;
    unsigned practiceTick, presentationTick;
    LcPresentationTime presentationTime;
    fw_ui_scroll_t guideScroll;
    float presentationPrevious;
    unsigned practiceSeed;
    bool reopening, configured;
    int countdownCue, guideDetail;
    LcRect viewport;
    fw_post_shader_t viewportShader;
    fw_view_t sourceView;
    float postUniforms[4];
    fw_post_pass_t postPass;
} PregameHost;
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
    GamePreferences preferences[CAP];
    unsigned preferenceCount;
    LcBindings gameBindings;
    char bindingHint[128];
    // Physical alternatives admitted by gameplay routing, outside rewind state.
    unsigned admittedBindings[LC_ACTIONS];
    float pointerX, pointerY;
    bool pointerKnown, inputLost, gameplayCapture;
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
    PregameHost prep;
    const fw_sprite_atlas_t *menuSheets[5], *boundAtlas;
    unsigned menuSheetsTried;
    fw_alloc_t *level;
    void *state;
    LcScene scene;
    fw_simulation_track_t *track, *fallTrack;
    ClientSand clientSand;
    SandLog *sandLog;
    struct Falls *falls;
    FallFrame fallFrame;
    Highlight best, earlier[2], reel[3];
    int play, frame, roundTicks;
    Page screen, previous, interrupted;
    LcOnline *online;
    bool onlineMode, onlineMenu, onlinePrepared;
    uint32_t onlineRun, onlineRewarded;
    fw_action_map_t *bindings;
    struct Studio *studio;
    bool party, rematch, editing, practice, scripted, headless, testing;
    int bots, target, mode, wins[LC_PLAYERS], ballot[5], choices, champion;
    unsigned seed;
    uint64_t probeStart;
    uint64_t probeDolls;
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
    const fw_sprite_atlas_t *blood, *warningAtlas, *impactAtlas;
    fw_volume_shader_t halo;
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
    fw_audio_playback_t speech, trackVoice[LC_AUDIO_TRACKS];
    LcAudioCommand trackPlan[LC_AUDIO_TRACKS];
    bool trackFinished[LC_AUDIO_TRACKS];
    LcAudioFrame audioFrame;
    LcAudioAsset audioAssets[MAX_MIXED_EFFECTS];
    int audioLoadIndex;
    bool audioLoadFailed;
    const fw_audio_clip_t *tracks[LC_MUSIC_SILENT - 1];
    unsigned loadedTracks, musicSlot, loadingTrack;
    bool spatialAudio;
    float bloomStrength, bloomThreshold;
    struct {
        fw_audio_playback_t voice;
        int clip;
        float nearDistance, farDistance;
    } loop[LC_PLAYERS];
    PendingCue pending[LC_PENDING_CUES];
    unsigned pendingCount;
    const fw_audio_clip_t *localSound, *localMusic, *effects[MAX_MIXED_EFFECTS];
    fw_ui_scroll_t catalogScroll;
    int catalogFocus, covers[COVER_SLOTS];
    bool catalogKeys, countdownArt, artworkDirty, sessionTab;
} App;
static inline bool in_playground(const App *a) { return a->screen == HOW && a->current == STUDIO_SLOT; }
bool character_pick(App *, fw_pick_ray_t, bool laser);
bool avatar_pick(const Avatar *, fw_pick_ray_t, int layer, fw_model_instance_t, const fw_skin_pose_t *,
                 fw_surface_hit_t *);
const fw_skin_pose_t *avatar_actor_pose(const App *, unsigned, fw_model_instance_t *, fw_alloc_t *);
void falls_clear(App *);
void falls_tick(App *);
void falls_publish(App *);
const FallMotion *fall_motion(const App *);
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
const char *avatar_variant(int fit, const char *name);
int shared_clip(const Item *, const char *name);
const Binding *avatar_binding(const Avatar *, const char *name);
int avatar_region_root(const Avatar *, unsigned region);
fw_pose_t *avatar_pose(const Binding *, float time, fw_model_instance_t, float tilt, fw_alloc_t *);
void avatar_hide(fw_pose_t *, const Avatar *, unsigned mask);
void draw_avatar(const App *, const Avatar *, fw_scene_draw_t *, fw_alloc_t *, fw_model_instance_t,
                 const fw_skin_pose_t *, const char *expression, const Decals *, int logo);
fw_overlays_t ground_warning(const App *, fw_alloc_t *, const LcScene *, const fw_part_pose_t *,
                             fw_overlays_t);
void draw_volumes(const fw_scene_context_t *, fw_scene_draw_t *, const LcScene *);
void draw_sand(const fw_scene_context_t *, fw_scene_draw_t *, const LcScene *);
void sand_spray(fw_game_t *, const LcScene *);
void sand_receiver(fw_rigid_batch_t *, const fw_surface_layer_t *, fw_alloc_t *);
void scene(const fw_scene_context_t *, fw_scene_draw_t *);
void save(App *);
void round_metals(App *, unsigned out[2]);
void load(App *);
void start(fw_game_t *, int);
void leave(fw_game_t *);
void skip(App *);
void countdown(fw_game_t *);
bool history_init(fw_game_t *);
void history_shutdown(fw_game_t *);
void *history_state(fw_game_t *, size_t);
void history_save(fw_game_t *, void *);
void history_restore(fw_game_t *, void *);
void restore_controls(fw_game_t *);
void rewind_highlight(App *);
void clear_candidates(App *);
void series(fw_game_t *);
void after(App *);
void choose(fw_game_t *, int);
void sample_round(App *);
void update(fw_game_t *, bool);
void record(const fw_game_t *, const fw_simulation_track_t *, void *);
void overlay(fw_game_t *, const fw_view_t *, const fw_scene_draw_t *, fw_frame_overlay_t *);
void load_digits(fw_game_t *);
void input(fw_game_t *, const fw_game_event_t *);
void audio_change(App *);
bool audio_prepare(App *);
void audio_tick(App *);
void audio_submit(App *);
void audio_reconcile(App *, unsigned seek_mask);
void audio_stop_tracks(App *);
void audio_restore(App *);

void submit_cues(App *);
void tick_cues(App *);
void clear_cues(App *);
void release_loops(App *);
void stop_local(App *);
void play_feedback(App *, const fw_audio_clip_t *);
void pause_audio(App *, bool);
void round_sounds(App *);
void start_audio(App *, Item *);
void clear_highlight(Highlight *);
void capture_highlight(App *);
void preview(fw_game_t *);
void presented(fw_game_t *, fw_frame_info_t);
void script_step(fw_game_t *);

void preparation_open(fw_game_t *);
void preparation_close(fw_game_t *);
void preparation_context(App *);
void preparation_guide(App *);
void preparation_start(fw_game_t *);
void preparation_tick(fw_game_t *);
void preparation_vote(fw_game_t *);
void preparation_focus(App *, bool);
void preparation_practice(fw_game_t *);
void preparation_action(fw_game_t *, unsigned id, float value);
void preparation_scene(App *);
void preparation_post(fw_game_t *, const fw_view_t *, fw_frame_overlay_t *);
void preparation_atlas(fw_game_t *);
fw_game_event_t preparation_pointer(const App *, const fw_game_event_t *);
void reset_round(fw_game_t *, bool practice, unsigned seed);
void draw_round(App *);
void reward_round(App *);
/* Online launch/session UI is owned by Licornus. */
int online_arguments(int argc, char **argv);
bool online_mode(void);
bool online_headless(void);
bool online_scripted(void);
bool online_init(fw_game_t *);
bool online_open_app(fw_game_t *, int index, bool host);
void online_update_app(fw_game_t *);
void online_presented(fw_game_t *, fw_frame_info_t);
bool online_capture_pending(const App *);
void online_action(fw_game_t *, bool start);
const char *online_destination(void);
void preparation_online(App *, const PrepFlow *);
void preparation_roster(fw_game_t *, int bots);
void preparation_surface(const fw_game_t *);
void preparation_draw(App *);
bool resolve_bindings(App *, const LcPregameContext *, LcBindings *);
void controls_countdown(App *, const fw_game_event_t *);
void controls_begin_live(App *);
void controls_observe(App *, const fw_game_event_t *);
void controls_consume(App *);
void controls_refresh(App *);
void controls_clear(App *);
bool controls_key(const App *, unsigned key);
void load_preferences(App *);
bool store_preferences(App *, const char *, const LcPreparation *);
LcPreparation game_preferences(const App *, const char *);

bool lic_network_sample(const fw_game_t *, fw_game_network_sample_t *);
bool lic_network_check(fw_game_t *);
