#pragma once
/* Portable physical bindings. Letters use uppercase ASCII, digits use ASCII.
 * Escape and Backspace remain host navigation/rewind keys.
 * Tab belongs to focused gameplay when bound; otherwise it releases practice. */
typedef enum {
    LC_KEY_NONE = 0,
    LC_KEY_SPACE = ' ',
    LC_KEY_ENTER = 256,
    LC_KEY_LEFT,
    LC_KEY_RIGHT,
    LC_KEY_UP,
    LC_KEY_DOWN,
    LC_KEY_SHIFT,
    LC_KEY_CONTROL,
    LC_KEY_ALT,
    LC_KEY_MOUSE_LEFT,
    LC_KEY_MOUSE_RIGHT,
    LC_KEY_MOUSE_MIDDLE,
    LC_KEY_TAB,
    LC_KEY_LEFT_SHIFT,
    LC_KEY_RIGHT_SHIFT,
    LC_KEY_LEFT_CONTROL,
    LC_KEY_RIGHT_CONTROL,
    LC_KEY_LEFT_ALT,
    LC_KEY_RIGHT_ALT,
    LC_KEY_F1,
    LC_KEY_F2,
    LC_KEY_F3,
    LC_KEY_F4,
    LC_KEY_F5,
    LC_KEY_F6,
    LC_KEY_F7,
    LC_KEY_F8,
    LC_KEY_F9,
    LC_KEY_F10,
    LC_KEY_F11,
    LC_KEY_F12
} LcKey;
/* Coordinates are normalized to the displayed game/practice surface and may
 * leave [0,1]. Deltas are window pixels; wheel is scroll steps, positive up.
 * inside is false until a pointer location is known, or outside the surface. */
typedef struct {
    float x, y, dx, dy, wheel;
    bool inside;
} LcPointer;
/* Same fixed-tick snapshot for live rules and custom practice. active means
 * the game owns input; custom practice may animate an idle preview otherwise. */
typedef struct {
    unsigned held, pressed, released;
    float yaw, pitch;
    LcPointer pointer;
    bool active;
} LcInput;
static inline bool lc_take_press(LcInput *input, unsigned actions) {
    bool pressed = (input->pressed & actions) != 0;
    input->pressed &= ~actions;
    return pressed;
}
enum { LC_ACTIONS = 32, LC_ACTION_KEYS = 3 };
typedef struct {
    char id[32];
    unsigned bit; /* one game-owned bit in LcInput */
    unsigned keys[LC_ACTION_KEYS];
} LcAction;
typedef struct {
    unsigned count;
    LcAction actions[LC_ACTIONS];
    unsigned startHeld; /* physical key holds accepted during the final countdown */
} LcBindings;
static inline LcAction *lc_bind(LcBindings *b, const char *id, unsigned bit,
                                unsigned key, unsigned alternate) {
    if (!b || b->count >= LC_ACTIONS) {
        return NULL;
    }
    LcAction *a = &b->actions[b->count++];
    *a = (LcAction){.bit = bit, .keys = {key, alternate}};
    snprintf(a->id, sizeof a->id, "%s", id ? id : "");
    return a;
}
