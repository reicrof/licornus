#pragma once
#include <licornus/game.h>

/* Host-private, lossless clock/results projection. The packet already carries
 * its network tick. While running, origin + round tick equals that tick;
 * otherwise origin stores the frozen round tick. No wrapping short timer. */
typedef struct { uint32_t origin, outcome; } LcOnlineClock;
enum {
    LC_ON_BADGES = (1u << LC_PLAYERS) - 1,
    LC_ON_WINNER = 31u << LC_PLAYERS,
    LC_ON_RUNNING = 1u << (LC_PLAYERS + 5)
};
_Static_assert(LC_PLAYERS == 20, "Clock outcome reserves 20 badge bits and five winner bits");

static inline bool lc_online_clock_pack(LcOnlineClock *out, uint32_t now, const LcRound *r, bool running) {
    if (!r->count || r->count > LC_PLAYERS || r->winner < -2 || r->winner >= (int)r->count ||
        (r->badges & ~((1u << r->count) - 1)) || (running && (r->winner != -1 || r->tick > now))) return false;
    *out = (LcOnlineClock){.origin = running ? now - r->tick : r->tick,
        .outcome = r->badges | ((uint32_t)(r->winner + 2) << LC_PLAYERS) | (running ? LC_ON_RUNNING : 0)};
    return true;
}
static inline bool lc_online_clock_read(const LcOnlineClock *in, uint64_t sample, LcRound *r) {
    bool running = (in->outcome & LC_ON_RUNNING) != 0;
    int winner = (int)((in->outcome & LC_ON_WINNER) >> LC_PLAYERS) - 2;
    uint32_t badges = in->outcome & LC_ON_BADGES;
    if (!r->count || r->count > LC_PLAYERS || winner >= (int)r->count || sample > UINT32_MAX ||
        (in->outcome & ~(LC_ON_BADGES | LC_ON_WINNER | LC_ON_RUNNING)) ||
        (badges & ~((1u << r->count) - 1)) || (running && (winner != -1 || sample < in->origin))) return false;
    r->tick = running ? (uint32_t)sample - in->origin : in->origin;
    r->winner = winner;
    r->badges = badges;
    return true;
}
