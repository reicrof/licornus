#include "../src/network.h"
#include <fieldwork/game.h>
#include <fieldwork/replication.h>
#include <SDL3/SDL.h>
#include <assert.h>
#include <stdlib.h>
#include <stdio.h>

enum { REMOTES = LC_PLAYERS - 1, LAST_GUEST = REMOTES - 1, LAST_PLAYER = LC_PLAYERS - 1 };

typedef struct {
    float x, z, yaw, cooldown, until;
    uint32_t score, life, secret, private_think;
    uint8_t health;
} Pawn;
typedef struct { Pawn players[LC_PLAYERS]; uint32_t phase; } State;
static const LcNetField fields[] = {
    LC_NET_QUANTIZED(Pawn, x, -1024, 1024), LC_NET_QUANTIZED(Pawn, z, -1024, 1024),
    LC_NET_FIELD(Pawn, yaw, F32), LC_NET_FIELD(Pawn, cooldown, F32), LC_NET_FIELD(Pawn, until, F32),
    LC_NET_FIELD(Pawn, score, U32), LC_NET_FIELD(Pawn, life, U32), LC_NET_FIELD(Pawn, health, U8)
};
static const LcNetField private_fields[] = {LC_NET_FIELD(Pawn, secret, U32)};
static const LcNetField shared_fields[] = {LC_NET_FIELD(State, phase, U32)};
static const LcNetGroup groups[] = {
    {.stride = sizeof(Pawn), .per_player = true, .fields = fields, .field_count = 8},
    {.stride = sizeof(Pawn), .per_player = true, .owner_only = true, .fields = private_fields, .field_count = 1},
    {.stride = sizeof(State), .count = 1, .fields = shared_fields, .field_count = 1}
};
static const LcGame game = {.api = LC_API, .id = "net_live", .state_size = sizeof(State),
    .network = {.revision = 1, .actions = ACTION | BOOST, .aim = true, .groups = groups, .group_count = 3}};
static LcNetSession *host, *guests[REMOTES];
static State world, views[REMOTES];
static uint64_t tick;
static uint64_t acknowledged(LcNetSession *guest) {
    uint64_t result = 0;
    for (unsigned i = 0; i < 2 * LC_PLAYERS + 1; ++i) {
        const fw_replica_t *r = fw_replica_at(lc_net_transport(guest), i);
        if (r && r->acknowledged > result) result = r->acknowledged;
    }
    return result;
}

