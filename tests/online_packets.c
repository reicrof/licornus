#include "../src/online.h"
#include <SDL3/SDL.h>
#include <assert.h>
#include <stdlib.h>
#define LC_ENTRY quick_packets
#include "../games/quick_tap/game.c"

static LcOnline *host, *guests[LC_PLAYERS - 1];
static unsigned count, steps;
static unsigned sizes[FW_NET_PAYLOAD + 1];
static void packet(void *user, const uint8_t *data, size_t size) {
    (void)user;
    assert(data && size && size <= FW_NET_PAYLOAD);
    ++sizes[size];
}
static void tick(bool press) {
    SDL_Delay(3);
    assert(++steps < 4000);
    assert(lc_online_tick(host, (LcInput){0}, true));
    for (unsigned i = 0; i + 1 < count; ++i)
        assert(lc_online_tick(guests[i], (LcInput){.active = true, .pressed = press && !i ? ACTION : 0}, true));
}
static bool playing(void) {
    if (lc_online_status(host)->phase != LC_ON_PLAYING) return false;
    for (unsigned i = 0; i + 1 < count; ++i)
        if (lc_online_status(guests[i])->phase != LC_ON_PLAYING) return false;
    return true;
}
static size_t largest(void) {
    for (size_t i = FW_NET_PAYLOAD; i; --i) if (sizes[i]) return i;
    return 0;
}
int main(int argc, char **argv) {
    assert(argc == 6 || argc == 7);
    count = (unsigned)atoi(argv[5]);
    assert(count == 2 || count == LC_PLAYERS);
    LcGame game = *quick_packets(&(LcHost){.api = LC_API, .size = sizeof(LcHost),
        .sceneSize = sizeof(LcScene), .roundSize = sizeof(LcRound), .runtime = &lc_runtime_v1});
    game.cinematic = (LcCinematic){.policy = LC_NO_CINEMATIC};
    const char *layout = argc == 7 ? argv[6] : "shared";
    LcNetGroup groups[2] = {network_groups[0], network_groups[1]};
    if (!strcmp(layout, "pool")) {
        /* No singleton can absorb the coordinator fields. The second
         * Counter is an unused fixed-pool entry, still public and bounded. */
        groups[0].count = 2;
        game.state_size *= 2;
    } else if (!strcmp(layout, "reordered")) {
        groups[0] = network_groups[1];
        groups[1] = network_groups[0];
    }
    game.network.groups = groups;
    LcOnlineConfig config = {.game = &game, .version = "packet-fixture", .minimum = 2,
        .capacity = LC_PLAYERS, .host = true, .seed = 31, .observe_packet = packet,
        .transport = {.endpoint = {"127.0.0.1", (uint16_t)atoi(argv[3]), "localhost"},
            .cert = argv[1], .key = argv[2], .roots = argv[1]}};
    assert(fw_name_set(&config.transport.local_name, "Host", 4));
    host = lc_online_open(&config);
    assert(host);
    config.host = false;
    config.observe_packet = NULL;
    for (unsigned i = 0; i + 1 < count; ++i) {
        char name[24];
        snprintf(name, sizeof name, "Guest %u", i + 1);
        assert(fw_name_set(&config.transport.local_name, name, strlen(name)));
        guests[i] = lc_online_open(&config);
        assert(guests[i]);
    }
    while (lc_online_status(host)->population != count) tick(false);
    for (unsigned i = 0; i < 60; ++i) tick(false);
    lc_online_ready(host, true);
    for (unsigned i = 0; i + 1 < count; ++i) lc_online_ready(guests[i], true);
    while (!lc_online_status(host)->can_start) tick(false);
    assert(lc_online_start(host));
    while (!playing()) tick(false);
    size_t baseline = largest();
    assert(baseline && baseline <= (!strcmp(layout, "pool") ? 224 : count == 2 ? 169 : 1017));
    for (unsigned i = 0; i < 60; ++i) tick(false);
    memset(sizes, 0, sizeof sizes);
    unsigned start = lc_online_round(guests[0])->tick;
    for (unsigned i = 0; i < 120; ++i) tick(false);
    assert(lc_online_round(guests[0])->tick >= start + 90);
    assert(largest() && largest() <= 23);
    printf("TRAFFIC players=%u layout=%s baseline_max=%zu idle_sizes=", count, layout, baseline);
    for (unsigned i = 1; i <= FW_NET_PAYLOAD; ++i) if (sizes[i]) printf(" %ux%u", i, sizes[i]);
    memset(sizes, 0, sizeof sizes);
    tick(true);
    for (unsigned i = 0; i < 45; ++i) tick(false);
    const Counter *source = lc_online_state(host);
    unsigned player = lc_online_round(guests[0])->localPlayer;
    assert(source->hits == 1 && source->last == (int)player);
    for (unsigned i = 0; i + 1 < count; ++i) {
        const Counter *view = lc_online_state(guests[i]);
        assert(view->hits == source->hits && view->player[player].taps == 1);
        assert(lc_online_round(guests[i])->winner == -1);
    }
    assert(largest() && largest() <= (count == 2 ? 57 : 63));
    printf(" tap_max=%zu\n", largest());
    for (unsigned i = 0; i + 1 < count; ++i) lc_online_close(guests[i]);
    lc_online_close(host);
    puts("PASS measured encoded packets: initial state, advancing idle clock and remote tap");
}
