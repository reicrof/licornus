#pragma once
// Included by game.h. Coordinates use X across the ground and distance
// along -Z. Yaw, positions passed to spawn and impulses are in world space.
enum {
    LC_MOVE = 1,
    LC_JUMP = 2,
    LC_TACKLE = 4,
    LC_SHOVE = 8,
    LC_RAGDOLL = 16,
    LC_DISMEMBER = 32,
    LC_THROW = 64,
    LC_CHARACTER_ALL = 127
};
#define LC_TACKLE_SECONDS 1.5f
#define LC_TACKLE_COOLDOWN 15.f
#define LC_FALL_SECONDS .65f
#define LC_RECOVERY_SECONDS 2.4f

// Movement and lens are independent. LC_FACE_MANUAL leaves yaw to game rules.
typedef enum { LC_FACE_TRAVEL, LC_FACE_LOOK, LC_FACE_MANUAL } LcFacing;
typedef struct {
    LcFacing facing;
    float jumpSpeed, gravity, tackleSpeed;
} LcMotor;
typedef struct {
    unsigned knocked;
    bool shove, headOn;
} LcContacts;

// One row per attacker. Bits identify the targets touched during this tick.
// The reporting path leaves all reactions to the game.
typedef struct {
    unsigned shove[LC_PLAYERS], tackle[LC_PLAYERS], headOn[LC_PLAYERS];
} LcTouches;
typedef struct {
    const char *clip;
    float phase, yaw, lift;
    bool fall;
    LcVec impulse;
} LcPose;
typedef struct {
    float x, d;
    bool jump, shove, sprint, fall;
    float look; // Camera yaw in radians for this player, independent of the local view.
} LcIntent;
typedef struct {
    float x, distance, y, vy, yaw, speed;
    float shove, impact, down, rise, sprint, ready, foot, jumpUntil;
    bool moving;
    unsigned abilities, missing;
    LcMotor motor;
    LcVec launch[LC_REGION_COUNT];
} LcCharacter;

// Borrowed for one fixed tick. NULL slots are absent, inactive slots still block.
typedef struct {
    LcCharacter *body[LC_PLAYERS];
    LcIntent input[LC_PLAYERS];
    LcContacts contact[LC_PLAYERS];
    unsigned active;
} LcRoster;

// Submit the desired standing/crawling actor as usual, then request recovery.
// Start elapsed at zero after a fall and stop at LC_RECOVERY_SECONDS. A new
// lc_fall takes precedence. Respawn/teleport by omitting this command.
static inline void lc_recover(LcScene *s, unsigned player, float elapsed) {
    if (s && player < LC_PLAYERS && isfinite(elapsed) && elapsed >= 0 && elapsed < LC_RECOVERY_SECONDS) {
        s->recovering |= 1u << player;
        s->recoveryTime[player] = elapsed;
    }
}
