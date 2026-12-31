# Pregame design and migration

Licornus ABI 7 implements shared tutorial content, optional practice and a session-owned presentation flow. The authoring contract and examples are in [authoring.md](authoring.md#tutorials-practice-and-cinematics) and [pregame.h](../include/licornus/pregame.h).

The source audit covered all 49 entries in GameJam2026's main minigame registry. These are the requirements that influenced the API:

| Existing GameJam pattern | Licornus mechanism |
| --- | --- |
| Text-only guides; illustrated controls and tips | Manifest objective and ordered text, heading, control and image blocks. Binding tokens resolve from the current profile. |
| Pancake Derby's On Bike / On Foot groups | Ordered headings and controls in a scrolling column beside fixed practice. |
| VoidWars, Jetpack Panic and Roulette reference cards | Image/text cards with expandable descriptions; keyboard-accessible shared controls. |
| One Plane's preflight configuration and per-player control chart | Roster-aware content, twelve semantic actions with resolved per-player bindings, scoped settings, independent preparation polling/guide refresh and live initialization. |
| PegMeMaybe's starting power, pointer aim and wheel zoom | Configuration reaches live initialization; one input snapshot supplies normalized pointer position, motion and wheel to practice and live play. |
| Dance's latency/speed preferences and rhythm exercise | Persistent local calibration/speed preferences with apply-only updates, custom practice state, 2D image/text/rectangle overlays and independent preparation with asynchronous audio loading, scheduled starts and playhead feedback. |
| Frontline votes and Ultimatron spectators/modifiers | Portable F keys, brackets, contextual Tab and either-side or side-specific modifiers. |
| PachiPachi practice consumes Enter | A declared Enter binding shared by practice and live input; Start remains a separate host button. |
| Ball Race and Tank Rumble practice | Practice supplies an arbitrary scene/camera; it does not require a humanoid controller. |
| Quick Tap and ToadLight camera/hazard demonstrations | Separate presentation state, camera/scene callbacks and phase-clock audio markers. |
| Gladiator, Beer Miles and Rick's Mansion roster/audio-derived lengths | Timing callback with roster and setup context; loaded audio-duration metadata; no ten-second cap. |
| Clue Royale / Clue Classic illustrated narration | Layered image, rectangle/fade and text overlays over the game scene. |
| Clue Classic's repeated private role reveal | Required briefing every round, including after Skip and on repeat plays. |
| Clockwork Factory / Frontline Arcade countdown overlap; Standoff's protected tail | Independent full and repeat/Skip countdown markers, including overlap with optional cinematics; gameplay stays gated until presentation and countdown finish. |
| Chute / Jaywalking aftermath and essential spawn setup | Live `initialize` applies required setup independently of cinematic completion. |
| Neon Rash / Ricochet League roster presentation | Roster identities/colors, arbitrary scene composition and layered overlays. Portrait panels can use declared art or actors arranged in a single scene. |

The native games present in Licornus were migrated: Quick Tap and Dawnstone Keep use explicit first-session cinematics, while Neon Rash, Tag and the Studio Playground explicitly declare no cinematic. All five declare their practice mode and tutorial content. The Playground retains its dedicated Studio controls. The Unity games remain in GameJam2026; this change supplies the host API for their future native ports.

The host currently renders one scene, fitted into the practice area. The API does not expose arbitrary auxiliary render targets or independent simultaneous cameras. Games needing comic portrait panels can compose actors in one scene or use declared images. This is a renderer boundary, not a requirement to use the generic gameplay simulation for practice.

Session history is independent of catalog entries and profile saves. A completed/skipped intro or a started round consumes the game ID. Ordinary repeats and selector refresh preserve that history; Home and a new Party series reset it. Aborted unfinished introductions can retry. The strict-majority vote policy handles stable participant IDs and changing connected human rosters; current Licornus supplies one human plus bots, with no new multiplayer transport.

Validation includes policy unit tests, malformed manifest checks, a native custom-practice/configuration/briefing fixture, migration rule tests, offscreen tutorial/picking tests, repeat/session/reset checks, package discovery and explicit ABI 1/2/3/4/5 rejection. Presentation overlays and custom practice state are excluded from live replay history.

## Review fixes and fixtures

SDK 6 separates fresh-state initialization from simulation. Countdown draws the initialized live world, and custom practice never supplies the countdown background. Reset receives an explicit seed; practice owns a separate random stream. Both simulation paths consume input through shared host code. Surface dimensions come from the active renderer/window and update on resize.

`tests/fixtures/preparation_fixture` exercises One Plane-style randomized per-player flight actions, PachiPachi's shared Space/Enter action, Dance-style persisted local speed/calibration without practice restart, and Clockwork-style full/Skip/repeat countdown overlap. It also retains a required briefing and roster-reconciled round setting. `practice_cycle` exercises automatic practice completion/restart without consuming session randomness. `zig build test-pregame -Doptimize=ReleaseFast -Drender` runs these through host callbacks, including 4:3/ultrawide resize and a separate-process preference reload. The reference suite includes the same checks.

`src/script_input.c` adds focus acquisition/loss/resumption, idle versus active Dance exercise clocks, pointer/wheel parity, Frontline function keys, Ultimatron spectator/modifier bindings and readiness without practice. Its offscreen checks inspect the final themed UI during natural countdown overlap and after Skip, at 4:3 and ultrawide sizes in both base and Midas themes, including alignment of an overlay marker with a projected world point. `zig build test-conformance -Doptimize=ReleaseFast -Drender` runs shared character picking with both the default bindings and a custom keyboard map, including pause/resume of practice physics. Custom mouse bindings also pass through click-region filtering.

ABI 6 removes unused guide grouping, presentation seeking and the never-emitted unavailable result. Ordered headings remain the grouping tool. Readiness belongs to `LcGame`; its optional state is explicitly custom practice only. `lc_pregame_timing` defaults to sequential timing while keeping separate full and repeat/Skip markers for games that need overlap.

These are focused contract fixtures, not full native ports of those Unity games. The one-scene renderer and absence of network transport remain as documented. Synchronized audio and independent preparation now have native contract fixtures; personalized render-to-texture portraits remain out of scope.

## Ownership and final regression review

| Layer | Responsibility |
| --- | --- |
| Minigame | Rules, initial state, optional practice exercise, authored guide/configuration, action meanings, camera/scene composition and cinematic timing/content. |
| Licornus host | Tutorial layout, settings persistence, input/focus and binding validation, practice isolation, session history, majority voting, lifecycle ordering, countdown, overlay clipping and composition of solved character visuals. |
| Fieldwork engine | Window/events, rendering primitives, frame resources and worker physics. No minigame IDs, tutorial policy or skip-vote rules. |

`LcAction` now contains only the action ID, bit and physical keys. Human-readable descriptions belong to guide blocks. No compatibility adapters or new presentation callbacks were added.

`practice_physics` and `presentation_surface`, driven by `src/script_surface.c`, add regression coverage for detached branches and floor marks after redraw/resize/focus changes, changing manual-fragment prefixes, practice/live reticle parity and viewport bounds, custom-practice physics timestamps, clipping on all four sides (including atlas UVs), drag-look binding rejection on entry and configuration, accepted off/free-look mouse actions, active-map-only prompts, and sub-tick required briefing lifecycle/terminal markers. Both base and Midas are checked offscreen at 4:3 and ultrawide sizes.

The final lifecycle/input regressions cover deferred gameplay initialization for custom/no practice (Dance and One Plane preflight), rejected initial bindings preventing uninitialized practice, custom-controller recovery and camera follow from solved physics, and rejected primary clicks combined with alternative keys and rewind in both profile and game-defined maps. Optimized SDK fixtures keep their assertions enabled. These fixes stay in Licornus; they add no public callbacks or engine requirements.

The acceptance matrix distinguishes represented patterns, tested host contracts and outstanding full-port validation. The host uses no per-game branches for these contracts. It does not promise every future gameplay service: networking, multiple simultaneous cameras and more than the current twelve player slots remain separate capabilities. Games remain responsible for their custom simulation and for keeping draw callbacks free of state changes.

## Acceptance fixes: input, lifecycle and physical presentations

The [acceptance matrix](acceptance.md) records the implemented findings, full GameJam tables and regression entry points. The [known-gap description](pregame-gaps.md) separates remaining capabilities, intentional limits, unverified behavior and complexity to avoid.

The implementation resolves review findings F01–F04, S01, G01 and G02. Input uses one admitted-binding record for both profile and custom mappings, preserving correct alternative holds and rewind without a special rejected-primary flag. Failed custom-practice creation cannot receive focus or reach readiness; Start and a configuration restart can retry. Failed presentation allocation retains practice. Locked values/selected choices remain visible and host navigation is above required overlays. A repeated round with no presentation allocates no presentation state.

`LcGame.actor_capacity` reserves a bounded shared cast independently of participants. Dawnstone Keep requests five intro actors without changing the live roster. The host owns appearance provisioning, phase physics clocks, solved-state borrowing and cleanup; Fieldwork remains unaware of tutorials, cinematics and voting. The same fall/detach/recovery and camera services now work during optional cinematics and required briefings. Physics is discarded at phase boundaries and cannot enter live rewind history.

`tests/fixtures/presentation_ownership`, `src/script_ownership.c` and the controller unit tests cover five actors with two participants, cast/voter separation, controller/camera feedback, falls and branches, pause/resume, repeated redraw, required-briefing layering, natural completion, skip, abort, repeat allocation and UI-captured alternative bindings in both input maps. Offscreen runs check disabled values and briefing controls in base/Midas themes. The Linux/glibc test-only preload in `tests/fail_allocation.c` exercises initial creation, failed retry, reentry, restart and presentation allocation failure without adding allocator injection to product code.

The remaining scope decisions are unchanged: one local human with bots, twelve total actor slots, no network transport and one rendering surface. Audio uses mixed source timestamps and full-clip decoding; physical device latency and multi-client synchronization remain unverified. Custom practice continues simulation while input is inactive; full scene pause for a custom exercise remains a separate policy decision. These tests establish host contracts, not full visual/gameplay parity for all 49 Unity games.

## Independent preparation and synchronized audio (D03 / D05)

ABI 6 adds `LcGame.preparation` with begin/poll/end, validated asynchronous settings drafts and explicit guide/binding refresh. The preparation instance is independent of any exercise, remains available through live initialization/presentation, and is ended before module unload. Required audio uses Fieldwork worker decoding; readiness gates both practice and Start. The final `ready` callback remains a separate graduation check.

Four value-only scene track slots provide scheduled start, seek, playhead/duration feedback, bounded drift correction and explicit stop/continuity. The host owns mixer handles and phase policy. Fieldwork supplies generic bus clocks, scheduled stereo playback, seek/query and worker decode; it has no tutorial, voting or minigame knowledge. See [authoring](authoring.md#synchronized-audio) for the exact pause, Skip, natural completion, result and restore rules.

The native `synchronized_preparation` fixture is compiled with no/custom/ordinary practice. It covers Dance's loading barrier and song handoff, One Plane/Pebble's delivered settings and refreshed guide, and Frontline's loading independent of an exercise. Real asynchronous decode, required-resource failure/retry, allocation failure, cancellation, pause, Skip, repeat, redraw, one-shot completion, virtual fallback and checkpoint reconciliation are exercised through the host. This does not implement the original games' remote transports or establish hardware audibility/latency.
