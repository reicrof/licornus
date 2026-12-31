# Quick Tap online

Quick Tap supports **2–20 human players**, including the playing host. Licornus
owns the lobby, readiness, synchronized introduction/countdown, input routing,
public state, sound cues, authoritative results, badges and rematches. Guests
never run the live rules. The game only declares its public fields and draws
the HUD for `round.localPlayer`.

Start the application in online mode using the commands below. This selects
Fieldwork's live-session policy before engine startup; ordinary launches keep
offline practice and rewind. `--online` opens the normal selector with **Host
online** / **Join online** buttons on an eligible game's tutorial. `--host ID`
and `--join ID` go directly to that game's lobby. Quick Tap is currently the
only game opted into complete online play; Tag's field declaration is still a
foundation for its future movement/prediction work.

## Direct TLS connection

Use matching builds and the same `--players` capacity on all participants.
The default is 20 and the default port is 42000. Give each player a distinct
name, or use their saved Customize name. All paths below may be absolute;
relative credential paths resolve from the command's working directory.

For a disposable **localhost** test certificate:

```sh
openssl req -x509 -newkey rsa:2048 -nodes -days 1 \
  -subj /CN=localhost -addext 'subjectAltName=DNS:localhost,IP:127.0.0.1' \
  -keyout key.pem -out cert.pem
```

Then run the host and a guest in separate terminals:

```sh
build/linux-x64-release/app/licornus --host quick_tap --name Host \
  --address 127.0.0.1 --port 42000 --cert cert.pem --key key.pem

build/linux-x64-release/app/licornus --join quick_tap --name Guest \
  --address 127.0.0.1 --port 42000 --roots cert.pem
```

For another computer, use a reachable host address, a server certificate whose
SAN matches that address/hostname, and the corresponding trust bundle on each
guest. Only the host needs the private key. Direct connections need a reachable
UDP port; the localhost certificate above is only for localhost.

Each guest selects **Ready**. The host selects **Start round** once everyone is
ready. All players must finish local loading and receive their initial state
before the introduction starts. A strict majority of connected humans can skip
the introduction. Press Space or click the button to play. The charge HUD belongs
to the local participant on every computer. Results, cumulative wins and
achievements come from the authority. Wins follow stable identities across
roster compaction and are supplied to later joiners. **Back to lobby** on the
host starts the rematch readiness flow.

Esc opens a local menu while the room continues. Focus loss clears local input;
it does not pause other players. Leaving the host ends the room. A temporary
network interruption uses Fieldwork's automatic resume and retains identity;
controls expire to neutral during the interruption. New players join in the
lobby. During a round, only participating identities may resume. Departed seats
stay neutral until the next round, when Licornus compacts the remaining roster.

## Fieldwork room directory

The same coordinator can use an existing compatible Fieldwork directory with
its trusted root bundle. Hosting a room uses Fieldwork's temporary host identity
and displays the assigned room code:

```sh
licornus --host quick_tap --name Host --address 0.0.0.0 \
  --directory DIRECTORY_HOST --directory-port PORT --roots directory-roots.pem

licornus --join quick_tap --name Guest --room ROOM_CODE \
  --directory DIRECTORY_HOST --directory-port PORT --roots directory-roots.pem
```

Do not supply `--cert` or `--key` in this mode. Discovery, traversal, relay
fallback and temporary credentials remain Fieldwork services. A production
directory is not deployed or bundled by this branch. Direct localhost TLS is
the tested connection path; directory/WAN deployment needs separate validation.

## Scope and traffic

Quick Tap's live input is eight application bytes, before Fieldwork resend and
transport framing. Public changes publish at up to 30 Hz, action changes submit
on the current tick, held input refreshes at 20 Hz, and neutral input/idle state
refresh at 5 Hz once acknowledged. Rendering advances the shared clock locally
between refreshes with a bounded hold during stalls. Inactive player records
are not sent, even when a two-player room has a 20-player capacity. Fieldwork
bounds each replication payload to 1,024 bytes.