static void pump(void) {
    SDL_Delay(17);
    ++tick;
    assert(lc_net_pump(host, tick));
    if (!lc_net_publish(host, &world)) {
        fprintf(stderr, "Publication at tick %llu: %s\n", (unsigned long long)tick, lc_net_error(host));
        abort();
    }
    for (unsigned j = 0; j < REMOTES; ++j) if (guests[j]) {
        assert(lc_net_pump(guests[j], tick));
        lc_net_receive(guests[j], views + j);
    }
}
static bool complete(void) {
    for (unsigned j = 0; j < REMOTES; ++j) {
        const fw_player_t *self = fw_player_local(lc_net_players(guests[j]));
        if (!self || views[j].phase != world.phase) return false;
        for (unsigned i = 0; i < LC_PLAYERS; ++i) {
            const Pawn *p = &views[j].players[i], *s = &world.players[i];
            assert(p->private_think == 0);
            if (i != self->slot) assert(!p->secret);
            if (p->score != s->score || fabsf(p->x - s->x) > .016f || p->health != s->health ||
                (i == self->slot && p->secret != s->secret)) return false;
        }
    }
    return true;
}
static void converge(void) {
    uint64_t deadline = SDL_GetTicks() + 20000;
    while (!complete()) {
        if (SDL_GetTicks() > deadline) { fprintf(stderr, "Convergence timeout at tick %llu\n", (unsigned long long)tick); abort(); }
        pump();
    }
}
int main(int argc, char **argv) {
    assert(argc == 5);
    fw_net_config_t cfg = {.protocol = lc_net_protocol(&game, LC_PLAYERS),
        .endpoint = {"127.0.0.1", (uint16_t)atoi(argv[3]), "localhost"},
        .cert = argv[1], .key = argv[2], .roots = argv[1], .capacity = REMOTES};
    fw_net_t *transport = fw_net_listen(&cfg);
    assert(transport);
    host = lc_net_attach(transport, &game, FW_PLAYERS_HOST, LC_PLAYERS, 7);
    assert(host);
    world.phase = 19;
    for (unsigned i = 0; i < LC_PLAYERS; ++i) world.players[i] = (Pawn){.x = 500 + i * .7f,
        .z = -900.f + i, .yaw = .2f * i, .health = 100, .score = 1000 + i, .life = 1,
        .cooldown = 12, .until = 80, .secret = 0xff0000 + i, .private_think = 0xdeadbeef};
    for (unsigned i = 0; i < REMOTES; ++i) {
        /* One guest goes through the test's delay/loss/reordering proxy. */
        cfg.endpoint.port = (uint16_t)atoi(argv[i == 0 ? 4 : 3]);
        transport = fw_net_connect(&cfg);
        assert(transport);
        guests[i] = lc_net_attach(transport, &game, FW_PLAYERS_GUEST, LC_PLAYERS, 7);
        assert(guests[i]);
    }
    converge();
    assert(!fw_players_available(lc_net_players(host)));
    LcNetMetrics baseline = lc_net_metrics(host);
    assert(baseline.largest_packet <= FW_NET_PAYLOAD && baseline.largest_packet > 0);
    printf("PASS %u participants: bounded join, owner-only delivery, long-course quantization, loss/reordering\n", (unsigned)LC_PLAYERS);

    LcRound round = {.count = LC_PLAYERS};
    unsigned slot = fw_player_local(lc_net_players(guests[LAST_GUEST]))->slot;
    LcInput command = {.active = true, .held = BOOST, .pressed = ACTION, .yaw = .4f, .pitch = -.2f};
    assert(lc_net_submit(guests[LAST_GUEST], command));
    bool pressed = false;
    for (unsigned tries = 0; tries < 100 && !pressed; ++tries) {
        pump();
        assert(lc_net_inputs(host, &round, (LcInput){0}));
        pressed = round.inputs[slot].pressed == ACTION;
    }
    assert(pressed && round.inputs[slot].held == BOOST && !lc_player_bot(&round, slot));
    assert(!acknowledged(guests[LAST_GUEST])); /* Publication preceded the first consumption. */
    assert(!lc_net_inputs(host, &round, (LcInput){0}));
    for (unsigned i = 0; i < 12; ++i) {
        pump(); assert(lc_net_inputs(host, &round, (LcInput){0}));
        assert(!round.inputs[slot].pressed);
    }
    assert(!round.inputs[slot].held);
    for (unsigned i = 0; i < 100 && !acknowledged(guests[LAST_GUEST]); ++i) pump();
    assert(acknowledged(guests[LAST_GUEST]) == 1);
    puts("PASS authority inputs: remote ownership, one-shot edges, stalled input expiry");

    /* Changed state converges; a quiescent window carries only focused ACK records. */
    for (unsigned i = 0; i < LC_PLAYERS; ++i) { world.players[i].score += 100; world.players[i].x += 7; }
    ++world.phase;
    converge();
    for (unsigned i = 0; i < 50; ++i) pump();
    LcNetMetrics before = lc_net_metrics(host);
    for (unsigned i = 0; i < 60; ++i) pump();
    LcNetMetrics after = lc_net_metrics(host);
    uint64_t idle = after.bytes - before.bytes;
    assert(idle < (uint64_t)REMOTES * 10u * 40u);
    uint64_t sends = lc_net_metrics(guests[LAST_GUEST]).sent_inputs;
    for (unsigned i = 0; i < 60; ++i) {
        pump(); assert(lc_net_submit(guests[LAST_GUEST], (LcInput){.active = true}));
    }
    uint64_t idle_inputs = lc_net_metrics(guests[LAST_GUEST]).sent_inputs - sends;
    assert(idle_inputs >= 4 && idle_inputs <= 6);
    printf("PASS budgets: max=%zu bytes; idle=%llu bytes/%u peers/60 ticks; idle inputs=%llu/60 ticks\n",
        after.largest_packet, (unsigned long long)idle, (unsigned)REMOTES, (unsigned long long)idle_inputs);

    fw_player_id_t previous = fw_player_at(&lc_net_players(host)->roster, slot)->id;
    lc_net_close(guests[LAST_GUEST]); guests[LAST_GUEST] = NULL;
    uint64_t deadline = SDL_GetTicks() + 10000;
    while (fw_player_at(&lc_net_players(host)->roster, slot)) {
        assert(SDL_GetTicks() < deadline);
        pump();
    }
    assert(lc_net_inputs(host, &round, (LcInput){0}) && !round.inputs[slot].held);
    assert(!lc_player_bot(&round, slot));
    /* The round coordinator resets a released seat before readmitting it. */
    world.players[slot].secret = 0xab0000 + slot;
    memset(&views[LAST_GUEST], 0, sizeof views[LAST_GUEST]);
    cfg.endpoint.port = (uint16_t)atoi(argv[3]);
    transport = fw_net_connect(&cfg);
    assert(transport);
    guests[LAST_GUEST] = lc_net_attach(transport, &game, FW_PLAYERS_GUEST, LC_PLAYERS, 7);
    assert(guests[LAST_GUEST]);
    converge();
    const fw_player_t *replacement = fw_player_local(lc_net_players(guests[LAST_GUEST]));
    assert(replacement->slot == slot && replacement->id != previous);
    puts("PASS departure and seat reuse: neutral controls, fresh identity and private baseline");

    /* Reject a bad source value without leaking a partial update. */
    world.players[LAST_PLAYER].x = 2048;
    do { SDL_Delay(17); assert(lc_net_pump(host, ++tick)); } while (tick % 2);
    assert(!lc_net_publish(host, &world) && lc_net_metrics(host).rejected_states == 1);
    world.players[LAST_PLAYER].x = 600;
    for (unsigned i = 0; i < REMOTES; ++i) lc_net_close(guests[i]);
    lc_net_close(host);
    puts("PASS state rejection and session teardown");
}
