# GameJam networking assessment

The inventory covers all **37 canonical folders** in
`GameJam2026/Assets/MiniGames`, including nested modes, and 1,989 runtime C#
source files. The repository contains other Unity worktrees; those duplicate
copies are excluded. [The source inventory](gamejam-network-audit.json) records
the inspected revision, working-tree status, source paths, line numbers,
serialization/RPC occurrences and explicit capacity/budget declarations.
Regenerate it with:

```sh
python3 tools/network_audit.py /path/to/GameJam2026 --out docs/gamejam-network-audit.json
```

This is a source assessment, not a claim that every Unity game was run or
profiled. Network behavior is implemented by shared boards in several modes;
an asset-only directory or zero direct RPCs does not mean a game is offline.

The sibling **GameJamFieldwork** prototype was also inspected. It already has
a working 2–12-player Neon Rash tournament in `src/server.c` and `src/client.c`,
with readiness, phases, skip voting, results, resume and ordered trail updates.
That behavior informed Licornus's shared online coordinator.
Its `src/wire.h` manually packs each game's room and rider records, and its
client adds a small steering lead rather than full prediction. Preserve the
useful phase/ownership behavior while moving the handwritten packet layouts
and interpolation bookkeeping into the current shared services. The prototype
pins an older Fieldwork revision; the new adapter uses the current integrated
SDK's replication and registry APIs. No prototype or Unity source was changed.

## Findings that determine the foundation

* **Roster data is repeated across games.** Boards commonly define participant
  ID/name/color lists. Keep identity, customization, connection reservation,
  readiness, voting, spectator membership and results in the Licornus session.
  Fieldwork already provides the identity/room/lobby building blocks. Names and
  appearance change infrequently and should not accompany movement updates.
* **The existing best optimizations are local to individual games.**
  `ToadNetworkList.cs` coalesces encoded changes, chooses full/mask/run deltas,
  and advances its baseline once per flush. Jetpack and Void Wars have their
  own snapshot records and playback clocks. Move this responsibility into the
  host instead of porting a separate codec and clock with each game. Fieldwork
  already keeps per-peer acknowledged field baselines and bounded packets.
* **A list delta is not a packet budget.** Toad's delta buffer starts at 65,536
  bytes and can grow; a large join or mass change can still be large. The
  Licornus adapter uses fixed-size small records and Fieldwork's 1,024-byte
  publication budget, so a complete baseline is spread over ticks.
* **Snapshots need explicit byte budgets at 20 players.**
  `JetpackSnapshot.cs` documents 609 serialized bytes at 12 pilots. Its 49-byte
  pilot record and 21-byte header would be **1,001 bytes at 20**, before the
  outer transport headers, leaving little room for additional state. Void's object snapshot limits a packet to 32
  objects, but object-count limits also need byte budgets. Quantization,
  per-field changes and bounded scheduling belong in the host.
* **Hidden information needs explicit visibility.**
  `ClassicPrivateChannel.cs` already uses owner-directed messages rather than
  broadcast secrets. Preserve that property for clue/role games. A single
  public game-state image, compressed or otherwise, is not an acceptable
  multiplayer representation.
* **Time and events are compact.** Dance already sends chart identity, seed,
  start time and input events; it does not need streamed music or animation.
  Several games carry ability deadlines and event serials. Generalize those
  patterns: share start/deadline/seed/asset ID, then animate and play installed
  assets locally. Timed rhythm judgement needs its own timestamped-input path.
* **Map scale varies.** Small melee arenas, long races, flight and space games
  cannot all use a small-world coordinate range. Choose quantization per field
  or use sector-relative positions. Detect overflow instead of clipping it.

## Services to centralize

