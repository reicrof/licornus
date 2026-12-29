#pragma once
#include <licornus/game.h>
#include <fieldwork/game.h>
#include <fieldwork/audio.h>
#include <fieldwork/json_view.h>
#include <SDL3/SDL.h>
#include "animation.h"
#include <stdlib.h>
#define CAP 512
#define MAX_CLIPS 48
#define MAX_EFFECTS 12
#define AVATAR_BATCHES (LC_PLAYERS * 3)
typedef struct {
    int count;
    char id[30][32];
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
    bool dynamic, pool, played;
    char effects[MAX_EFFECTS][48];
    int effectCount;
    bool requiredEffect[MAX_EFFECTS];
    PropLibrary props[8];
    unsigned libraries;
    FaceList faces;
    bool faceRequired[30];
    LcEntry entry;
    SDL_SharedObject *so;
    const LcGame *game;
    char clips[MAX_CLIPS][48];
    int clip_count;
    bool checked, preview, invalid[MAX_CLIPS], optional[MAX_CLIPS];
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
    char signature[8], name[48];
    int value[FIELDS], theme, music, effects, keys[11];
    int reducedMotion;
    int unlocked;
    struct {
        char id[48], title[64], description[128];
    } award[CAP];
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
    int frame_count, rank, index;
    LcScene *frames;
    char label[128];
} Highlight;
typedef struct {
    float x, y, w, h;
    int code, arg;
} Hit;
typedef struct {
    Item items[CAP];
    int total, current, page, notice_count;
    char notice[256];
    Profile profile;
    char save[768];
    Avatar avatar[LC_PLAYERS];
    unsigned avatars;
    fw_alloc_t *rigMemory;
    uint32_t colors[LC_PLAYERS];
    LcRound round;
    void *state;
    LcScene scene;
    fw_simulation_track_t *track;
    Highlight best, reel[3];
    int play, frame, roundTicks;
    Page screen, previous;
    struct Studio *studio;
    bool party, rematch, editing, practice, scripted, headless, testing;
    int bots, target, mode, wins[LC_PLAYERS], ballot[5], choices, champion;
    unsigned seed;
    int timer, clock, wardrobe, preview, rebind, script, failed;
    float turn, mouseX, mouseY, scale, xoff, yoff;
    fw_text_edit_t text;
    Hit hits[160];
    int hitCount;
    unsigned char logos[12][4096];
    fw_ui_canvas_t ui;
    fw_audio_t *audio;
    const fw_audio_clip_t *music, *tap, *start, *win;
    fw_audio_playback_t song;
    fw_audio_t *localAudio;
    const fw_audio_clip_t *localSound, *localMusic, *effects[MAX_EFFECTS];
    int artPage;
    bool thumbs[6];
} App;
static inline Item *current(App *a) {
    return a->current >= 0 && a->current < a->total ? &a->items[a->current] : NULL;
}
static inline unsigned pick(App *a, int limit) {
    a->seed = a->seed * 1664525 + 1013904223;
    return limit > 0 ? ((uint64_t)a->seed * limit) >> 32 : 0;
}
extern const int limits[FIELDS];
extern const unsigned palette[];
extern const char *styles[];
extern const char *themes[];
void scan(App *);
void unload_packages(App *);
void close_catalog(App *);
bool activate(App *, int);
void report(App *, Item *, const char *, ...);
bool prepare(fw_game_t *, unsigned);
void release(fw_game_t *);
bool avatar_load(fw_game_t *, Avatar *, const char *path, Profile *look, unsigned color);
void draw_avatar(const Avatar *, fw_scene_draw_t *, fw_alloc_t *, fw_model_instance_t,
                 const fw_skin_pose_t *, const char *expression);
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
void update(fw_game_t *, bool);
void record(const fw_game_t *, const fw_simulation_track_t *, void *);
void overlay(fw_game_t *, const fw_view_t *, const fw_scene_draw_t *, fw_frame_overlay_t *);
void input(fw_game_t *, const fw_game_event_t *);
void audio_change(App *);
void preview(fw_game_t *);
void presented(fw_game_t *, fw_frame_info_t);
void script_step(fw_game_t *);
