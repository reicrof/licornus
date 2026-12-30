#pragma once
#include <licornus/game.h>

// Keep the public scene layout stable for native packages. The Fieldwork
// track holds the fixed presentation fields, including the sand clock and
// patch geometry. Its three variable journals live in a local change log.
enum { HIGHLIGHT_TICKS = 180, TRACK_TICKS = HIGHLIGHT_TICKS + 1 };
typedef struct {
    unsigned char main[offsetof(LcScene, sand.contacts)];
    unsigned char floor[offsetof(LcScene, sandTracks) - offsetof(LcScene, scenery)];
    unsigned char lighting[offsetof(LcScene, sandHistory) - offsetof(LcScene, volumeTime)];
    bool pose;
} ReplayFrame;

typedef struct SandLog SandLog;
typedef struct SandClip SandClip;

typedef struct {
    LcSand patch;
    LcSandTracks objects;
    LcSandHistory extended;
} ClientSand;

void sand_present(ClientSand *, LcScene *);
void sand_restore(ClientSand *, const LcScene *);
void replay_record(ReplayFrame *, SandLog **, uint64_t sample, const LcScene *);
void replay_clear(SandLog **);
bool replay_capture(const SandLog *, uint64_t first, unsigned count, SandClip **);
void replay_scene(LcScene *, const ReplayFrame *, const SandClip *, unsigned index);
size_t replay_sand_bytes(const SandClip *);