| Service | Reuse from Fieldwork | Licornus specialization |
| --- | --- | --- |
| Session and identity | Rooms, players, reservations, lobby, match flow | 20 total seats, shared game catalog/content check, ready/practice/intro/results lifecycle |
| Controls | Input transport, resend history, sequence acknowledgements | Compact action masks, aim profile, source-to-slot ownership, expiry and change-triggered sends; timestamped/reliable commands next |
| Public state | Typed replication, per-peer baselines/receipts and 1 KiB budget | Declarative game fields, fixed pools, range-specific quantization, owner-only groups |
| Character motion | Prediction and replica sampling primitives | Shared controller prediction/reconciliation, animation state, local-slot camera; no replicated skeletons |
| Vehicles and projectiles | Stable entity IDs, poses and relevance hooks | Reusable motion profiles, launch/impact events, bounded transient pools and owner priority |
| Round clock and presentation | Tick clocks, match flow, scheduled audio/effects | Shared phase deadlines, semantic cues, synchronized local asset playback |
| Hidden state and commands | Peer routing, reliable ordered events | Owner-only views, request IDs, round epochs, duplicate-safe purchase/vote/choice handling |
| Large changing worlds | Entity scheduling and interest filters | Tile/chunk state, changed cells, coarse/fine update tiers, per-recipient byte and freshness targets |
| Observability | Transport stats and delivery age | Per-game packet/byte budgets, backlog warnings, 20-participant soak and impairment tests |

The state/input foundation and Quick Tap's shared online round flow are
implemented in this branch. Remaining services follow the extraction order in
[multiplayer.md](multiplayer.md), with [online play instructions](online.md).
Keep win conditions,
weapon/item balance, hidden-role rules, scoring, level layout and authored
presentation in their game folders.

## Per-game extraction map

Paths below are relative to `GameJam2026/Assets/MiniGames`. Each row identifies
the network-bearing source or shared implementation and the smallest useful
state model for a future Licornus port. The full machine-readable inventory
also lists supporting partial files and existing tests' surrounding sources.

