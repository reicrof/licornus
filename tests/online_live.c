#include "../src/online.h"
#include <fieldwork/game.h>
#include <SDL3/SDL.h>
#include <assert.h>
#include <stdlib.h>
#define LC_ENTRY quick_online
#include "../games/quick_tap/game.c"

static LcOnline *authority, *guests[LC_PLAYERS - 1];
static unsigned steps, completed_rounds, sounds_received;
static const char *effects[] = {"press", "door", "flame", "cheer", "cry0", "cry1", "cry2",  "cry3",
                                "cry4",  "cry5", "cry6",  "cry7",  "cry8", "cry9", "cry10", "cry11"};
static void tick(bool loaded, bool actions) {
    SDL_Delay(3);
    ++steps;
    assert(lc_online_tick(authority, (LcInput){0}, true));
    for (unsigned i = 0; i < LC_PLAYERS - 1; ++i) {
        if (guests[i]) {
            const LcOnlineStatus *s = lc_online_status(guests[i]);
            LcInput input = {.active = true, .pressed = actions && steps % 8 == i % 8 ? ACTION : 0};
            assert(lc_online_tick(guests[i], input, loaded || i != 0));
            const LcRound *r = lc_online_round(guests[i]);
            if (*r->sound) {
                ++sounds_received;
            }
            if (s->synchronized && s->phase == LC_ON_PLAYING) {
                const Counter *view = lc_online_state(guests[i]);
                assert(view->target > 0 && r->localPlayer < r->count);
                LcScene scene = {0};
                draw(view, r, &scene);
                if (!view->locked) {
                    assert(scene.charges == (unsigned)view->player[r->localPlayer].charges);
                }
                for (unsigned j = 0; j < r->count; ++j) {
                    assert(view->player[j].think == 0);
                }
            }
        }
    }
    if (steps >= 30000) {
        const LcOnlineStatus *s = lc_online_status(authority);
        fprintf(stderr, "Online timeout run=%u phase=%d connected=%x ready=%x loaded=%x\n",
                s->run, s->phase, s->connected, s->ready, s->loaded);
        abort();
    }
}
static bool all_phase(LcOnlinePhase phase) {
    if (lc_online_status(authority)->phase != phase) {
        return false;
    }
    for (unsigned i = 0; i < LC_PLAYERS - 1; ++i) {
        if (guests[i] && lc_online_status(guests[i])->phase != phase) {
            return false;
        }
    }
    return true;
}
static void ready(LcOnline *already_requested) {
    lc_online_ready(authority, true);
    for (unsigned i = 0; i < LC_PLAYERS - 1; ++i) {
        if (guests[i] && guests[i] != already_requested) {
            lc_online_ready(guests[i], true);
        }
    }
    while (!lc_online_status(authority)->can_start) {
        tick(true, false);
    }
    assert(lc_online_start(authority));
}
static void verify_results(void) {
    while (!all_phase(LC_ON_RESULTS)) {
        tick(true, true);
    }
    for (unsigned i = 0; i < 80; ++i) {
        tick(true, false);
    }
    const LcRound *r = lc_online_round(authority);
    const Counter *c = lc_online_state(authority);
    assert(r->winner > 0 && c->locked && c->hits > 0);
    for (unsigned i = 0; i < LC_PLAYERS - 1; ++i) {
        if (guests[i]) {
            const LcRound *view = lc_online_round(guests[i]);
            assert(!memcmp(view->stats, r->stats, sizeof r->stats));
            assert(view->winner == r->winner && view->badges == r->badges && view->tick == r->tick);
            for (unsigned j = 0; j < r->count; ++j) {
                assert(lc_online_status(guests[i])->wins[j] == lc_online_status(authority)->wins[j]);
            }
            for (unsigned group = 0; group < 2; ++group) {
                const LcNetGroup *g = network_groups + group;
                for (unsigned j = 0; j < lc_net_group_count(g, LC_PLAYERS); ++j) {
                    NetRecord expected, received;
                    assert(lc_net_record_pack(g, c, j, 1, &expected));
                    assert(lc_net_record_pack(g, lc_online_state(guests[i]), j, 1, &received));
                    assert(!memcmp(&expected, &received, sizeof expected));
                }
            }
        }
    }
    ++completed_rounds;
}
int main(int argc, char **argv) {
    setvbuf(stdout, NULL, _IONBF, 0);
    assert(argc == 5);
    const LcGame *game = quick_online(&(LcHost){.api = LC_API,
                                                .size = sizeof(LcHost),
                                                .sceneSize = sizeof(LcScene),
                                                .roundSize = sizeof(LcRound),
                                                .runtime = &lc_runtime_v1});
    assert(game);
    LcOnlineConfig config = {.game = game,
                             .version = "1.1.0",
                             .effects = effects,
                             .effect_count = sizeof effects / sizeof *effects,
                             .minimum = 2,
                             .capacity = LC_PLAYERS,
                             .host = true,
                             .seed = 31,
                             .transport = {.endpoint = {"127.0.0.1", (uint16_t)atoi(argv[3]), "localhost"},
                                           .cert = argv[1],
                                           .key = argv[2],
                                           .roots = argv[1],
                                           .grace_ms = 10000}};
    assert(fw_name_set(&config.transport.local_name, "Host", 4));
    uint32_t compatible = lc_online_protocol(&config);
    config.version = "different";
    assert(compatible != lc_online_protocol(&config));
    config.version = "1.1.0";
    authority = lc_online_open(&config);
    assert(authority);
    config.host = false;
    for (unsigned i = 0; i < LC_PLAYERS - 1; ++i) {
        char name[32];
        snprintf(name, sizeof name, "Guest %u", i + 1);
        assert(fw_name_set(&config.transport.local_name, name, strlen(name)));
        config.transport.endpoint.port = (uint16_t)atoi(argv[i ? 3 : 4]);
        guests[i] = lc_online_open(&config);
        assert(guests[i]);
    }
    while (lc_online_status(authority)->population != LC_PLAYERS) {
        tick(true, false);
    }
    for (unsigned i = 0; i < 30; ++i) {
        tick(true, false);
    }
    ready(NULL);
    for (unsigned i = 0; i < 90; ++i) {
        tick(false, false);
    }
    assert(lc_online_status(authority)->phase == LC_ON_LOADING);
    while (!all_phase(LC_ON_COUNTDOWN)) {
        tick(true, false);
    }
    Counter intro_host = {0}, intro_guest = {0};
    intro_begin(&intro_host, lc_online_context(authority), LC_PREP_CINEMATIC);
    intro_begin(&intro_guest, lc_online_context(guests[0]), LC_PREP_CINEMATIC);
    assert(intro_host.target == intro_guest.target && intro_host.interval == intro_guest.interval);
    puts("PASS online loading barrier: 20 players, explicit baseline, dense local slots");
    /* One guest cannot skip a 20-human introduction. */
    lc_online_skip(guests[0]);
    for (unsigned i = 0; i < 10; ++i) {
        tick(true, false);
    }
    assert(!lc_online_status(authority)->presentation.skipped);
    for (unsigned i = 1; i < 12; ++i) {
        lc_online_skip(guests[i]);
    }
    while (!lc_online_status(authority)->presentation.skipped) {
        tick(true, false);
    }
    while (!all_phase(LC_ON_PLAYING)) {
        tick(true, false);
    }
    fw_player_id_t departed = fw_player_local(lc_online_players(guests[3]))->id;
    lc_online_close(guests[3]);
    guests[3] = NULL;
    while (fw_player_find(&lc_online_players(authority)->roster, departed)) {
        tick(true, false);
    }
    assert(fw_name_set(&config.transport.local_name, "Late guest", 10));
    config.transport.endpoint.port = (uint16_t)atoi(argv[3]);
    LcOnline *late = lc_online_open(&config);
    assert(late);
    for (unsigned i = 0; i < 800 && lc_online_status(late)->phase != LC_ON_FAILED; ++i) {
        tick(true, false);
        lc_online_tick(late, (LcInput){0}, true);
    }
    assert(lc_online_status(late)->phase == LC_ON_FAILED);
    lc_online_close(late);
    puts("PASS locked roster: a new identity cannot take a departed seat during play");
    verify_results();
    assert(sounds_received > 0);
    fw_player_id_t first_winner =
        lc_online_context(authority)->players[lc_online_round(authority)->winner].id;
    puts("PASS online Quick Tap: remote taps, local HUD, majority skip, cues and identical results");

    /* A hole in the transport roster becomes a dense 19-player next round. */
    assert(lc_online_rematch(authority));
    while (!all_phase(LC_ON_LOBBY)) {
        tick(true, false);
    }
    ready(NULL);
    while (!all_phase(LC_ON_COUNTDOWN)) {
        tick(true, false);
    }
    assert(lc_online_status(authority)->count == LC_PLAYERS - 1);
    assert(lc_online_status(authority)->presentation.cinematic_end == 0);
    bool score_preserved = false;
    for (unsigned j = 0; j < lc_online_status(authority)->count; ++j) {
        if (lc_online_context(authority)->players[j].id == first_winner) {
            assert(lc_online_status(authority)->wins[j] == 1);
            score_preserved = true;
        }
    }
    assert(score_preserved);
    verify_results();

    assert(lc_online_rematch(authority));
    while (!all_phase(LC_ON_LOBBY)) {
        tick(true, false);
    }
    guests[3] = lc_online_open(&config);
    assert(guests[3]);
    // The first status packet still has to supply the actual rematch run.
    lc_online_ready(guests[3], true);
    while (lc_online_status(authority)->population != LC_PLAYERS ||
           !fw_player_local(lc_online_players(guests[3]))) {
        tick(true, false);
    }
    ready(guests[3]);
    while (!all_phase(LC_ON_COUNTDOWN)) {
        tick(true, false);
    }
    unsigned new_slot = lc_online_round(guests[3])->localPlayer;
    assert(new_slot < LC_PLAYERS && lc_online_status(guests[3])->wins[new_slot] == 0);
    unsigned total_wins = 0;
    for (unsigned j = 0; j < LC_PLAYERS; ++j) {
        assert(lc_online_status(guests[3])->wins[j] == lc_online_status(authority)->wins[j]);
        total_wins += lc_online_status(guests[3])->wins[j];
    }
    assert(total_wins == 2);
    puts("PASS authoritative standings: identity survives compaction; later joiner receives past wins");
    LcOnlineMetrics metrics = lc_online_metrics(authority);
    assert(metrics.replication.largest_packet <= FW_NET_PAYLOAD && metrics.largest_control <= 384);
    assert(completed_rounds == 2);
    printf("PASS online rematch: fresh epoch, released seat compacted, max state=%zu control=%zu bytes\n",
           metrics.replication.largest_packet, metrics.largest_control);
    for (unsigned i = 0; i < LC_PLAYERS - 1; ++i) {
        lc_online_close(guests[i]);
    }
    lc_online_close(authority);
}
