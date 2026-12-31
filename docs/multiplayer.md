# Multiplayer foundation

Licornus supports an authoritative host for up to 20 participants on Fieldwork.
Quick Tap works through the shared online lobby, loading barrier, introduction,
countdown, guest rendering, results and rematches. See [online play](online.md)
for launch commands and supported connection paths. Ordinary application
launches retain offline mode. A field declaration alone does not opt a game
into the complete online runner: Quick Tap sets `.network.playable = true`;
Tag still needs shared movement prediction and complete guest state.

## Ownership

| Layer | Responsibility |
| --- | --- |
| Fieldwork | Existing QUIC/TLS transport, connection lifecycle, room routing, roster, input resend history, per-peer delta baselines, receipts, bounded replication packets and backpressure |
| Licornus | 20 total seats, readiness/loading, roster lock and dense round slots, phases/skip/results/rematches, per-slot inputs, packing/pacing, epoch checks, field declarations, quantization, owner-only records, sound IDs and traffic metrics |
| Game | Authoritative rules, bot decisions, choice of public fields and quantization ranges; local rendering from those fields |

Games still include only `<licornus/game.h>`. They do not send messages, write
serializers, handle ACKs or maintain per-peer snapshots. `LcScene`, native game
state, replay frames, bone poses, geometry, asset bytes and strings never pass
through this adapter. Static content stays in the installed package. State that
has not been explicitly declared cannot be transmitted by it.

Use a playing authority with **19 remote seats**, or a dedicated authority with
**20 remote seats**. Fieldwork's `capacity` counts remote connections;
Licornus's capacity counts all participants. This distinction matters. Quick Tap
now permits 20; other game manifests retain their authored 12-player limits.
The online app currently uses a playing authority. A dedicated-server app mode
is separate future work, although the lower adapter supports that role.

The cap is **20 total participants**, including a playing host. The underlying
Fieldwork SDK may support more connections; Licornus rejects capacities above 20.

ABI **7** changes the player arrays and round layout. Rebuild all game packages;
the loader rejects ABI 1–6. Rebuild the host and packages from the earlier
32-slot draft of ABI 7 too. Runtime service version 1 remains unchanged.

## State declarations

See [Quick Tap](../games/quick_tap/game.c) and [Tag](../games/tag/game.c).
Quick Tap publishes shared counters and each participant's charges and tap
history; its bot thinking and private RNG never leave the authority. Tag
quantizes its small arena coordinates and publishes animation deadlines rather
than rebuilt actor scenes. Its complete locomotion/prediction state is not yet
replicated, so these records are for guest rendering, not guest simulation.

```c
static const LcNetField fields[] = {
    LC_NET_QUANTIZED(Pawn, x, -512, 512),
    LC_NET_QUANTIZED(Pawn, z, -512, 512),
    LC_NET_FIELD(Pawn, health, U8),
    LC_NET_FIELD(Pawn, ability_until, F32)
};
static const LcNetGroup groups[] = {
    {.offset = offsetof(State, pawns), .stride = sizeof(Pawn),
     .per_player = true, .fields = fields,
     .field_count = sizeof fields / sizeof *fields}
};
/* In LC_GAME: */
.network = {.revision = 1, .actions = ACTION | LEFT | RIGHT,
            .aim = true, .groups = groups, .group_count = 1}
```

Ordinary scalar fields are lossless. `Q16` encodes a float using two bytes and
an explicit game range, with maximum error `(high-low)/131070`. This avoids
depending on Fieldwork's compact-pose small-world range: racing and flight
games can choose kilometres with a suitable precision. Non-finite and
out-of-range source values reject the whole staging pass. No silent clipping.
Field macros check the member's native type at compile time. Setup validates
field bounds, overlaps, group bounds and fixed limits before attaching.

Each projected group becomes one Fieldwork replication kind. Each pool entry becomes
one small record. Limits are 16 groups, 22 declared fields per record and 512
records per session. Fixed pools keep work bounded. Split large inventories or
worlds into records rather than widening a single message. Empty/private fields
and padding are not copied. Fields are independently delta-compressed by
Fieldwork after quantization, so sub-quantum motion does not dirty a field.
Each full record retains a 32-bit round epoch. Its pool index is derived from
the fixed Fieldwork registry slot and group boundaries, saving two bytes per
record without adding game code. The adapter checks the registry ordering at
setup and only exposes packet timestamps from accepted records in this epoch.