| Game / modes | Shared service and compact state | Representative source |
| --- | --- | --- |
| AttentionLesChaises | Character motion, seat ownership and changed furniture; local furniture meshes | `AttentionLesChaises/Scripts/ChairSnapshots.cs` |
| BallRace | Predicted rolling-body motion, checkpoints and finish event | `BallRace/Scripts/NetworkBall.cs` |
| BeerMiles | Character controls, bounded stamina/status and semantic splat events | `BeerMiles/Scripts/BeerMilesBoard.cs` |
| Chute: ChuteHappens, ChuteOutOfLuck, ChuteHitsTheFan, BatChuteCrazy | Flight input/motion, shared course seed, obstacle events and injury bits; cosmetic limbs locally | `Chute/Scripts/Shared/ChuteBoard.cs`, `ChuteWounds.cs` |
| ClueClassic | Owner-only evidence/choices, public movement and round phase; reliable transactions | `ClueClassic/Scripts/ClassicPrivateChannel.cs`, `ClassicState.cs` |
| ClueRoyale | Character/item pools, pickup generations, public combat, owner-only inventory | `ClueRoyale/Scripts/ClueRoundState.cs` |
| DanceDanceRickolution | Shared chart/content ID and clock; timestamped press/release, judgement/score events | `DanceDanceRickolution/Scripts/DanceBoard.cs` |
| DatingSim | Small reliable choices, phase deadlines and score changes; authored scenes local | `DatingSim/Scripts/DatingSimBoard.cs`, `DatingScore.cs` |
| DoubleDBounce | Compact platform/character motion, hearts and impact events | `DoubleDBounce/Scripts/BounceBoard.cs` |
| Frontline | Character/vehicle/projectile pools, teams/objectives and relevance scheduling | `Frontline/Scripts/FrontlineBoard.cs` |
| FrontlineArcade | Shared shooting input, motion, ammo/reload state and effect events | `FrontlineArcade/Scripts/ArcadeBoard.cs` |
| Gladiator | Melee action phases, motion, health and hit results; animation locally | `Gladiator/Scripts/GladiatorState.cs` |
| HighNoon: Standoff, Shootout | Standoff: ordered choices and reveal clock. Shootout: predicted movement, bounded aim/fire and reload/hit results | `HighNoon/Standoff/Scripts/StandoffBoard.cs`, `Shootout/Scripts/ShootoutBoard.cs` |
| HohRaiHei | Shared locomotion/combat, ability deadlines, item pools and role views | `HohRaiHei/Scripts/HohRaiHeiBoard.cs`, `HohRaiHeiState.cs` |
| KnightRaiHei | No runtime C# in this folder; reuse the HohRaiHei role/controller family when porting its assets | `HohRaiHei/Scripts/HohRaiHeiBoard.cs` |
| JetpackPanic | Quantized pilot motion and fuel, launch events, shared course seed and playout clock | `JetpackPanic/Scripts/JetpackSnapshot.cs` |
| LastSurvival | Turn/choice transactions, eligibility and owner-specific role state; small public results | `LastSurvival/Scripts/LastSurvivalNet.cs` |
| LordOfTheForest | Character motion, role/health state and semantic scenery/slam events | `LordOfTheForest/Scripts/LordOfTheForestBoard.cs` |
| MonkRaiHei | No runtime C# in this folder; shared monk role implementation belongs with the HohRaiHei family | `HohRaiHei/Scripts/MonkRaiHei.cs` |
| MushroomSiege | Placement/command transactions, team objectives and bounded troop/projectile pools | `MushroomSiege/Scripts/SiegeState.cs` |
| NerfWar | Shared character/fire controls, projectile IDs, health and ammo; local shot effects | `NerfWar/Scripts/NerfWarState.cs` |
| OnePlane | Shared aircraft motion, crew actions, flight-event IDs/seeds and deadlines | `OnePlane/Scripts/FlightNetwork.cs` |
| OutraceTheSun: Race, Arena | Vehicle prediction, quantized wide-course coordinates, checkpoints and item/projectile pools | `OutraceTheSun/Scripts/Modes/Race/OutraceTheSunBoard.Snapshots.cs`, `Shared/OutraceState.cs` |
| OutstackTheSun | Stack/body IDs, changed transforms, placement events and progress; seeded layout locally | `OutstackTheSun/Scripts/OutstackState.cs` |
| PachiPachi | Shot command, public shot/result state and score; local peg/layout content | `PachiPachi/Scripts/PachiBoard.cs` |
| ParkRiot | Character controls and environmental state/event changes | `ParkRiot/Scripts/ParkRiotBoard.cs` |
| Pebble: standard, arena | Ordered shot/lock commands, active ball motion, changed peg state and results; never resend entire peg layouts | `Pebble/Scripts/PebbleBoard.cs`, `PebbleArenaBoard.cs` |
| QuickTap | Button pulses, charges/refill deadlines and shared counters; host-owned outcome | `QuickTap/Scripts/QuickTapBoard.cs` |
| RicksMansion | Character/door/item pools, owner-only observations and hidden state, room relevance and semantic events | `RicksMansion/Scripts/ManorBoard.cs`, `ManorObservationReports.cs` |
| Roulette | Ordered card/choice transactions, owner-only hands, phase and outcome events | `Roulette/Scripts/RouletteBoard.Cards.cs`, `RouletteState.cs` |
| SpiralAscent | Uses the Toad course/controller network family; replicate obstacle state and event seeds | `SpiralAscent/Scripts/SpiralAscentDefinition.cs`, `ToadLight/Scripts/Shared/ToadLightBoard.cs` |
| SplaGoon | Movement/fire controls and changed paint cells or bounded strokes; coarse region baselines on join | `SplaGoon/Scripts/PaintBoard.cs` |
| TankRumble | Vehicle/turret input, quantized body pose, projectile pools and health | `TankRumble/Scripts/TankRumbleState.cs` |
| ToadLight: DawnstoneKeep, CinderCrossing, ClockworkFactory, Bridges | Shared character motor, injury/item state, light/phase deadlines and changed course objects | `ToadLight/Scripts/Shared/ToadRunnerList.cs`, `ToadNetworkList.cs` |
| Ultimatron: base, RicochetLeague, NeonRash/Derby | Vehicle motion, disc launch/recall, arena topology changes and shared clock; avoid growing wall/history snapshots | `Ultimatron/Scripts/NeonRashBoard.cs`, `RicochetLeagueBoard.cs` |
| VoidWars | Quantized space motion, relevance-ranked object pools, weapon deadlines and impact events | `VoidWars/Scripts/VoidWarsSnapshot.cs` |
| eXtreme: Jaywalking, Jaycrossing | Shared character controller and traffic pools, event seeds and coarse/fine relevance | `eXtreme/Scripts/Shared/eXtremeJaywalkingNetworkState.cs` |

## Acceptance targets for subsequent ports

Use one 20-player transport budget and common impairment suite for every port,
then game-specific rule and rendering checks. Record maximum payload, payload
bytes/player/second, packets/player/second, time to complete a join baseline,
age of the oldest pending change, correction magnitude and host update time.
Measure idle, ordinary play, a mass explosion/respawn and a late join separately.
Include reliable roster/command traffic and actual transport overhead in the
eventual bandwidth report; the current adapter's counter measures replication
payloads only. A small packet cap alone cannot guarantee fresh state when too
many records change at once.
