#pragma once
#include "network.h"
#include "pregame.h"

/* Host-private, reusable round coordinator. No game IDs, sockets or wire
 * formats are exposed through the game SDK. */
typedef struct LcOnline LcOnline;
typedef enum {
    LC_ON_LOBBY,
    LC_ON_LOADING,
    LC_ON_COUNTDOWN,
    LC_ON_PLAYING,
    LC_ON_RESULTS,
    LC_ON_FAILED
} LcOnlinePhase;
typedef struct {
    const LcGame *game;
    const char *version;
    const char *const *effects;
    unsigned effect_count, minimum, capacity;
    bool host;
    /* A directory creates/joins a Fieldwork room; otherwise direct TLS. */
    fw_net_config_t transport;
    const char *room;
    uint32_t seed;
    LcNetPacketObserver observe_packet; /* Optional host traffic diagnostics. */
    void *observe_user;
} LcOnlineConfig;
typedef struct {
    LcOnlinePhase phase;
    uint32_t run, seed, ready, connected, loaded;
    uint32_t wins[LC_PLAYERS];
    unsigned count, population;
    bool host, can_start, synchronized;
    PrepFlow presentation;
    char reason[160];
} LcOnlineStatus;
typedef struct {
    LcNetMetrics replication;
    uint64_t control_packets, control_bytes, cue_packets, cue_bytes, rejected_commands;
    size_t largest_control;
} LcOnlineMetrics;

LcOnline *lc_online_open(const LcOnlineConfig *);
void lc_online_close(LcOnline *);
/* Exactly once per fixed tick. Only the authority executes game rules.
 * assets_ready covers local package/renderer/audio preparation. */
bool lc_online_tick(LcOnline *, LcInput local, bool assets_ready);
void lc_online_ready(LcOnline *, bool);
bool lc_online_start(LcOnline *);
bool lc_online_rematch(LcOnline *);
void lc_online_skip(LcOnline *);
const LcOnlineStatus *lc_online_status(const LcOnline *);
const LcPregameContext *lc_online_context(const LcOnline *);
const LcRound *lc_online_round(const LcOnline *);
const void *lc_online_state(const LcOnline *);
fw_players_t *lc_online_players(LcOnline *);
fw_net_t *lc_online_transport(LcOnline *);
LcOnlineMetrics lc_online_metrics(const LcOnline *);
/* The projection is portable: compatibility includes rules revision, package
 * version, field schema, capacity, coordinator version and effect dictionary. */
uint32_t lc_online_protocol(const LcOnlineConfig *);