Use a separate `.per_player = true, .owner_only = true` group for secrets.
The transport peer is resolved through Fieldwork's roster; a client cannot
select another owner's record. Already disclosed information cannot be made
secret again. This adapter uses fixed pools and one schema for its lifetime.
Close it before changing games or schemas. The shared round coordinator owns
roster locking, dense per-round slot mapping, client resets and epoch transitions.
Dynamic entity generations remain future work. Inactive per-player records are
invisible and do not block baseline completion, so a 20-seat room only sends
records for its actual round.

## Inputs and latency

Rules consume `lc_player_input(round, slot)` and use
`lc_player_bot(round, slot)` for bot choices. The five existing games use this
path. Offline callers retain the original slot-zero input behavior. Online
humans, including disconnected reservations, never silently become bots.

The wire contains a nonzero 32-bit epoch, an active flag and densely packed
held/pressed/released masks. Optional yaw and pitch use two bytes each. A
button-only game takes **8 bytes**, seven actions with aim take **12 bytes**,
and all 32 actions with aim take **21 bytes**. These are application input
bytes, excluding Fieldwork resend framing, QUIC, UDP and IP.

Input changes and pulses submit on the current simulation tick. Identical
held input refreshes at 20 Hz; unchanged neutral input refreshes at 5 Hz. A 100 ms
gap neutralizes held input. Lifecycle loss clears it immediately. Sequences
remain monotonic across resumes, edges are consumed once and different samples
within a tick coalesce. At most one pulse per action per authority tick is
represented; purchases, rhythm judgements and ordered choices need the planned
reliable transaction API. Pointer coordinates and deltas are not supported by
this first wire profile. Both endpoints must use the same revision and schema.

Changed state publishes at up to 30 Hz for Fieldwork's 60 Hz simulation.
Once changes are acknowledged, an idle world drops to a 5 Hz heartbeat.
Pending changes, new participants and newly consumed input acknowledgements
keep delivery active; action edges are never held for the idle heartbeat. Fieldwork limits
each peer publication to **1,024 application bytes** and spreads an initial
baseline over ticks. Unchanged ordinary records are omitted; each peer's
focused record carries input progress even at rest. There is no burst of full
world snapshots for a joining player. Check `lc_net_metrics` for largest
packet, bytes, publications, input sends and rejected values. Use Fieldwork
telemetry for actual transport bytes, RTT, queue depth and delivery age.

Lower latency and fewer packets conflict at some points. Do not reduce input
or state cadence by delaying action edges. The next latency work is shared
local character prediction/reconciliation, a render clock and interpolation,
with deadlines and resimulation-safe effects. Fieldwork already supplies
prediction for typed inputs; this compact raw-input profile is not connected
to that service yet. No Internet latency or 20-player rendering/frame-time
claim follows from the loopback transport tests.

## Host integration

The application uses [online.c](../src/online.c) and
[online_app.c](../src/online_app.c). The reusable coordinator wraps each game's
declarations with a compact host-owned clock/result projection. When a public
singleton has room, those fields share
its envelope; otherwise they use a separate record. It uses Fieldwork's
lobby and match-flow APIs for readiness and the loading barrier, freezes stable
identities for each run, maps them to consecutive game slots, and rotates epochs
for rematches. Only the authority calls live `initialize`/`step`; guests render
declared state. The existing presentation callbacks run locally on a shared
phase clock. Cumulative wins follow stable identities across slot compaction
and are included for later joiners. Baseline completion and local assets must
both be ready before a guest acknowledges loading. Compatibility includes the package version, schema,
rules revision, effect dictionary, capacity and coordinator wire version.