Licornus stores a constant 32-bit round clock origin and a four-byte packed
outcome (20 badge bits, five winner bits including draw/unset, one running bit).
The network timestamp already present in Fieldwork packets advances the clock;
elapsed time alone does not dirty any replicated field. Frozen results retain
the exact final round tick. Licornus adds these eight bytes to an existing
shared singleton when space permits, or supplies a standalone record otherwise.
Record indices come from fixed registry slots instead of another two wire bytes
per record. Full 32-bit round epochs remain for rematches and delayed packets.
No Quick Tap declarations or game networking callbacks are needed for this.

Actual encoded replication payloads measured before/after this change on direct
loopback with the same Quick Tap fixture:

| Payload | Before | Earlier clock optimization |
| --- | ---: | ---: |
| Two-player initial state | 202 B | 169 B |
| Two-player single tap, largest update | 71 B | 57 B |
| Twenty-player single tap, largest update | 77 B | 63 B |
| Quiet play, observed packet sizes | 23 / 37 B | 23 B |
| Twenty-player initial state, largest packet | 972 B | 1,017 B |

The larger maximum at 20 players is denser packing: 18 full player records now
fit alongside the shared state, versus 16 before. The remaining two players
follow in the next publication. The complete initial record data decreases
from **1,175 to 1,106 bytes**, calculated including record metadata but excluding
packet headers and any repetitions while waiting for acknowledgement. The
clock/results contribution decreases from a separate **35-byte record to eight
bytes** within the shared record. Its separate 14-byte clock delta disappears.
These sizes include replication framing but not QUIC/UDP/IP overhead. Separate
controls, cues, inputs and repeated delivery contribute additional traffic;
this is not a claim about WAN bandwidth or every possible gameplay update.

The current Quick Tap schema also carries the button owner, reveal timing and per-player results. The two-player baseline and tap measured 165 B and 51 B. With 20 players the largest baseline and tap measured 997 B and 58 B. Quiet packets remained 23 B.

Run `zig build test-packets` to measure the current packets. It also
checks advancing clocks and delivery when a game uses fixed pools or declares
its shared group after its player group. Old and new wire versions deliberately
do not connect: rebuild both hosts. Game SDK ABI and game source stay unchanged.

Lifecycle controls use small ordered messages. Round settings omit zero values;
sound cues contain dictionary IDs, round IDs and ticks, never audio bytes.
Receivers ignore old rounds, duplicate cues and expired effects. Queue work is
bounded, and reconnect does not replay the previous round's sounds. Names stay
in Fieldwork's roster instead of gameplay snapshots. Characters currently use
a shared deterministic wardrobe; online appearance customization is future work.

Quick Tap is a button game and does not need movement prediction. Shared movement
prediction/interpolation, arbitrary game changes within a room, spectators,
party rotation, online practice, persistent replays and a dedicated-server app
mode remain future work. Supported presentation assets are installed locally.

## Offscreen checks

```sh
zig build test-network test-packets -Doptimize=ReleaseFast
zig build test-online -Doptimize=ReleaseFast
zig build test-online -Doptimize=ReleaseFast -Drender
```

The loopback suites use OpenSSL on PATH for disposable localhost certificates. The application test runs a regular rematch and a second session with a six-second network interruption. The portable codec checks also run under `zig build test-rules`.

The network suite runs 20 clients, delayed/lost/reordered traffic, a loading
barrier, majority skip, remote inputs, private-state exclusion, identical final
results, locked admission and a rematch with a compacted roster. The app test
starts actual host/guest processes and only the guest presses the button, so
both rounds must award the remote player. The reconnect variant interrupts its
path for six seconds and checks stable identity. The render variant uses only
offscreen Vulkan. Logs and optional captures stay in
`build/test-logs/multiplayer/`; tests use disposable profiles and credentials.
