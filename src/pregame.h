#pragma once
#include <licornus/game.h>
enum { PREP_HISTORY = 512 };
typedef struct {
    uint64_t id, next_round;
    unsigned count;
    char consumed[PREP_HISTORY][48];
} PrepSession;
typedef struct {
    uint64_t session, round;
    LcPrepPhase phase;
    double age, cinematic_end, briefing_end, countdown_start, go_at, repeat_countdown;
    uint64_t eligible[LC_PLAYERS], voters[LC_PLAYERS];
    unsigned eligible_count, vote_count;
    bool skipped;
} PrepFlow;
void prep_session_begin(PrepSession *);
bool prep_consumed(const PrepSession *, const char *id);
bool prep_consume(PrepSession *, const char *id);
bool prep_timing_valid(LcPregameTiming);
void prep_flow_begin(PrepFlow *, uint64_t session, uint64_t round, LcPregameTiming, bool cinematic);
void prep_advance(PrepFlow *, double dt);
void prep_roster(PrepFlow *, const LcParticipant *, unsigned count);
bool prep_vote(PrepFlow *, uint64_t session, uint64_t round, uint64_t player);
bool prep_voted(const PrepFlow *, uint64_t player);
unsigned prep_required(const PrepFlow *);
bool prep_majority(const PrepFlow *);
void prep_skip(PrepFlow *);
LcPresentationTime prep_time(const PrepFlow *, float dt);
bool prep_api_valid(const LcGame *, char *, size_t);
bool prep_settings_valid(const LcSettings *);
bool prep_bindings_valid(const LcBindings *);
unsigned prep_key_variant(unsigned key, unsigned side);
LcSurface prep_surface(float width, float height, bool embedded, LcRect *viewport);
