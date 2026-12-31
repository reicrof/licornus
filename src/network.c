#include "network.h"
#include <fieldwork/replication.h>
#include <fieldwork/game.h>
#include <stdlib.h>

_Static_assert(LC_PLAYERS == 20 && FW_NET_PLAYERS >= LC_PLAYERS, "Fieldwork must support at least 20 remote seats");
_Static_assert(sizeof(float) == 4 && sizeof(uint32_t) == 4, "Network fields require 32-bit floats/integers");

struct LcNetSession {
    fw_net_t *transport;
    const LcGame *game;
    fw_players_t players;
    fw_alloc_t *arena;
    fw_entity_registry_t *entities;
    fw_replication_type_t types[LC_NET_GROUPS];
    fw_property_t fields[LC_NET_GROUPS][LC_NET_FIELDS + 1];
    NetRecord records[LC_NET_RECORDS], staged[LC_NET_RECORDS];
    fw_entity_id_t ids[LC_NET_RECORDS];
    unsigned first[LC_NET_GROUPS], count;
    uint32_t epoch;
    uint64_t tick, input_tick, submit_tick, publish_tick, sequence, last_send;
    uint64_t last_publication;
    uint64_t sample_tick;
    bool refresh;
    uint8_t last_input[LC_NET_INPUT_MAX];
    size_t last_size;
    struct {
        fw_peer_t peer;
        uint64_t sequence, received, processed, acknowledged;
        LcInput input;
    } seats[LC_PLAYERS];
    LcNetMetrics metrics;
    const char *error;
    LcNetObserver observer;
    void *observer_user;
    LcNetPacketObserver trace;
    void *trace_user;
    uint64_t received[LC_NET_RECORDS];
    uint8_t record_slots[LC_PLAYERS];
    unsigned active_records;
};
static bool authority(const LcNetSession *n) { return n->players.role != FW_PLAYERS_GUEST; }
static bool visible(void *user, fw_peer_t peer, fw_entity_id_t id, fw_entity_ref_t entity) {
    (void)id;
    LcNetSession *n = user;
    if (!entity.kind || entity.kind > n->game->network.group_count || !entity.object) return false;
    const LcNetGroup *g = n->game->network.groups + entity.kind - 1;
    const NetRecord *record = entity.object;
    if (g->per_player && record->index >= n->active_records) return false;
    if (!g->owner_only) return true;
    unsigned slot = record->index < LC_PLAYERS ? n->record_slots[record->index] : LC_PLAYERS;
    return slot < n->players.capacity && n->seats[slot].peer == peer &&
           fw_player_connected(&n->players, slot);
}
static void packet(void *user, const uint8_t *data, size_t size) {
    (void)data;
    LcNetSession *n = user;
    ++n->metrics.packets;
    n->metrics.bytes += size;
    if (size > n->metrics.largest_packet) n->metrics.largest_packet = size;
    if (n->trace) n->trace(n->trace_user, data, size);
}
static fw_property_type_t wire_type(LcNetType type) {
    static const fw_property_type_t types[] = {
        FW_PROP_BOOL, FW_PROP_U8, FW_PROP_U16, FW_PROP_U32, FW_PROP_I32, FW_PROP_F32, FW_PROP_U16
    };
    return types[type];
}
LcNetSession *lc_net_attach(fw_net_t *transport, const LcGame *game,
                            fw_players_role_t role, unsigned capacity, uint32_t epoch) {
    if (!transport || !epoch || !lc_net_protocol(game, capacity) ||
        (role != FW_PLAYERS_HOST && role != FW_PLAYERS_DEDICATED && role != FW_PLAYERS_GUEST)) return NULL;
    LcNetSession *n = calloc(1, sizeof *n);
    if (!n) return NULL;
    n->game = game; n->epoch = epoch;
    n->active_records = capacity;
    for (unsigned i = 0; i < LC_PLAYERS; ++i) n->record_slots[i] = i;
    if (!fw_players_init(&n->players, capacity, role)) goto fail;
    if (authority(n)) {
        n->arena = fw_alloc_create("Licornus network records", 8u << 20, 0);
        if (!n->arena) goto fail;
        n->entities = fw_entity_registry_create_with_groups(n->arena, LC_NET_RECORDS, 1);
        if (!n->entities) goto fail;
    }
    for (unsigned i = 0; i < game->network.group_count; ++i) {
        const LcNetGroup *g = game->network.groups + i;
        fw_property_t *fields = n->fields[i];
        fields[0] = (fw_property_t)FW_PROPERTY_RESET(NetRecord, epoch);
        /* The immutable registry slot already identifies the pool entry.
         * Keep its index locally, but do not send a second copy. */
        for (unsigned j = 0; j < g->field_count; ++j) fields[j + 1] = (fw_property_t){
            .offset = offsetof(NetRecord, values) + j * sizeof(NetValue),
            .type = wire_type(g->fields[j].type), .discontinuity = g->fields[j].reset};
        n->types[i] = (fw_replication_type_t){.kind = (uint16_t)(i + 1), .size = sizeof(NetRecord),
            .properties = fields, .count = g->field_count + 1};
        n->first[i] = n->count;
        for (unsigned j = 0; j < lc_net_group_count(g, capacity); ++j) {
            unsigned k = n->count++;
            n->records[k] = (NetRecord){.epoch = epoch, .index = (uint16_t)j};
            if (authority(n)) {
                n->ids[k] = fw_entity_register(n->entities, n->records + k, (uint16_t)(i + 1));
                if ((uint32_t)n->ids[k].value != k + 1) goto fail;
            }
        }
    }
    fw_replication_config_t cfg = {.capacity = n->count, .types = n->types,
        .type_count = game->network.group_count, .visible = visible, .user = n,
        .interval_ticks = 2, .observe_packet = packet};
    if (!fw_replication_enable(transport, &cfg)) goto fail;
    n->transport = transport;
    return n;
fail:
    lc_net_close(n);
    return NULL;
}
void lc_net_close(LcNetSession *n) {
    if (!n) return;
    if (n->transport) fw_net_disconnect(n->transport);
    if (n->entities) {
        fw_entity_registry_close(n->entities);
        fw_entity_dispatch(n->entities, NULL, NULL);
    }
    if (n->arena) fw_alloc_release(n->arena);
    free(n);
}
fw_players_t *lc_net_players(LcNetSession *n) { return n ? &n->players : NULL; }
fw_net_t *lc_net_transport(LcNetSession *n) { return n ? n->transport : NULL; }
LcNetMetrics lc_net_metrics(const LcNetSession *n) { return n ? n->metrics : (LcNetMetrics){0}; }
uint64_t lc_net_sample_tick(const LcNetSession *n) { return n ? n->sample_tick : 0; }
const char *lc_net_error(const LcNetSession *n) { return n && n->error ? n->error : ""; }
void lc_net_observe(LcNetSession *n, LcNetObserver callback, void *user) {
    if (n) { n->observer = callback; n->observer_user = user; }
}
void lc_net_trace(LcNetSession *n, LcNetPacketObserver callback, void *user) {
    if (n) { n->trace = callback; n->trace_user = user; }
}
void lc_net_epoch(LcNetSession *n, uint32_t epoch) {
    if (!n || !epoch || epoch == n->epoch) return;
    n->epoch = epoch;
    n->refresh = true;
    n->last_size = 0;
    n->sample_tick = 0;
    memset(n->received, 0, sizeof n->received);
    for (unsigned i = 0; i < LC_PLAYERS; ++i) {
        n->seats[i].input = (LcInput){0};
        n->seats[i].received = 0;
    }
}
void lc_net_slots(LcNetSession *n, const uint8_t *slots, unsigned count) {
    if (!n || !slots || count > LC_PLAYERS) return;
    memset(n->record_slots, LC_PLAYERS, sizeof n->record_slots);
    memcpy(n->record_slots, slots, count);
    n->active_records = count;
}
bool lc_net_pump(LcNetSession *n, uint64_t tick) {
    if (!n || !tick || tick <= n->tick) return false;
    n->tick = tick;
    fw_net_update(n->transport);
    fw_net_message_t message;
    int slot;
    while (fw_players_poll(n->transport, &n->players, &message, &slot)) {
        if (!authority(n)) {
            if (message.kind == FW_NET_RESUMED) { n->last_size = 0; n->last_send = 0; }
            if (n->observer) n->observer(n->observer_user, &message, slot);
            continue;
        }
        if (slot < 0 || (unsigned)slot >= n->players.capacity) {
            if (message.kind == FW_NET_JOIN || message.kind == FW_NET_RESUMED)
                fw_players_refuse(n->transport, &message, NULL, 0);
            continue;
        }
        if (message.kind == FW_NET_JOIN || message.kind == FW_NET_RESUMED) {
            /* Preserve input sequence across resume; Fieldwork preserves it too. */
            uint64_t sequence = message.kind == FW_NET_RESUMED ? n->seats[slot].sequence : 0;
            uint64_t processed = message.kind == FW_NET_RESUMED ? n->seats[slot].processed : 0;
            memset(n->seats + slot, 0, sizeof n->seats[slot]);
            n->seats[slot].peer = message.peer;
            n->seats[slot].sequence = sequence;
            n->seats[slot].processed = processed;
            n->refresh = true;
        } else if (message.kind == FW_NET_LOST || message.kind == FW_NET_LEFT) {
            n->seats[slot].input = (LcInput){0};
            n->seats[slot].peer = 0;
            if (message.kind == FW_NET_LEFT) n->seats[slot].sequence = 0;
        } else if (message.kind == FW_NET_INPUT) {
            LcInput input;
            if (message.peer != n->seats[slot].peer || message.tick <= n->seats[slot].sequence ||
                !lc_net_input_read(&n->game->network, n->epoch, message.data, message.size, &input)) {
                ++n->metrics.rejected_inputs;
                continue;
            }
            n->seats[slot].sequence = message.tick;
            n->seats[slot].received = tick;
            /* Edges from different samples survive the same pump. Latest aim
             * wins; transactions needing exact ordering use a future command API. */
            input.pressed |= n->seats[slot].input.pressed;
            input.released |= n->seats[slot].input.released;
            n->seats[slot].input = input;
        }
        if (n->observer) n->observer(n->observer_user, &message, slot);
    }
    return fw_net_session_stats(n->transport).state != FW_NET_FAILED;
}
bool lc_net_inputs(LcNetSession *n, LcRound *r, LcInput local) {
    if (!n || !r || !authority(n) || !n->tick || n->input_tick == n->tick ||
        r->count > n->players.capacity) return false;
    n->input_tick = n->tick;
    if (!local.active) local = (LcInput){0};
    local.held &= n->game->network.actions;
    local.pressed &= n->game->network.actions;
    local.released &= n->game->network.actions;
    r->routedInputs = true;
    r->humans = r->bots = 0;
    r->localPlayer = LC_PLAYERS;
    memset(r->inputs, 0, sizeof r->inputs);
    const fw_player_t *self = fw_player_local(&n->players);
    if (self) r->localPlayer = self->slot;
    for (unsigned i = 0; i < r->count; ++i) {
        const fw_player_t *p = fw_player_at(&n->players.roster, i);
        if (!p) continue;
        if (p->flags & FW_PLAYER_BOT) { r->bots |= UINT32_C(1) << i; continue; }
        r->humans |= UINT32_C(1) << i;
        if (self && self->slot == i) r->inputs[i] = local;
        else if (fw_player_connected(&n->players, i) && n->seats[i].received &&
                 n->tick - n->seats[i].received < (FW_TICK_RATE + 9) / 10)
            r->inputs[i] = n->seats[i].input;
        n->seats[i].input.pressed = n->seats[i].input.released = 0;
        n->seats[i].processed = n->seats[i].sequence;
    }
    return true;
}
bool lc_net_submit(LcNetSession *n, LcInput input) {
    if (!n || authority(n) || !n->tick || n->submit_tick == n->tick) return false;
    n->submit_tick = n->tick;
    uint8_t data[LC_NET_INPUT_MAX];
    size_t size = lc_net_input_pack(&n->game->network, n->epoch, input, data);
    if (!size) return false;
    uint32_t actions = n->game->network.actions;
    unsigned refresh_ticks = input.active && (input.held & actions) ? (FW_TICK_RATE + 19) / 20 : (FW_TICK_RATE + 4) / 5;
    if (!((input.pressed | input.released) & actions) && n->last_size == size && !memcmp(n->last_input, data, size) &&
        n->tick - n->last_send < refresh_ticks) return true;
    bool sent = fw_net_send_input(n->transport, ++n->sequence, data, size);
    if (sent) {
        memcpy(n->last_input, data, size); n->last_size = size; n->last_send = n->tick;
        ++n->metrics.sent_inputs;
    }
    return sent;
}
bool lc_net_publish(LcNetSession *n, const void *state) {
    if (!n || !state || !authority(n) || !n->tick || n->publish_tick == n->tick) return false;
    n->error = NULL;
    n->publish_tick = n->tick;
    if (!fw_replication_due(n->transport, n->tick)) return true;
    for (unsigned i = 0; i < n->game->network.group_count; ++i) {
        const LcNetGroup *g = n->game->network.groups + i;
        for (unsigned j = 0; j < lc_net_group_count(g, n->players.capacity); ++j)
            if (!lc_net_record_pack(g, state, j, n->epoch, n->staged + n->first[i] + j)) {
                ++n->metrics.rejected_states;
                n->error = "Non-finite or out-of-range declared state";
                return false;
            }
    }
    bool changed = memcmp(n->records, n->staged, n->count * sizeof(NetRecord)) != 0;
    bool due = changed || n->refresh || n->tick - n->last_publication >= (FW_TICK_RATE + 4) / 5;
    for (unsigned slot = 0; slot < n->players.capacity; ++slot) if (fw_player_connected(&n->players, slot)) {
        fw_net_stats_t stats = fw_net_stats(n->transport, n->seats[slot].peer);
        due |= stats.replication.oldest_ticks != 0 || n->seats[slot].processed != n->seats[slot].acknowledged;
    }
    if (!due) return true;
    memcpy(n->records, n->staged, n->count * sizeof(NetRecord));
    for (unsigned slot = 0; slot < n->players.capacity; ++slot) if (fw_player_connected(&n->players, slot)) {
        /* Prioritize the local pawn or budget. Fall back to the shared record.
         * Focus also carries the processed input acknowledgement while idle. */
        unsigned focus = 0;
        unsigned record_slot = LC_PLAYERS;
        for (unsigned k = 0; k < LC_PLAYERS; ++k)
            if (n->record_slots[k] == slot) { record_slot = k; break; }
        for (unsigned g = 0; record_slot < LC_PLAYERS && g < n->game->network.group_count; ++g)
            if (n->game->network.groups[g].per_player) { focus = n->first[g] + record_slot; break; }
        if (!fw_replication_focus(n->transport, n->seats[slot].peer, n->ids[focus],
                                   n->seats[slot].processed)) {
            n->error = "Fieldwork rejected input acknowledgement/focus";
            return false;
        }
    }
    ++n->metrics.publications;
    bool ok = fw_replication_publish(n->transport, n->entities, n->tick);
    if (!ok) n->error = "Fieldwork rejected state publication";
    else {
        n->last_publication = n->tick;
        n->refresh = false;
        for (unsigned slot = 0; slot < n->players.capacity; ++slot)
            n->seats[slot].acknowledged = n->seats[slot].processed;
    }
    return ok;
}
unsigned lc_net_receive(LcNetSession *n, void *state) {
    if (!n || !state || authority(n)) return 0;
    /* Unreliable state may arrive before the reliable roster. Keep changes
     * pending until the local identity is known, including owner-only records. */
    if (!fw_player_local(&n->players)) return 0;
    unsigned applied = 0, ignored;
    while (fw_replica_poll_changed(n->transport, &ignored)) {}
    /* A reliable epoch announcement may follow its unreliable baseline.
     * Inspect retained replicas too; do not lose that baseline at the boundary. */
    for (unsigned slot = 0; slot < n->count; ++slot) {
        const fw_replica_t *r = fw_replica_at(n->transport, slot);
        if (!r || !r->object || !r->kind || r->kind > n->game->network.group_count) continue;
        const LcNetGroup *g = n->game->network.groups + r->kind - 1;
        unsigned first = n->first[r->kind - 1];
        if (slot < first || slot - first >= lc_net_group_count(g, n->players.capacity)) continue;
        NetRecord record = *(const NetRecord *)r->object;
        record.index = (uint16_t)(slot - first);
        if (record.epoch != n->epoch) continue;
        if (g->per_player && record.index >= n->active_records) continue;
        const fw_player_t *self = fw_player_local(&n->players);
        if (g->owner_only && (!self || self->slot != n->record_slots[record.index])) continue;
        if (n->received[slot] && n->received[slot] >= r->tick) continue;
        lc_net_record_apply(g, &record, state);
        n->received[slot] = r->tick;
        if (r->tick > n->sample_tick) n->sample_tick = r->tick;
        ++applied;
    }
    return applied;
}
bool lc_net_complete(const LcNetSession *n) {
    if (!n) return false;
    const fw_player_t *self = fw_player_local(&n->players);
    if (!self) return false;
    for (unsigned i = 0; i < n->game->network.group_count; ++i) {
        const LcNetGroup *g = n->game->network.groups + i;
        for (unsigned j = 0; j < lc_net_group_count(g, n->players.capacity); ++j) {
            if (g->per_player && j >= n->active_records) continue;
            if (g->owner_only && self->slot != n->record_slots[j]) continue;
            if (!n->received[n->first[i] + j]) return false;
        }
    }
    return true;
}
