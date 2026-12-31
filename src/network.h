#pragma once
#include "network_codec.h"
#include <fieldwork/network.h>

typedef struct LcNetSession LcNetSession;
typedef struct {
    uint64_t publications, packets, bytes, rejected_inputs, rejected_states, sent_inputs;
    size_t largest_packet;
} LcNetMetrics;

/* Host-only adapter. Open a Fieldwork transport using lc_net_protocol and a
 * capacity of 19 remote seats for a playing host (20 for a dedicated host).
 * Attach before the first pump. On success the adapter owns the transport;
 * on failure the caller must disconnect it. Game declarations remain loaded.
 * No game code is called by this layer, including on guests. */
LcNetSession *lc_net_attach(fw_net_t *transport, const LcGame *game,
                            fw_players_role_t role, unsigned capacity, uint32_t epoch);
void lc_net_close(LcNetSession *session);
fw_players_t *lc_net_players(LcNetSession *session);
fw_net_t *lc_net_transport(LcNetSession *session);
LcNetMetrics lc_net_metrics(const LcNetSession *session);
/* Latest applied Fieldwork packet tick in this epoch, including idle ACKs. */
uint64_t lc_net_sample_tick(const LcNetSession *session);
const char *lc_net_error(const LcNetSession *session);
/* Pump once per increasing simulation tick, on the main thread. */
bool lc_net_pump(LcNetSession *session, uint64_t tick);
/* Read each authority tick once. Pulses coalesce within a tick and then clear.
 * Unchanged movement expires after 100 ms; disconnected humans stay neutral. */
bool lc_net_inputs(LcNetSession *session, LcRound *round, LcInput local);
/* Guests: changes/pulses send immediately. Held input refreshes in 50 ms;
 * unchanged neutral input refreshes in 200 ms.
 * False reports transport backpressure or invalid input; never retry a tick. */
bool lc_net_submit(LcNetSession *session, LcInput input);
/* Authority: declarative records only; 30 Hz at a 60 Hz simulation. The
 * Fieldwork 1024-byte per-peer budget bounds joins and steady-state deltas.
 * A failed staging pass leaves the previous publication intact. */
bool lc_net_publish(LcNetSession *session, const void *state);
/* Guests: apply only declared fields. Private/local fields are untouched.
 * Returns the number of records copied. Call after pump into persistent state. */
unsigned lc_net_receive(LcNetSession *session, void *state);
/* Shared room coordinator hooks. Game code never sees transport messages. */
typedef void (*LcNetObserver)(void *, const fw_net_message_t *, int slot);
void lc_net_observe(LcNetSession *, LcNetObserver, void *);
/* Optional host diagnostics, before QUIC framing. Borrowed bytes; observe only. */
typedef void (*LcNetPacketObserver)(void *, const uint8_t *, size_t);
void lc_net_trace(LcNetSession *, LcNetPacketObserver, void *);
void lc_net_epoch(LcNetSession *, uint32_t epoch);
bool lc_net_complete(const LcNetSession *);
/* Simulation indices can be dense even after lobby seats have been released. */
void lc_net_slots(LcNetSession *, const uint8_t *slots, unsigned count);
