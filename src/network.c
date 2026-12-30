#include "network_state.h"
#include <fieldwork/snapshot.h>
#include "fieldwork_snapshots.h"

bool lic_network_sample(const fw_game_t *game, fw_game_network_sample_t *out) {
    const App *a = game->state;
    fw_snapshot_writer_t w;
    fw_snapshot_begin(&w, fw_game_completed_ticks(game));
    if (!fw_game_snapshot_engine(game, &w)) return false;
    LcNetworkState *state = fw_alloc_push_struct(game->frame, LcNetworkState);
    if (!state) return false;
    state->round = a->round;
    state->scene = a->scene;
    state->falls = a->fallFrame;
    for (unsigned i = 0; i < LC_PLAYERS; ++i) state->appearance[i] = a->fits[i].look;
    memcpy(state->colors, a->colors, sizeof state->colors);
    memcpy(state->tracks, a->trackPlan, sizeof state->tracks);
    memcpy(state->trackFinished, a->trackFinished, sizeof state->trackFinished);
    memcpy(state->wins, a->wins, sizeof state->wins);
    state->timer = a->timer; state->roundTicks = a->roundTicks; state->mode = a->mode;
    state->bots = a->bots; state->target = a->target; state->seed = a->seed;
    state->party = a->party; state->practice = a->practice;
    if (!fw_snapshot_record(&w, "licornus.round", FW_SNAPSHOT_LcNetworkState_BYTES) ||
        !fw_snapshot_LcNetworkState(state, fw_snapshot_write, &w)) return false;
    if (a->state && a->current >= 0 && a->current <= STUDIO_SLOT) {
        const Item *item = &a->items[a->current];
        if (!item->game || !item->network_encode) return false;
        size_t bytes = item->network_encode(NULL, NULL, NULL);
        if (!bytes || !fw_snapshot_record(&w, item->id, bytes) ||
            item->network_encode(a->state, fw_snapshot_write, &w) != bytes) return false;
    }
    return fw_snapshot_finish(&w, out);
}

// Catalog/serializer integration only. No game initialize, step or draw calls.
bool lic_network_check(fw_game_t *g) {
    App *a = g->state;
    for (int slot = -1; slot <= a->total; ++slot) {
        int index = slot == a->total ? STUDIO_SLOT : slot;
        if (index >= 0) {
            if (index == STUDIO_SLOT && !*a->items[index].id) continue;
            if (!activate(a, index)) return false;
            a->current = index;
            const Item *i = &a->items[index];
            a->state = history_state(g, i->game->state_size);
            if (!a->state || !i->network_encode) return false;
            memset(a->state, 0, i->game->state_size);
        }
        fw_alloc_tmp_t scratch = fw_alloc_tmp_begin(g->frame);
        uint64_t before = fw_replay_hash_bytes(0, a, sizeof *a);
        fw_game_network_sample_t first, second;
        bool ok = lic_network_sample(g, &first);
        fw_alloc_tmp_end(&scratch);
        scratch = fw_alloc_tmp_begin(g->frame);
        ok = ok && lic_network_sample(g, &second) && first.bytes && first.messages &&
             first.bytes == second.bytes && first.messages == second.messages &&
             before == fw_replay_hash_bytes(0, a, sizeof *a);
        if (index >= 0) {
            const Item *i = &a->items[index];
            ok = ok && first.bytes > i->network_encode(NULL, NULL, NULL);
            const uint8_t *p = a->state;
            for (size_t k = 0; ok && k < i->game->state_size; ++k) ok = p[k] == 0;
        }
        fw_alloc_tmp_end(&scratch);
        if (!ok) return false;
        printf("PASS snapshot host %s: %llu bytes in %llu messages, read-only\n",
               index < 0 ? "menu" : a->items[index].id,
               (unsigned long long)first.bytes, (unsigned long long)first.messages);
        a->state = NULL;
    }
    return true;
}
