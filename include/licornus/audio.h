#pragma once
/* Value-only audio intent. The host resolves declared sound IDs and owns all
 * resources. Submit from a scene on a simulation tick; redraw never submits. */
enum { LC_AUDIO_TRACKS = 4 };
typedef enum { LC_LOAD_PENDING, LC_LOAD_READY, LC_LOAD_FAILED } LcLoadState;
typedef struct {
    char id[48];
    LcLoadState state;
    double duration;
} LcAudioAsset;
typedef enum { LC_AUDIO_MUSIC, LC_AUDIO_SPEECH, LC_AUDIO_EFFECT } LcAudioKind;
typedef enum { LC_AUDIO_KEEP, LC_AUDIO_PLAY, LC_AUDIO_STOP } LcAudioAction;
typedef struct {
    LcAudioAction action;
    LcAudioKind kind;
    char id[48];          /* declared sound ID */
    double start, offset; /* absolute host audio clock; source offset in seconds */
    float gain, rate;     /* gain 0..1; rate .25..4, zero defaults to one */
    bool loop;
} LcAudioCommand;
typedef struct {
    double position, duration, delay;
    bool available, playing; /* false availability uses a virtual playhead */
} LcAudioPlayhead;
typedef struct {
    double clock; /* seconds across tutorial/presentation/live; frozen by Pause */
    LcAudioPlayhead tracks[LC_AUDIO_TRACKS];
} LcAudioFrame;
/* KEEP retains the slot across natural phase boundaries. STOP releases it.
 * Repeated PLAY values are idempotent. Changing start/offset seeks; a new ID
 * replaces the slot. Loops wrap. Skips, aborts, practice resets and results stop
 * all slots. One-shots do not restart after their expected end.
 * The clock is simulation time. Position feedback is mixed source time, not a
 * device-latency-compensated presentation timestamp. Store calibration in local
 * settings. The host performs seek/soft-pitch correction against the clock. */
