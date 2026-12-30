# Known GameJam preparation gaps

This records the review after fixes F01–F04, S01, G01 and G02. Those findings have regression coverage; the follow-up source review established no additional host defect. It did identify capabilities still needed for faithful GameJam ports. An intentional limit can still block a port, and an untested behavior is not automatically a bug.

See the [acceptance matrix](acceptance.md), [49-game inventory](acceptance/games.md), [43 criteria](acceptance/criteria.md), [34 transitions](acceptance/transitions.md) and [ownership boundaries](acceptance/ownership.md). GameJam source references below assume the sibling checkout `../GameJam2026`.

## Missing capabilities and intentional limits

| Reference | Gap and concrete GameJam requirement | Current contract and ownership |
| --- | --- | --- |
| D03 / A34–A35 | Synchronized audio: Dance needs scheduled playback, playback-position feedback and drift correction. Narrated openings also need explicit continuity and pause behavior. | Music currently starts when the package activates and continues through pause. Effects/voices pause and stop at phase boundaries. A synchronized timeline belongs in shared audio services, with Licornus owning phase policy and games authoring cue intent. This is a blocker for faithful Dance behavior, not a regression in background music. |
| D05 / A41 | Preparation work independent of practice: Dance's loading barrier, One Plane's configuration/delivery state and Pebble's externally updated selections. | `ready` is checked on Start. Guide content rebuilds on entry and accepted configuration changes. Custom practice can do incremental work, but there is no independent preparation-task lifetime or external guide invalidation path. Cancellation, state ownership and refresh need a shared contract before those workflows are ported. |
| D02 / A31, A38 | Multiple humans, remote readiness/votes and original roster sizes. Of 49 registered scenes, 29 permit 20 players and Dance permits 13. | The current app has one local human plus bots and twelve total scene actor slots. One local vote therefore satisfies majority. The voting policy has multi-participant unit coverage; there is no multi-client transport integration. Actor capacity does not mean twelve players plus twelve NPCs. |
| D04 / A02, A42 | Original guide layouts: Roulette's pinned cards, Chair's columns, illustrated keycaps and grouped controls. | Ordered text/image/card blocks preserve semantic content in a scrolling layout. Exact visual parity remains shared UI work; it should not introduce game-specific layout flags. |
| Renderer boundary | Neon Rash's animated, personalized portrait panels. | One scene and declared images do not reproduce its separate portrait-camera captures exactly. Auxiliary render targets would be generic renderer functionality, exposed through Licornus only if exact parity is required. |
| Cast appearance / A25 | High Noon's authored sheriff, bandit and sharpshooter looks. | G02 provides independent actor slots and physics, not per-NPC wardrobe selection. Licornus currently assigns host wardrobe variations. Authored appearance needs a generic shared wardrobe description; games should not own engine model handles or duplicate the humanoid. |
| D01 / A19 | A custom exercise may want its whole physical scene frozen while navigating the guide. | Custom practice callbacks and cosmetic physics intentionally continue without input focus; games gate actions/scoring on active input and keep physical clocks advancing. Ordinary practice pauses. A full inactive-scene pause policy is not supplied. |

Evidence: [Dance scheduling](../../GameJam2026/Assets/MiniGames/DanceDanceRickolution/Scripts/DanceMusic.cs), [Dance readiness](../../GameJam2026/Assets/MiniGames/DanceDanceRickolution/Scripts/DanceRuntimeProvider.cs), [One Plane](../../GameJam2026/Assets/MiniGames/OnePlane/Scripts/OnePlaneRuntimeProvider.cs), [Pebble](../../GameJam2026/Assets/MiniGames/Pebble/Scripts/PebbleRuntimeProvider.cs), [Neon Rash portraits](../../GameJam2026/Assets/MiniGames/Ultimatron/Scripts/NeonRashView.Intro.cs), [High Noon cast](../../GameJam2026/Assets/MiniGames/HighNoon/Standoff/Scripts/StandoffEnhancedCast.cs). Current host paths: [audio](../src/audio.c), [preparation](../src/preparation.c), [wardrobe provisioning](../src/wardrobe.c).

## Unverified behavior and porting work

- Most Unity scenes are source mappings and contract fixtures, not complete native ports. The five current Licornus game/tool declarations were migrated; that does not establish all original gameplay, art, camera or audio content.
- Real long guides and all original artwork have not received a 49-game layout sweep. Bounded image/block support alone does not prove every authored layout fits.
- Audible/sample-accurate phase boundaries remain unverified. Completion delivers the terminal callback, then clears phase effects and voices. A sound emitted at that boundary is not guaranteed to finish. Define the desired tail/continuity policy before treating this as a defect or promising narration continuity.
- Allocation regression injection covers selected practice/presentation failures on Linux/glibc. It is not an exhaustive allocator, I/O, shutdown or Windows failure sweep.
- No remote join/disconnect or multi-client vote integration has run because the host supplies no such transport.

Original repeating or unskippable opening conventions are deliberately replaced by the requested first-session, majority-skippable policy. Required repeated information belongs in a briefing; required gameplay setup belongs in live initialization. Bat-Chute Crazy's repeated opening and Disc Arena's originally unskippable settle do not justify exceptions to the shared policy.

## Keep the API small

The existing distinctions are justified: optional cinematics versus required briefings for Clue Classic; ordinary versus custom practice for gameplay exercises and Dance; separate full/repeat countdown markers for Clockwork and Standoff; one actor-capacity declaration for independent casts. No broad API removal is recommended by this review.

Avoid adding a general cutscene graph, per-game timing flags, fake custom practice solely to own loading, or a cinematic-world transfer mechanism. A carried-over corpse or other aftermath should be initialized consistently on full, skipped and repeated paths. Audio clip duration can be exported as asset metadata rather than forcing runtime introspection into the pregame API.

Minigames own content, rules, choreography and readiness requirements. Licornus owns allocation, cancellation, phase/input policy, settings, ballots and wardrobe provisioning. Fieldwork remains responsible for generic rendering, physics and audio primitives, without tutorial or minigame policy.

For faithful ports, prioritize synchronized audio and preparation/loading ownership, then authored cast appearance. Richer layouts and portrait rendering depend on the desired visual fidelity. Multiplayer and larger rosters are a separate product expansion.
