# Known GameJam preparation gaps

This records the remaining gaps after F01–F09, S01, G01/G02 and the D03/D05 audio/preparation implementation. Named contracts have regression coverage; faithful full-game ports still need content and integration validation. An intentional limit can still block a port, and an untested behavior is not automatically a bug.

See the [acceptance matrix](acceptance.md), [49-game inventory](acceptance/games.md), [43 criteria](acceptance/criteria.md), [39 transitions](acceptance/transitions.md) and [ownership boundaries](acceptance/ownership.md). GameJam source references below assume the sibling checkout `../GameJam2026`.

## Implemented since the previous gap review

D03 and D05 are implemented. The audio follow-up fixes F05–F07: coherent deadlines with atomic grouped pause, readiness-safe announcements, and active sample-version duration. F08/F09 additionally reclaim failed transient cues and consolidate practice creation when configuration and loading completion coincide, without new public API. Host regressions cover queue saturation, all three practice modes and a failed custom allocation during restart, and use controlled mixer interleavings; engine offline tests verify scheduling, rate and sample-version semantics. See [audio/preparation authoring](authoring.md#synchronized-audio) and [acceptance evidence](acceptance.md). Minigames supply plain track intent, chart/configuration work and readiness. Licornus owns preparation allocation/refresh/cancellation, validated settings, mixer handles, synchronization and phase policy. Fieldwork supplies worker decode, duration, mixer clocks, scheduled playback and seek/query in a separate engine worktree. No network transport or cutscene/task graph was added.

Preparation callbacks do bounded work or poll their own tasks; owned work must be cancelled/joined in end. Audio close joins its outstanding full-clip decode. Managed tracks use the SDK's declared WAV sound assets; legacy automatic `music.ogg` is separate. Exporting source music to a declared WAV remains porting work. Discovery/file validation retains its existing synchronous path, and most visual assets still prepare during activation; this is not a general asynchronous renderer/resource streaming framework.

## Missing capabilities and intentional limits

| Reference | Gap and concrete GameJam requirement | Current contract and ownership |
| --- | --- | --- |
| D02 / A31, A38 | Multiple humans, remote readiness/votes and original roster sizes. Of 49 registered scenes, 29 permit 20 players and Dance permits 13. | The current app has one local human plus bots and twelve total scene actor slots. One local vote therefore satisfies majority. The voting policy has multi-participant unit coverage; there is no multi-client transport integration. Actor capacity does not mean twelve players plus twelve NPCs. |
| D04 / A02, A42 | Original guide layouts: Roulette's pinned cards, Chair's columns, illustrated keycaps and grouped controls. | Ordered text/image/card blocks preserve semantic content in a scrolling layout. Exact visual parity remains shared UI work; it should not introduce game-specific layout flags. |
| Renderer boundary | Neon Rash's animated, personalized portrait panels. | One scene and declared images do not reproduce its separate portrait-camera captures exactly. Auxiliary render targets would be generic renderer functionality, exposed through Licornus only if exact parity is required. |
| Cast appearance / A25 | High Noon's authored sheriff, bandit and sharpshooter looks. | G02 provides independent actor slots and physics, not per-NPC wardrobe selection. Licornus currently assigns host wardrobe variations. Authored appearance needs a generic shared wardrobe description; games should not own engine model handles or duplicate the humanoid. |
| D01 / A19 | A custom exercise may want its whole physical scene frozen while navigating the guide. | Custom practice callbacks and cosmetic physics intentionally continue without input focus; games gate actions/scoring on active input and keep physical clocks advancing. Ordinary practice pauses. A full inactive-scene pause policy is not supplied. |

Evidence: [Dance scheduling](../../GameJam2026/Assets/MiniGames/DanceDanceRickolution/Scripts/DanceMusic.cs), [Dance readiness](../../GameJam2026/Assets/MiniGames/DanceDanceRickolution/Scripts/DanceRuntimeProvider.cs), [One Plane](../../GameJam2026/Assets/MiniGames/OnePlane/Scripts/OnePlaneRuntimeProvider.cs), [Pebble](../../GameJam2026/Assets/MiniGames/Pebble/Scripts/PebbleRuntimeProvider.cs), [Neon Rash portraits](../../GameJam2026/Assets/MiniGames/Ultimatron/Scripts/NeonRashView.Intro.cs), [High Noon cast](../../GameJam2026/Assets/MiniGames/HighNoon/Standoff/Scripts/StandoffEnhancedCast.cs). Current host paths: [audio](../src/audio.c), [preparation](../src/preparation.c), [wardrobe provisioning](../src/wardrobe.c).

## Unverified behavior and porting work

- Most Unity scenes are source mappings and contract fixtures, not complete native ports. The five current Licornus game/tool declarations were migrated; that does not establish all original gameplay, art, camera or audio content.
- Real long guides and all original artwork have not received a 49-game layout sweep. Bounded image/block support alone does not prove every authored layout fits.
- Mixer sample scheduling is tested using synthetic PCM. Physical output latency/audibility and multi-client clock synchronization are unverified. Legacy phase cues still end at boundaries; managed tracks explicitly retain natural-phase tails and stop on Skip/abort. Four managed tracks and full-clip decoding are intentional bounds; disk streaming is not supplied.
- Allocation regression injection covers selected preparation/practice/presentation failures on Linux/glibc. It is not an exhaustive allocator, I/O, shutdown or Windows failure sweep.
- No remote join/disconnect or multi-client vote integration has run because the host supplies no such transport.

Original repeating or unskippable opening conventions are deliberately replaced by the requested first-session, majority-skippable policy. Required repeated information belongs in a briefing; required gameplay setup belongs in live initialization. Bat-Chute Crazy's repeated opening and Disc Arena's originally unskippable settle do not justify exceptions to the shared policy.

## Keep the API small

The existing distinctions are justified: optional cinematics versus required briefings for Clue Classic; ordinary versus custom practice for gameplay exercises and Dance; separate full/repeat countdown markers for Clockwork and Standoff; one actor-capacity declaration for independent casts. No broad API removal is recommended by this review.

Avoid adding a general cutscene graph, per-game timing flags, fake custom practice solely to own loading, or a cinematic-world transfer mechanism. A carried-over corpse or other aftermath should be initialized consistently on full, skipped and repeated paths. Decoded audio duration is exposed as borrowed plain asset metadata; games never inspect mixer handles.

Minigames own content, rules, choreography and readiness requirements. Licornus owns allocation, cancellation, phase/input policy, settings, ballots and wardrobe provisioning. Fieldwork remains responsible for generic rendering, physics and audio primitives, without tutorial or minigame policy.

Synchronized audio and preparation/loading ownership now have shared contracts and regressions. For faithful ports, authored cast appearance is the next independent capability. Richer layouts and portrait rendering depend on the desired visual fidelity. Multiplayer and larger rosters are a separate product expansion.
