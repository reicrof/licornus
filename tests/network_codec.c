#include "../src/network_codec.h"
#include "../src/online_clock.h"
#include <assert.h>
#include <stdio.h>

typedef struct { uint32_t score, secret; float x; uint8_t flags; } Pawn;
typedef struct { Pawn players[LC_PLAYERS]; } State;
static const LcNetField fields[] = {
    LC_NET_FIELD(Pawn, score, U32), LC_NET_QUANTIZED(Pawn, x, -1024, 1024),
    LC_NET_FIELD(Pawn, flags, U8)
};
static const LcNetGroup groups[] = {{.stride = sizeof(Pawn), .per_player = true,
    .fields = fields, .field_count = 3}};
static const LcGame game = {.api = LC_API, .id = "wire_fixture", .state_size = sizeof(State),
    .network = {.revision = 1, .actions = ACTION | SPRINT | (1u << 31), .aim = true,
        .groups = groups, .group_count = 1}};

int main(void) {
    enum { LAST_PLAYER = LC_PLAYERS - 1 };
    uint32_t protocol = lc_net_protocol(&game, LC_PLAYERS);
    assert(protocol && !lc_net_protocol(&game, 0) && !lc_net_protocol(&game, LC_PLAYERS + 1));
    assert(!lc_net_protocol(&game, 21) && !lc_net_protocol(&game, 32));
    assert(protocol != lc_net_protocol(&game, LC_PLAYERS - 1));
    LcGame changed = game;
    changed.network.revision++;
    assert(protocol != lc_net_protocol(&changed, LC_PLAYERS));
    changed.network = (LcNetwork){0};
    assert(!lc_net_protocol(&changed, LC_PLAYERS));
    LcNetGroup bad = groups[0];
    changed = game; changed.network.groups = &bad;
    bad.field_count = LC_NET_FIELDS + 1;
    assert(!lc_net_protocol(&changed, LC_PLAYERS));
    bad = groups[0]; bad.stride = sizeof(State);
    assert(!lc_net_protocol(&changed, LC_PLAYERS));
    bad = groups[0]; bad.offset = SIZE_MAX;
    assert(!lc_net_protocol(&changed, LC_PLAYERS));
    LcNetField invalid = fields[1];
    bad = groups[0]; bad.fields = &invalid; bad.field_count = 1;
    invalid.high = invalid.low;
    assert(!lc_net_protocol(&changed, LC_PLAYERS));

    State source = {0}, mirror = {0};
    source.players[LAST_PLAYER] = (Pawn){.score = 100, .secret = 0xfedcba98, .x = 900.125f, .flags = 255};
    mirror.players[LAST_PLAYER].secret = 17;
    NetRecord record;
    assert(lc_net_record_pack(groups, &source, LAST_PLAYER, 5, &record));
    lc_net_record_apply(groups, &record, &mirror);
    assert(mirror.players[LAST_PLAYER].score == 100 && mirror.players[LAST_PLAYER].secret == 17);
    assert(mirror.players[LAST_PLAYER].flags == 255 && fabsf(mirror.players[LAST_PLAYER].x - 900.125f) < .016f);
    NetRecord prior = record;
    source.players[LAST_PLAYER].x = 1025;
    assert(!lc_net_record_pack(groups, &source, LAST_PLAYER, 5, &record) && !memcmp(&prior, &record, sizeof record));
    source.players[LAST_PLAYER].x = NAN;
    assert(!lc_net_record_pack(groups, &source, LAST_PLAYER, 5, &record));

    uint8_t bytes[LC_NET_INPUT_MAX];
    LcInput in = {.active = true, .held = SPRINT | (1u << 31), .pressed = ACTION,
        .released = 1u << 31, .yaw = -2.3f, .pitch = .7f}, out;
    size_t size = lc_net_input_pack(&game.network, 0x12345678, in, bytes);
    assert(size == 12 && bytes[0] == 0x78 && bytes[3] == 0x12 && bytes[5] == 6 && bytes[6] == 1);
    assert(lc_net_input_read(&game.network, 0x12345678, bytes, size, &out));
    assert(out.active && out.held == in.held && out.pressed == ACTION && out.released == in.released);
    assert(fabsf(out.yaw - in.yaw) < .0001f && fabsf(out.pitch - in.pitch) < .0001f);
    assert(!lc_net_input_read(&game.network, 5, bytes, size, &out));
    assert(!lc_net_input_read(&game.network, 0x12345678, bytes, size - 1, &out));
    bytes[5] |= 128;
    assert(!lc_net_input_read(&game.network, 0x12345678, bytes, size, &out));
    in.held |= THROW;
    size = lc_net_input_pack(&game.network, 5, in, bytes);
    assert(size && lc_net_input_read(&game.network, 5, bytes, size, &out) && !(out.held & THROW));
    in.held = 0; in.pitch = INFINITY;
    assert(!lc_net_input_pack(&game.network, 5, in, bytes));
    LcNetwork buttons = {.actions = ACTION};
    assert(lc_net_input_pack(&buttons, 1, (LcInput){.active = true, .pressed = ACTION}, bytes) == 8);
    LcNetwork all = {.actions = UINT32_MAX, .aim = true};
    assert(lc_net_input_pack(&all, 1, (LcInput){.active = true, .held = UINT32_MAX}, bytes) == 21);
    assert(lc_net_input_read(&all, 1, bytes, 21, &out) && out.held == UINT32_MAX);

    LcRound round = {.count = LC_PLAYERS, .routedInputs = true, .humans = 1u << LAST_PLAYER};
    round.inputs[LAST_PLAYER] = (LcInput){.pressed = ACTION};
    assert(!lc_player_bot(&round, LAST_PLAYER) && lc_player_input(&round, LAST_PLAYER).pressed == ACTION);
    assert(!lc_player_input(&round, LC_PLAYERS).pressed && !lc_player_bot(&round, LC_PLAYERS));
    round.bots = 1u << LAST_PLAYER;
    assert(lc_player_bot(&round, LAST_PLAYER));
    round.routedInputs = false; round.pressed = SPRINT;
    assert(lc_player_bot(&round, LAST_PLAYER) && lc_player_input(&round, 0).pressed == SPRINT);

    /* Clock samples remain lossless past a 16-bit timer's range. Advancing
     * time alone must leave the projection unchanged, including at 65536. */
    LcRound clock = {.count = LC_PLAYERS, .winner = -1, .tick = 65535, .badges = 1u << LAST_PLAYER};
    LcOnlineClock anchor, later;
    assert(lc_online_clock_pack(&anchor, 66535, &clock, true));
    ++clock.tick;
    assert(lc_online_clock_pack(&later, 66536, &clock, true));
    assert(!memcmp(&anchor, &later, sizeof anchor));
    LcRound view = {.count = LC_PLAYERS};
    assert(lc_online_clock_read(&anchor, 66536, &view));
    assert(view.tick == 65536 && view.winner == -1 && view.badges == clock.badges);
    assert(lc_online_clock_read(&anchor, UINT32_MAX, &view) && view.tick == UINT32_MAX - 1000);
    for (int winner = -2; winner < LC_PLAYERS; ++winner) {
        clock.winner = winner;
        clock.tick = 1234567;
        clock.badges = (1u << LC_PLAYERS) - 1;
        assert(lc_online_clock_pack(&anchor, 2000000, &clock, false));
        assert(lc_online_clock_read(&anchor, UINT32_MAX, &view));
        assert(view.tick == clock.tick && view.winner == winner && view.badges == clock.badges);
    }
    puts("PASS compact round clock: stable origin, long sessions, draws, all winners and 20 badges");
    printf("PASS network codec: %u slots, explicit fields, quantization, epochs, 8..21-byte inputs\n", (unsigned)LC_PLAYERS);
}
