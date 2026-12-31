#include "online.h"
#include "online_clock.h"
#include <fieldwork/game.h>
#include <stdlib.h>

enum {
    ON_WIRE = 3,
    ON_STATUS = 1,
    ON_READY,
    ON_LOADED,
    ON_SKIP,
    ON_CUES,
    ON_CONTROL_MAX = 512,
    ON_EVENTS = 128,
    ON_EFFECTS = 96,
    ON_CUE_IDS = 12
};
_Static_assert(LC_PREP_VALUES <= 32, "The settings presence mask has 32 bits");
static const LcNetField header_fields[] = {
    LC_NET_FIELD(LcOnlineClock, origin, U32), LC_NET_FIELD(LcOnlineClock, outcome, U32)};
typedef struct {
    uint32_t sequence, tick;
    uint8_t count, ids[ON_CUE_IDS];
} SoundEvent;
struct LcOnline {
    LcOnlineConfig config;
    LcGame projection;
    LcNetGroup groups[LC_NET_GROUPS];
    LcNetField shared_fields[LC_NET_FIELDS];
    char effects[ON_EFFECTS][48];
    LcNetSession *net;
    unsigned char *world;
    size_t offset;
    LcRound round;
    LcPregameContext context;
    LcOnlineStatus status;
    fw_lobby_t lobby;
    fw_match_flow_t flow;
    PrepFlow presentation;
    uint8_t slots[LC_PLAYERS];
    fw_player_id_t identities[LC_PLAYERS];
    fw_player_id_t score_ids[LC_PLAYERS];
    uint32_t scores[LC_PLAYERS];
    uint64_t tick;
    uint32_t revision, sent[LC_PLAYERS], stamp, clock_seen, clock_received, status_received;
    uint32_t requested_ready, loaded_sent, skip_votes;
    uint32_t event_serial, event_sent[LC_PLAYERS], event_received;
    SoundEvent events[ON_EVENTS];
    bool ready_dirty, skip_dirty, start, synchronized;
    LcOnlineMetrics metrics;
};
static LcOnlineClock *header(LcOnline *o) { return (LcOnlineClock *)o->world; }
static void *state(LcOnline *o) { return o->world + o->offset; }
static uint32_t hash_text(uint32_t h, const char *s) {
    for (; s && *s; ++s) {
        h = (h ^ (uint8_t)*s) * 16777619u;
    }
    return (h ^ 255u) * 16777619u;
}
static bool project(LcOnline *o, const LcOnlineConfig *c) {
    if (!c || !c->game || !c->game->network.playable || !c->version || !c->minimum ||
        c->minimum > c->capacity || c->capacity > LC_PLAYERS || c->effect_count > ON_EFFECTS ||
        (c->effect_count && !c->effects) ||
        !lc_net_protocol(c->game, c->capacity)) {
        return false;
    }
    o->config = *c;
    o->offset = (sizeof(LcOnlineClock) + _Alignof(max_align_t) - 1) & ~(_Alignof(max_align_t) - 1);
    if (c->game->state_size > (32u << 20) || !c->game->step || !c->game->draw) {
        return false;
    }
    o->projection = *c->game;
    o->projection.state_size += o->offset;
    /* Reuse an existing singleton's record envelope when there is room. This
     * is a host projection; games keep their original declarations and state. */
    unsigned shared = c->game->network.group_count;
    for (unsigned i = 0; i < c->game->network.group_count; ++i) {
        const LcNetGroup *g = c->game->network.groups + i;
        if (!g->per_player && g->count == 1 && g->field_count <= LC_NET_FIELDS - 2) {
            shared = i;
            break;
        }
    }
    if (shared == c->game->network.group_count && shared == LC_NET_GROUPS) return false;
    memcpy(o->shared_fields, header_fields, sizeof header_fields);
    o->groups[0] = (LcNetGroup){.stride = o->projection.state_size, .count = 1,
        .fields = o->shared_fields, .field_count = 2};
    unsigned groups = 1;
    for (unsigned i = 0; i < c->game->network.group_count; ++i) {
        const LcNetGroup *g = c->game->network.groups + i;
        if (i == shared) {
            for (unsigned j = 0; j < g->field_count; ++j) {
                o->shared_fields[j + 2] = g->fields[j];
                o->shared_fields[j + 2].offset += o->offset + g->offset;
            }
            o->groups[0].field_count += g->field_count;
        } else {
            o->groups[groups] = *g;
            o->groups[groups++].offset += o->offset;
        }
    }
    o->projection.network.groups = o->groups;
    o->projection.network.group_count = groups;
    for (unsigned i = 0; i < c->effect_count; ++i) {
        if (!c->effects[i] || !*c->effects[i] || strlen(c->effects[i]) >= sizeof o->effects[i] ||
            strchr(c->effects[i], ',')) {
            return false;
        }
        for (unsigned j = 0; j < i; ++j) {
            if (!strcmp(c->effects[i], o->effects[j])) {
                return false;
            }
        }
        snprintf(o->effects[i], sizeof o->effects[i], "%s", c->effects[i]);
    }
    return true;
}
static uint32_t protocol(LcOnline *o) {
    uint32_t p = lc_net_protocol(&o->projection, o->config.capacity);
    if (!p) {
        return 0;
    }
    p = hash_text(p ^ ON_WIRE, o->config.version);
    for (unsigned i = 0; i < o->config.effect_count; ++i) {
        p = hash_text(p, o->effects[i]);
    }
    return p ? p : 1;
}
uint32_t lc_online_protocol(const LcOnlineConfig *c) {
    LcOnline *o = calloc(1, sizeof *o);
    uint32_t p = o && project(o, c) ? protocol(o) : 0;
    free(o);
    return p;
}
static fw_players_t *players(LcOnline *o) { return lc_net_players(o->net); }
static void fail(LcOnline *o, const char *why) {
    o->status.phase = LC_ON_FAILED;
    snprintf(o->status.reason, sizeof o->status.reason, "%s", why);
    ++o->revision;
}
static fw_net_buffer_t writer(uint8_t *data, unsigned type) {
    fw_net_buffer_t b = {.data = data, .size = ON_CONTROL_MAX};
    fw_net_put(&b, 0x4c43, 2);
    fw_net_put(&b, ON_WIRE, 1);
    fw_net_put(&b, type, 1);
    return b;
}
static void put_float(fw_net_buffer_t *b, float f) {
    uint32_t v;
    memcpy(&v, &f, sizeof v);
    fw_net_put(b, v, 4);
}
static float get_float(fw_net_buffer_t *b) {
    uint32_t v = (uint32_t)fw_net_get(b, 4);
    float f;
    memcpy(&f, &v, sizeof f);
    if (!isfinite(f)) {
        b->bad = true;
    }
    return f;
}
static bool send_slot(LcOnline *o, unsigned slot, fw_net_buffer_t b, bool cue) {
    if (b.bad || b.pos > ON_CONTROL_MAX) {
        return false;
    }
    bool ok = fw_player_send_event(lc_net_transport(o->net), players(o), slot, b.data, b.pos);
    if (ok) {
        if (cue) {
            ++o->metrics.cue_packets;
            o->metrics.cue_bytes += b.pos;
        } else {
            ++o->metrics.control_packets;
            o->metrics.control_bytes += b.pos;
        }
        if (b.pos > o->metrics.largest_control) {
            o->metrics.largest_control = b.pos;
        }
    }
    return ok;
}
static void update_round_info(LcOnline *o) {
    // Both structures start with the fields in round_fields.inc.
    _Static_assert(sizeof(LcRoundInfo) <= offsetof(LcRound, music), "round prefix");
    memcpy(&o->context.round_info, &o->round, sizeof o->context.round_info);
    o->context.round_info.seed = o->status.seed;
}
static void roster(LcOnline *o) {
    fw_players_t *p = players(o);
    const fw_player_t *self = fw_player_local(p);
    o->status.population = 0;
    uint32_t connected = 0, ready = 0;
    for (unsigned k = 0; k < p->capacity; ++k) {
        const fw_player_t *at = fw_player_at(&p->roster, k);
        if (o->config.host && at && o->score_ids[k] != at->id) {
            o->score_ids[k] = at->id;
            o->scores[k] = 0;
        }
        if (at && !(at->flags & (FW_PLAYER_BOT | FW_PLAYER_RESERVED))) {
            connected |= 1u << k;
            ++o->status.population;
            if (o->lobby.ready[k] == at->id) {
                ready |= 1u << k;
            }
        }
    }
    if (o->config.host && (connected != o->status.connected || ready != o->status.ready)) {
        o->status.connected = connected;
        o->status.ready = ready;
        ++o->revision;
    }
    o->round.localPlayer = LC_PLAYERS;
    o->context.local = LC_PLAYERS;
    for (unsigned k = 0; k < o->status.count; ++k) {
        const fw_player_t *at = fw_player_at(&p->roster, o->slots[k]);
        bool same = at && at->id == o->identities[k];
        LcParticipant *participant = &o->context.players[k];
        if (same) {
            participant->id = at->id;
            snprintf(participant->name, sizeof participant->name, "%.47s", fw_name_text(&at->name));
            participant->color = at->color;
            o->round.color[k] = at->color;
        }
        participant->human = participant->participant = true;
        participant->connected = same && !(at->flags & FW_PLAYER_RESERVED);
        if (same && self && self->id == at->id) {
            o->round.localPlayer = o->context.local = k;
        }
    }
    update_round_info(o);
}
static void reset_world(LcOnline *o) {
    memset(o->world, 0, o->projection.state_size);
    header(o)->outcome = 1u << LC_PLAYERS; /* winner == -1 */
    o->round = (LcRound){.count = o->status.count,
                         .seed = o->status.seed,
                         .dt = FW_TICK_DT,
                         .winner = -1,
                         .routedInputs = true,
                         .localPlayer = LC_PLAYERS,
                         .humans = (1u << o->status.count) - 1};
    o->context.session = 1;
    o->context.round = o->status.run;
    o->context.game_id = o->config.game->id;
    o->context.count = o->status.count;
    o->context.seed = o->status.seed;
    o->context.authority = o->config.host;
    roster(o);
    o->event_received = o->event_serial = 0;
    memset(o->event_sent, 0, sizeof o->event_sent);
    o->loaded_sent = 0;
    o->skip_votes = 0;
    o->synchronized = o->config.host;
    o->clock_seen = o->clock_received = 0;
    lc_net_epoch(o->net, o->status.run + 1);
    lc_net_slots(o->net, o->slots, o->status.count);
    if (o->config.host && o->config.game->initialize) {
        o->config.game->initialize(state(o), &o->round, &o->context);
    }
}
static void write_status(LcOnline *o, fw_net_buffer_t *b) {
    fw_net_put(b, o->revision, 4);
    fw_net_put(b, o->status.run, 4);
    fw_net_put(b, o->status.phase, 1);
    fw_net_put(b, o->status.seed, 4);
    fw_net_put(b, o->tick, 4);
    fw_net_put(b, o->status.ready, 4);
    fw_net_put(b, o->status.connected, 4);
    fw_net_put(b, o->status.loaded, 4);
    fw_net_put(b, o->status.count, 1);
    fw_net_put(b, o->skip_votes, 4);
    for (unsigned k = 0; k < o->status.count; ++k) {
        fw_net_put(b, o->slots[k], 1);
        fw_net_put(b, o->identities[k], 4);
        fw_net_put(b, o->status.wins[k], 4);
    }
    fw_net_put(b, o->context.settings.round.revision, 4);
    uint32_t values = 0;
    for (unsigned k = 0; k < LC_PREP_VALUES; ++k) {
        if (o->context.settings.round.value[k] != 0) {
            values |= 1u << k;
        }
    }
    fw_net_put(b, values, 4);
    for (unsigned k = 0; k < LC_PREP_VALUES; ++k) {
        if (values & (1u << k)) {
            put_float(b, o->context.settings.round.value[k]);
        }
    }
    fw_net_put(b, o->presentation.phase, 1);
    fw_net_put(b, o->presentation.skipped, 1);
    put_float(b, (float)o->presentation.age);
    put_float(b, (float)o->presentation.cinematic_end);
    put_float(b, (float)o->presentation.briefing_end);
    put_float(b, (float)o->presentation.countdown_start);
    put_float(b, (float)o->presentation.go_at);
    put_float(b, (float)o->presentation.repeat_countdown);
    size_t length = strlen(o->status.reason);
    fw_net_put(b, length, 1);
    for (size_t i = 0; i < length; ++i) {
        fw_net_put(b, (uint8_t)o->status.reason[i], 1);
    }
}
static bool read_status(LcOnline *o, fw_net_buffer_t b) {
    uint32_t revision = fw_net_get(&b, 4), run = fw_net_get(&b, 4);
    LcOnlineStatus s = o->status;
    s.run = run;
    s.phase = fw_net_get(&b, 1);
    s.seed = fw_net_get(&b, 4);
    uint32_t stamp = fw_net_get(&b, 4);
    s.ready = fw_net_get(&b, 4);
    s.connected = fw_net_get(&b, 4);
    s.loaded = fw_net_get(&b, 4);
    s.count = fw_net_get(&b, 1);
    uint32_t votes = fw_net_get(&b, 4), occupied = 0;
    uint8_t slots[LC_PLAYERS] = {0};
    fw_player_id_t ids[LC_PLAYERS] = {0};
    if (s.count > o->config.capacity || s.phase > LC_ON_FAILED || run == UINT32_MAX) {
        return false;
    }
    for (unsigned k = 0; k < s.count; ++k) {
        slots[k] = fw_net_get(&b, 1);
        ids[k] = fw_net_get(&b, 4);
        s.wins[k] = fw_net_get(&b, 4);
        if (s.wins[k] > INT32_MAX) {
            return false;
        }
        if (slots[k] >= o->config.capacity || !ids[k] || (occupied & (1u << slots[k]))) {
            return false;
        }
        occupied |= 1u << slots[k];
    }
    LcPreparation settings = {0};
    settings.revision = fw_net_get(&b, 4);
    uint32_t values = fw_net_get(&b, 4);
    for (unsigned k = 0; k < LC_PREP_VALUES; ++k) {
        if (values & (1u << k)) {
            settings.value[k] = get_float(&b);
        }
    }
    PrepFlow p = {.session = 1, .round = run};
    p.phase = fw_net_get(&b, 1);
    p.skipped = fw_net_get(&b, 1) != 0;
    p.age = get_float(&b);
    p.cinematic_end = get_float(&b);
    p.briefing_end = get_float(&b);
    p.countdown_start = get_float(&b);
    p.go_at = get_float(&b);
    p.repeat_countdown = get_float(&b);
    unsigned length = fw_net_get(&b, 1);
    if (length >= sizeof s.reason) {
        return false;
    }
    memset(s.reason, 0, sizeof s.reason);
    for (unsigned i = 0; i < length; ++i) {
        s.reason[i] = (char)fw_net_get(&b, 1);
    }
    if (!fw_net_done(b) || p.phase > LC_PREP_PLAYING || p.age < 0 || p.go_at < 0 || p.go_at > 1203 ||
        p.cinematic_end < 0 || p.briefing_end < p.cinematic_end || p.go_at < p.briefing_end ||
        revision < o->revision || run < o->status.run) {
        return false;
    }
    bool changed_run = run != o->status.run;
    o->status = s;
    o->revision = revision;
    o->stamp = stamp;
    o->status_received = (uint32_t)o->tick;
    o->presentation = p;
    o->skip_votes = votes;
    memcpy(o->slots, slots, sizeof slots);
    memcpy(o->identities, ids, sizeof ids);
    o->context.settings.round = settings;
    if (changed_run) {
        reset_world(o);
        o->skip_dirty = false;
    }
    // A roster update can arrive between a Ready click and requests(). Keep
    // that intent through lobby updates, including a late join to a rematch.
    if (s.phase != LC_ON_LOBBY) {
        o->ready_dirty = false;
        o->requested_ready = 0;
    }
    return true;
}
static void observe(void *user, const fw_net_message_t *m, int slot) {
    LcOnline *o = user;
    if (o->config.host && slot >= 0 && slot < LC_PLAYERS) {
        const fw_player_t *p = fw_player_at(&players(o)->roster, (unsigned)slot);
        if (m->kind == FW_NET_JOIN || m->kind == FW_NET_RESUMED) {
            bool participant = false;
            for (unsigned k = 0; p && k < o->status.count; ++k) {
                participant |= o->identities[k] == p->id;
            }
            if (o->status.phase != LC_ON_LOBBY && !participant) {
                fw_players_refuse(lc_net_transport(o->net), m, NULL, 0);
                return;
            }
            o->sent[slot] = 0;
            o->event_sent[slot] = o->event_serial;
            if (m->kind == FW_NET_JOIN) {
                fw_player_set_color(players(o), slot, 0x45a0d0u + slot * 0x060103u);
            }
        }
        if (m->kind == FW_NET_LOST || m->kind == FW_NET_LEFT) {
            if (p) {
                fw_match_flow_lost(&o->flow, p->id);
            } else if (o->flow.participants[slot]) {
                fw_match_flow_lost(&o->flow, o->flow.participants[slot]);
            }
            o->lobby.ready[slot] = 0;
            o->skip_votes &= ~(1u << slot);
            ++o->revision;
        }
    }
    if (!o->config.host && (m->kind == FW_NET_JOIN || m->kind == FW_NET_RESUMED)) {
        o->ready_dirty = true;
        o->loaded_sent = 0;
    }
    if (m->kind != FW_NET_EVENT) {
        return;
    }
    fw_net_buffer_t b = {.data = (uint8_t *)m->data, .size = m->size};
    if (fw_net_get(&b, 2) != 0x4c43 || fw_net_get(&b, 1) != ON_WIRE) {
        return;
    }
    unsigned type = fw_net_get(&b, 1);
    if (!o->config.host) {
        if (type == ON_STATUS) {
            if (!read_status(o, b)) {
                ++o->metrics.rejected_commands;
            }
        } else if (type == ON_CUES) {
            uint32_t run = fw_net_get(&b, 4), serial = fw_net_get(&b, 4), tick = fw_net_get(&b, 4);
            unsigned count = fw_net_get(&b, 1);
            uint8_t ids[ON_CUE_IDS];
            if (count > ON_CUE_IDS) {
                return;
            }
            for (unsigned k = 0; k < count; ++k) {
                ids[k] = fw_net_get(&b, 1);
                if (ids[k] >= o->config.effect_count) {
                    b.bad = true;
                }
            }
            if (!fw_net_done(b) || run != o->status.run || serial <= o->event_received) {
                return;
            }
            o->event_received = serial;
            /* Expired effects are not replayed after a stall or reconnect. */
            if (o->round.tick > tick + FW_TICK_RATE / 2) {
                return;
            }
            for (unsigned k = 0; k < count; ++k) {
                lc_sound(&o->round, o->effects[ids[k]]);
            }
        }
        return;
    }
    const fw_player_t *p = slot >= 0 ? fw_player_at(&players(o)->roster, slot) : NULL;
    uint32_t run = fw_net_get(&b, 4);
    if (!p || !fw_player_connected(players(o), slot) || run != o->status.run) {
        ++o->metrics.rejected_commands;
        return;
    }
    if (type == ON_READY) {
        unsigned value = fw_net_get(&b, 1);
        if (!fw_net_done(b) || value > 1 || o->status.phase != LC_ON_LOBBY) {
            return;
        }
        fw_lobby_set_ready(&o->lobby, players(o), p->id, value != 0);
    } else if (type == ON_LOADED) {
        if (!fw_net_done(b) || o->status.phase != LC_ON_LOADING) {
            return;
        }
        if (fw_match_flow_reply(&o->flow, p->id,
                                (fw_match_reply_t){.map = protocol(o), .run = run, .success = true})) {
            ++o->revision;
        }
    } else if (type == ON_SKIP) {
        if (!fw_net_done(b) || o->status.phase != LC_ON_COUNTDOWN) {
            return;
        }
        o->skip_votes |= 1u << slot;
        ++o->revision;
    } else {
        ++o->metrics.rejected_commands;
    }
}
LcOnline *lc_online_open(const LcOnlineConfig *c) {
    LcOnline *o = calloc(1, sizeof *o);
    if (!o || !project(o, c)) {
        free(o);
        return NULL;
    }
    o->world = calloc(1, o->projection.state_size);
    if (!o->world) {
        free(o);
        return NULL;
    }
    fw_net_config_t cfg = c->transport;
    cfg.protocol = protocol(o);
    cfg.capacity = c->capacity - 1;
    cfg.require_names = true;
    if (!cfg.protocol || !cfg.capacity || !fw_name_valid(&cfg.local_name)) {
        goto failure;
    }
    fw_net_t *transport = c->host
                              ? (cfg.directory.host ? fw_net_host_room(&cfg) : fw_net_listen(&cfg))
                              : (c->room && *c->room ? fw_net_join(&cfg, c->room) : fw_net_connect(&cfg));
    if (!transport) {
        goto failure;
    }
    o->net = lc_net_attach(transport, &o->projection, c->host ? FW_PLAYERS_HOST : FW_PLAYERS_GUEST,
                           c->capacity, 1);
    if (!o->net) {
        fw_net_disconnect(transport);
        goto failure;
    }
    lc_net_observe(o->net, observe, o);
    lc_net_trace(o->net, c->observe_packet, c->observe_user);
    o->status.host = c->host;
    o->status.phase = LC_ON_LOBBY;
    o->revision = 1;
    o->round.localPlayer = LC_PLAYERS;
    o->round.winner = -1;
    o->lobby = (fw_lobby_t){.policy = FW_LOBBY_MANUAL, .minimum_players = c->minimum};
    if (c->host) {
        fw_player_set_color(players(o), 0, 0x45a0d0);
    }
    return o;
failure:
    lc_online_close(o);
    return NULL;
}
void lc_online_close(LcOnline *o) {
    if (!o) {
        return;
    }
    lc_net_close(o->net);
    free(o->world);
    free(o);
}
void lc_online_ready(LcOnline *o, bool ready) {
    if (!o || o->status.phase != LC_ON_LOBBY) {
        return;
    }
    o->requested_ready = ready;
    o->ready_dirty = true;
}
bool lc_online_start(LcOnline *o) {
    if (!o || !o->config.host || o->status.phase != LC_ON_LOBBY) {
        return false;
    }
    o->start = true;
    return true;
}
bool lc_online_rematch(LcOnline *o) {
    if (!o || !o->config.host || o->status.phase != LC_ON_RESULTS) {
        return false;
    }
    fw_match_flow_reset(&o->flow);
    fw_lobby_reset(&o->lobby);
    fw_players_lock(lc_net_transport(o->net), players(o), false);
    o->status.phase = LC_ON_LOBBY;
    o->status.ready = o->status.loaded = 0;
    o->presentation = (PrepFlow){0};
    o->requested_ready = 0;
    o->skip_votes = 0;
    ++o->revision;
    return true;
}
void lc_online_skip(LcOnline *o) {
    if (o && o->status.phase == LC_ON_COUNTDOWN) {
        o->skip_dirty = true;
    }
}
static void requests(LcOnline *o, bool assets_ready) {
    const fw_player_t *self = fw_player_local(players(o));
    if (!self) {
        return;
    }
    // Guests need the host's current run before sending an epoch-stamped vote.
    if (o->ready_dirty && o->status.phase == LC_ON_LOBBY &&
        (o->config.host || (o->status.connected & (1u << self->slot))) &&
        (!o->requested_ready || assets_ready)) {
        if (o->config.host) {
            fw_lobby_set_ready(&o->lobby, players(o), self->id, o->requested_ready != 0);
            o->ready_dirty = false;
        } else {
            uint8_t bytes[ON_CONTROL_MAX];
            fw_net_buffer_t b = writer(bytes, ON_READY);
            fw_net_put(&b, o->status.run, 4);
            fw_net_put(&b, o->requested_ready, 1);
            if (fw_players_send_host(lc_net_transport(o->net), players(o), bytes, b.pos)) {
                o->ready_dirty = false;
            }
        }
    }
    if (o->status.phase == LC_ON_LOADING && assets_ready && o->synchronized &&
        o->loaded_sent != o->status.run) {
        if (o->config.host) {
            if (fw_match_flow_reply(
                    &o->flow, self->id,
                    (fw_match_reply_t){.map = protocol(o), .run = o->status.run, .success = true})) {
                o->loaded_sent = o->status.run;
                ++o->revision;
            }
        } else {
            uint8_t bytes[ON_CONTROL_MAX];
            fw_net_buffer_t b = writer(bytes, ON_LOADED);
            fw_net_put(&b, o->status.run, 4);
            if (fw_players_send_host(lc_net_transport(o->net), players(o), bytes, b.pos)) {
                o->loaded_sent = o->status.run;
            }
        }
    }
    if (o->skip_dirty && o->status.phase == LC_ON_COUNTDOWN) {
        if (o->config.host) {
            o->skip_votes |= 1u << self->slot;
            o->skip_dirty = false;
            ++o->revision;
        } else {
            uint8_t bytes[ON_CONTROL_MAX];
            fw_net_buffer_t b = writer(bytes, ON_SKIP);
            fw_net_put(&b, o->status.run, 4);
            if (fw_players_send_host(lc_net_transport(o->net), players(o), bytes, b.pos)) {
                o->skip_dirty = false;
            }
        }
    }
}
static void begin_round(LcOnline *o) {
    if (o->status.run >= UINT32_MAX - 1) {
        fail(o, "Round counter exhausted; reopen the room");
        return;
    }
    ++o->status.run;
    o->status.count = 0;
    for (unsigned k = 0; k < o->config.capacity; ++k) {
        const fw_player_t *p = fw_player_at(&players(o)->roster, k);
        if (!p || (p->flags & (FW_PLAYER_BOT | FW_PLAYER_RESERVED))) {
            continue;
        }
        unsigned j = o->status.count++;
        o->slots[j] = k;
        o->identities[j] = p->id;
        o->status.wins[j] = o->scores[k];
    }
    o->status.seed = o->config.seed ^ (o->status.run * 0x9e3779b9u);
    o->context = (LcPregameContext){.game_id = o->config.game->id,
                                    .authority = true,
                                    .count = o->status.count,
                                    .seed = o->status.seed,
                                    .round = o->status.run,
                                    .session = 1};
    if (o->config.game->settings) {
        o->config.game->settings(&o->context, &o->context.settings);
    }
    if (!prep_settings_valid(&o->context.settings)) {
        fail(o, "Invalid round settings");
        return;
    }
    if (!fw_match_flow_begin(&o->flow, players(o), &o->lobby, o->status.run, protocol(o),
                             15 * FW_TICK_RATE)) {
        fail(o, "Cannot freeze the ready roster");
        return;
    }
    fw_players_lock(lc_net_transport(o->net), players(o), true);
    o->status.phase = LC_ON_LOADING;
    o->status.loaded = 0;
    reset_world(o);
    ++o->revision;
}
static void sounds(LcOnline *o) {
    SoundEvent event = {.tick = o->round.tick};
    char names[sizeof o->round.sound];
    memcpy(names, o->round.sound, sizeof names);
    names[sizeof names - 1] = 0;
    for (char *id = names; id && *id;) {
        char *next = strchr(id, ',');
        if (next) {
            *next++ = 0;
        }
        for (unsigned k = 0; k < o->config.effect_count; ++k) {
            if (!strcmp(id, o->effects[k])) {
                if (event.count < ON_CUE_IDS) {
                    event.ids[event.count++] = k;
                }
                break;
            }
        }
        id = next;
    }
    if (event.count) {
        event.sequence = ++o->event_serial;
        o->events[event.sequence % ON_EVENTS] = event;
    }
}
static void flush(LcOnline *o) {
    for (unsigned k = 0; k < o->config.capacity; ++k) {
        if (fw_player_connected(players(o), k)) {
            if (o->sent[k] != o->revision) {
                uint8_t bytes[ON_CONTROL_MAX];
                fw_net_buffer_t b = writer(bytes, ON_STATUS);
                write_status(o, &b);
                if (!send_slot(o, k, b, false)) {
                    continue;
                }
                o->sent[k] = o->revision;
            }
            /* Bound work and backpressure. Short-lived cues do not block lifecycle. */
            if (o->event_serial - o->event_sent[k] >= ON_EVENTS) {
                o->event_sent[k] = o->event_serial - ON_EVENTS + 1;
            }
            unsigned budget = 4;
            while (budget-- && o->event_sent[k] < o->event_serial) {
                SoundEvent *e = &o->events[(o->event_sent[k] + 1) % ON_EVENTS];
                if (e->tick + FW_TICK_RATE / 2 < o->round.tick) {
                    ++o->event_sent[k];
                    continue;
                }
                uint8_t bytes[ON_CONTROL_MAX];
                fw_net_buffer_t b = writer(bytes, ON_CUES);
                fw_net_put(&b, o->status.run, 4);
                fw_net_put(&b, e->sequence, 4);
                fw_net_put(&b, e->tick, 4);
                fw_net_put(&b, e->count, 1);
                for (unsigned j = 0; j < e->count; ++j) {
                    fw_net_put(&b, e->ids[j], 1);
                }
                if (!send_slot(o, k, b, true)) {
                    break;
                }
                ++o->event_sent[k];
            }
        }
    }
}
static void host_tick(LcOnline *o, LcInput input) {
    if (o->status.phase == LC_ON_LOBBY) {
        fw_lobby_status_t status = fw_lobby_evaluate(&o->lobby, players(o), o->start);
        o->status.can_start = status.can_start;
        if (fw_lobby_tick(&o->lobby, players(o), o->start)) {
            begin_round(o);
        }
        o->start = false;
    } else if (o->status.phase == LC_ON_LOADING) {
        o->status.loaded = (uint32_t)o->flow.load.loaded;
        if (fw_match_flow_tick(&o->flow, players(o))) {
            LcPregameTiming timing = lc_pregame_timing(0, 0);
            if (o->config.game->cinematic.timing) {
                timing = o->config.game->cinematic.timing(&o->context);
            }
            if (!prep_timing_valid(timing)) {
                fail(o, "Invalid online presentation timing");
                return;
            }
            prep_flow_begin(&o->presentation, 1, o->status.run, timing,
                            o->status.run == 1 && o->config.game->cinematic.policy == LC_FIRST_PER_SESSION);
            o->status.phase = LC_ON_COUNTDOWN;
            ++o->revision;
        } else if (o->flow.stage == FW_MATCH_STAGE_CANCELLED) {
            fail(o, o->flow.failure == FW_MATCH_LOAD_TIMEOUT ? "A player did not finish loading"
                                                             : "A player left while loading");
        }
    } else if (o->status.phase == LC_ON_COUNTDOWN) {
        prep_roster(&o->presentation, o->context.players, o->status.count);
        for (unsigned k = 0; k < o->status.count; ++k) {
            if (o->skip_votes & (1u << o->slots[k])) {
                prep_vote(&o->presentation, 1, o->status.run, o->identities[k]);
            }
        }
        bool skipped = o->presentation.skipped;
        LcPrepPhase phase = o->presentation.phase;
        prep_skip(&o->presentation);
        prep_advance(&o->presentation, FW_TICK_DT);
        if (skipped != o->presentation.skipped || phase != o->presentation.phase) {
            ++o->revision;
        }
        if (o->presentation.phase == LC_PREP_PLAYING) {
            o->status.phase = LC_ON_PLAYING;
            ++o->revision;
        }
    } else if (o->status.phase == LC_ON_PLAYING) {
        LcRound routed = {.count = o->config.capacity};
        lc_net_inputs(o->net, &routed, input);
        for (unsigned k = 0; k < o->status.count; ++k) {
            o->round.inputs[k] = routed.inputs[o->slots[k]];
        }
        o->config.game->step(state(o), &o->round);
        sounds(o);
        ++o->round.tick;
        o->round.time = o->round.tick * FW_TICK_DT;
        if (o->round.winner != -1) {
            if (o->round.winner < -2 || o->round.winner >= (int)o->status.count) {
                fail(o, "Invalid round outcome");
                return;
            }
            fw_match_flow_finish(&o->flow);
            if (o->round.winner >= 0) {
                unsigned winner = (unsigned)o->round.winner;
                unsigned slot = o->slots[winner];
                if (o->scores[slot] < INT32_MAX) {
                    ++o->scores[slot];
                }
                o->status.wins[winner] = o->scores[slot];
            }
            o->status.phase = LC_ON_RESULTS;
            ++o->revision;
        }
    } else {
        /* Retire input resend history outside gameplay without executing it. */
        LcRound neutral = {.count = o->config.capacity};
        lc_net_inputs(o->net, &neutral, (LcInput){0});
    }
    if (o->status.run && o->status.phase != LC_ON_LOBBY) {
        /* Running clocks have a constant origin. Fieldwork's timestamp on
         * every packet, including idle ACKs, advances presentation for free. */
        if (!lc_online_clock_pack(header(o), (uint32_t)o->tick, &o->round, o->status.phase == LC_ON_PLAYING)) {
            fail(o, "Invalid round clock or outcome");
            return;
        }
        if (!lc_net_publish(o->net, o->world) && *lc_net_error(o->net)) {
            fail(o, lc_net_error(o->net));
        }
    }
    flush(o);
}
bool lc_online_tick(LcOnline *o, LcInput local, bool assets_ready) {
    if (!o) {
        return false;
    }
    if (o->status.phase == LC_ON_FAILED) {
        if (lc_net_pump(o->net, ++o->tick) && o->config.host) {
            flush(o);
        }
        return false;
    }
    o->round.sound[0] = 0;
    uint32_t previous_run = o->status.run;
    if (++o->tick >= UINT32_MAX || !lc_net_pump(o->net, o->tick)) {
        fw_net_stats_t stats = fw_net_session_stats(lc_net_transport(o->net));
        fail(o, *stats.reason ? stats.reason : "Connection ended");
        return false;
    }
    roster(o);
    /* The application's ready flag belongs to the previously observed run.
     * A newly received run must get a complete local preparation pass first. */
    if (previous_run != o->status.run) {
        assets_ready = false;
    }
    if (!o->config.host && o->status.run) {
        lc_net_receive(o->net, o->world);
        o->synchronized = lc_net_complete(o->net);
        if (o->synchronized) {
            uint64_t sample = lc_net_sample_tick(o->net);
            if (!lc_online_clock_read(header(o), sample, &o->round)) {
                fail(o, "Invalid received round clock or outcome");
                return false;
            }
            if (o->round.winner != -1 && o->config.game->network.guest_stats) {
                o->config.game->network.guest_stats(state(o), &o->round);
            }
            if (sample != o->clock_seen) {
                o->clock_seen = (uint32_t)sample;
                o->clock_received = (uint32_t)o->tick;
            }
            unsigned extra = (unsigned)o->tick - o->clock_received;
            if (extra > FW_TICK_RATE / 5) {
                extra = FW_TICK_RATE / 5;
            }
            bool running = o->status.phase == LC_ON_PLAYING && (header(o)->outcome & LC_ON_RUNNING);
            o->round.time = ((double)o->round.tick + (running ? extra : 0)) * FW_TICK_DT;
        }
        if (o->status.phase == LC_ON_PLAYING && o->synchronized) {
            lc_net_submit(o->net, local);
        }
    }
    requests(o, assets_ready);
    if (o->config.host) {
        host_tick(o, local);
    }
    if (o->config.host && o->status.phase == LC_ON_FAILED) {
        flush(o);
    }
    o->status.synchronized = o->synchronized;
    o->status.presentation = o->presentation;
    if (!o->config.host && o->status.phase == LC_ON_COUNTDOWN) {
        bool newer = o->clock_seen >= o->stamp;
        uint32_t at = newer ? o->clock_seen : o->stamp;
        uint32_t extra = (uint32_t)o->tick - (newer ? o->clock_received : o->status_received);
        if (extra > FW_TICK_RATE / 5) {
            extra = FW_TICK_RATE / 5;
        }
        prep_advance(&o->status.presentation, (at - o->stamp + extra) * FW_TICK_DT);
        prep_roster(&o->status.presentation, o->context.players, o->status.count);
        for (unsigned k = 0; k < o->status.count; ++k) {
            if (o->skip_votes & (1u << o->slots[k])) {
                prep_vote(&o->status.presentation, 1, o->status.run, o->identities[k]);
            }
        }
    }
    update_round_info(o);
    return o->status.phase != LC_ON_FAILED;
}
const LcOnlineStatus *lc_online_status(const LcOnline *o) { return o ? &o->status : NULL; }
const LcPregameContext *lc_online_context(const LcOnline *o) { return o ? &o->context : NULL; }
const LcRound *lc_online_round(const LcOnline *o) { return o ? &o->round : NULL; }
const void *lc_online_state(const LcOnline *o) { return o ? o->world + o->offset : NULL; }
fw_players_t *lc_online_players(LcOnline *o) { return o ? players(o) : NULL; }
fw_net_t *lc_online_transport(LcOnline *o) { return o ? lc_net_transport(o->net) : NULL; }
LcOnlineMetrics lc_online_metrics(const LcOnline *o) {
    LcOnlineMetrics m = o ? o->metrics : (LcOnlineMetrics){0};
    if (o) {
        m.replication = lc_net_metrics(o->net);
    }
    return m;
}
