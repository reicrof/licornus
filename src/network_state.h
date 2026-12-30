#pragma once
#include "host.h"
// State shared with a hypothetical peer, including gameplay, presentation,
// physical falls, cosmetics, audio plans, scores and the current round clock.
typedef struct LcNetworkState {
    LcRound round;
    LcScene scene;
    FallFrame falls;
    Appearance appearance[LC_PLAYERS];
    uint32_t colors[LC_PLAYERS];
    LcAudioCommand tracks[LC_AUDIO_TRACKS];
    bool trackFinished[LC_AUDIO_TRACKS];
    int timer, roundTicks, mode, bots, target, wins[LC_PLAYERS];
    unsigned seed;
    bool party, practice;
} LcNetworkState;