Reliable control messages carry phase/readiness/roster mapping changes, sparse
settings and errors. Existing `lc_sound` calls become compact effect IDs with
round/tick/sequence stamps. Queues and per-tick send work are bounded; stale
effects expire and do not replay on resume. The eight-byte clock/result projection
stores a fixed round origin and packed outcome; Fieldwork's existing packet tick
advances the clock, including on 5 Hz idle refreshes. No separate clock delta is
needed. Frozen results keep the exact final tick. Guests advance presentation
for at most one heartbeat; authoritative inputs/results are never predicted. The app's
local menu continues pumping and simulating the room, and online rewind is off.
See [packet measurements](online.md#scope-and-traffic) for the before/after sizes.
Adapter wire revision 2 and coordinator wire revision 3 reject older hosts;
the game SDK ABI and game declarations are unchanged by this optimization.

For a lower-level adapter integration:

[src/network.h](../src/network.h) is host-private. Start a live Fieldwork host
with `live_session = true`, worker physics and local rewind/checkpoints off.
Create the Fieldwork listener/client using `lc_net_protocol(game, capacity)`.
Attach before pumping; a successful attach transfers transport ownership.
Keep the package and declarations alive until `lc_net_close`.

On authority ticks: pump, consume per-slot inputs, run the game's rules, then
publish after worker physics completes. On guests: pump, apply received fields
into separate state, submit local input and render. Guests must not call the
authoritative `step`. Keep ticks increasing. Publication staging is atomic;
failed validation leaves previous records intact. A false send is observable
backpressure, not permission to run the tick twice. The shared online coordinator
supplies the round clock, seed, settings, outcomes and effect events for the app.

The SDK must be built consistently with networking enabled. A stale directory
containing an offline core alongside old network libraries is rejected by the
builder's `FW_HAS_NETWORK` check. Build into a new output directory; all
libraries and shaders must come from that SDK.

## Validation and remaining work

```sh
zig build test-network test-packets -Doptimize=ReleaseFast
zig build test-online -Doptimize=ReleaseFast
zig build test-online -Doptimize=ReleaseFast -Drender
```

The loopback suites use OpenSSL on PATH for disposable localhost certificates. The application test runs a regular rematch and a second session with a six-second network interruption. The portable codec checks also run under `zig build test-rules`.

The network runner uses disposable localhost endpoints and test certificates,
one authority plus 19 guests, and a proxy that delays both directions by 8 ms,
drops every eleventh datagram after startup and delays every seventh by another
25 ms. It checks bounded joins, all public records, owner-only
secrets, changed-state convergence, idle budgets, remote action ownership,
held-input expiry and clean teardown. Codec tests cover slot 19, all 32 action
bits, invalid epochs and sizes, quantization bounds and private-field
preservation. Real game rule tests exercise a human in slot 19. All runs stay
offscreen.

Next milestones, in dependency order:

1. Add shared character prediction, correction smoothing and remote interpolation,
   then finish Tag with complete locomotion state. Quick Tap's shared online flow
   now supplies the lobby, local-slot HUD, outcome, cues, resume and rematches.
2. Extend the shared room to game changes/party rotation, online practice,
   spectator admission, appearance invitations and a dedicated-server app mode.
3. Shared reliable commands with epoch/request IDs and duplicate protection;
   owner-only role/inventory replies. Add timestamped rhythm inputs separately
   from coalesced action masks.
4. Dynamic projectile/item pools with generations, relevance and fairness
   budgets; static seed/content baselines, topology deltas and semantic events.
   Keep cosmetic particles, ragdolls and bone transforms local by default.
5. Validate 20 rendered clients, room routing and slot reuse across
   game changes, all three desktop platforms, shaped bandwidth, sustained loss,
   RTT/jitter, convergence age and host CPU. Other shipped games still need their
   own presentation/rule validation before raising authored player limits.

The [GameJam assessment](gamejam-networking.md) maps these services to every
canonical game folder and its shared modes.

### Quick Tap online Linux result (2026-12-30)

The shared coordinator completed two rounds with 20 participants, then 19 after
a departure. Loading waits for both declared-state baselines and local resources;
a new identity cannot enter a locked round. Remote inputs, local charge HUDs,
majority skip, effect cues, final public fields/results and fresh rematch epochs
converged under delay, loss and reordering. Presentation initialization uses the
same public seed on both sides, independently of the authority's evolving RNG.

| Measurement | Observed maximum |
| --- | --- |
| 20-participant Quick Tap replication payload | 1,017 bytes |
| Two actual players in a 20-seat room | 169 bytes |
| Lifecycle control with standings, 20 participants | 253 bytes |
| Lifecycle control with standings, two participants | 91 bytes |
| Quick Tap input | 8 bytes |

These figures exclude Fieldwork's roster, resend and transport framing.
Replication retains the 1,024-byte cap. Control messages have a 512-byte bound,
including failure reasons and nonzero settings; ordinary Quick Tap controls are
smaller. Unused seats are not sent. Fieldwork packet timestamps advance the
shared clock, with 5 Hz idle refreshes and bounded local presentation advance.
The optimized initial packet holds 18 player records instead of 16; total
baseline record bytes decrease from 1,175 to 1,106. See the
[before/after measurements](online.md#scope-and-traffic) for the detailed comparison.

Actual host and guest app processes completed matching results and a rematch;
only the guest pressed the button, and it won both rounds. Separate offscreen
Vulkan and six-second interruption/resume runs passed. Resume retained the
player's stable ID. The 20-player coordinator/adapter also passed targeted
ASan/UBSan checks against the existing SDK (`detect_leaks=0` for tracing).
The reference, discovery/packaging and ABI conformance suites passed.
Logs are `online-*.log` and `compact-*.log` under
`build/test-logs/multiplayer/`. Directory/WAN routing, 20 rendered clients and
Windows/macOS remain unverified.

### Earlier 20-player adapter result (2026-12-30)

The revised cap is enforced by the SDK, adapter and manifest validation. Tests
accept 20 participants and reject 21; protocol checks also reject the old
32-player capacity. Quick Tap and Tag rule tests exercise the highest slot, 19.
The native loopback run used one playing authority and 19 guests at approximately
60 Hz with the same networking-enabled Fieldwork SDK described below.

| Measurement | Result |
| --- | --- |
| Participants | 1 playing authority + 19 guests |
| Largest observed replication payload | 943 bytes; enforced maximum 1,024 |
| Quiet replication, 19 recipients / 60 ticks | 2,185 bytes total |
| Neutral input submissions / 60 ticks | 5 |
| Impaired-path datagrams dropped / delayed for reordering | 12 / 17 |

These are application payload measurements; transport headers and reliable
roster traffic are excluded. Bounded joins, private delivery, input ownership,
expiry, departure and seat reuse passed. The release build, reference suite,
discovery/packaging suite, ABI conformance suite and targeted codec ASan/UBSan
checks passed with the 20-player cap. Logs are the `*-20.log` files under
`build/test-logs/multiplayer/` in this worktree. Dedicated-server capacity is
supported by the adapter but this live run used a playing host. Windows/macOS,
WAN latency and actual 20-player graphics performance remain untested.

### Historical 32-player Linux result (2026-12-30)

Built the networking-enabled SDK from `Fieldwork-licornus-consolidated` at
`830acb9`, without source changes, into this worktree's `build/fw-network-linux`.
The original 32-player native network run at approximately 60 Hz passed with these payload
measurements (transport headers and reliable roster traffic are excluded):

| Measurement | Result |
| --- | --- |
| Participants | 1 playing authority + 31 guests |
| Largest observed replication payload | 987 bytes; enforced maximum 1,024 |
| Quiet replication, 31 recipients / 60 ticks | 3,565 bytes total, versus 21,390 before idle suppression |
| Neutral input submissions / 60 ticks | 5, versus 20 before idle suppression |
| Impaired-path datagrams dropped / delayed for reordering | 12 / 18 |

The release build, reference suite, discovery/packaging suite, ABI conformance
suite and targeted codec ASan/UBSan checks passed. ABI conformance specifically
rejected binaries and manifests for versions 1–6 and restored a working ABI 7
package. Departure/rejoin verified neutral controls, a new player identity and
a reset private baseline. Input acknowledgements were checked to follow input
consumption. Logs are kept under `build/test-logs/multiplayer/32-player-baseline/` in this worktree.
Windows/macOS, WAN latency, automatic temporary-disconnect resume and actual
32-player graphics performance remain untested.
