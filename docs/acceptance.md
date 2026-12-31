# Pregame acceptance matrix

The GameJam source inventory contains 49 registered scenes. See [pregame design and migration](pregame.md) for the pattern mapping and [authoring](authoring.md#scene-actors-and-presentation-physics) for the contract. The full source review retains [43 acceptance criteria](acceptance/criteria.md), [39 transitions](acceptance/transitions.md), [49 registered scenes](acceptance/games.md) and [ownership boundaries](acceptance/ownership.md). The table below tracks the original findings and the subsequent audio/preparation capabilities.

| Finding | Result | Regression evidence |
| --- | --- | --- |
| F01 — captured input leaks into holds | One admitted-binding record serves both custom and profile maps; UI/scene rejected presses cannot become held through alternatives or rewind. | Actual Pause mouse capture + Space alternative + restore, both maps; prior input suite also passes. |
| F02 — allocation failure reaches readiness | Failed custom creation blocks focus and ready; Start/configuration restart can retry. | External allocator injection on initial creation, repeated failure, reentry, restart and presentation creation; callback lifetime assertions. |
| F03 — briefing covers Pause | Shared Pause/countdown draws above authored briefing content. | Opaque briefing in base/Midas; order inspection and actual pointer activation. |
| F04 — disabled values disappear | Values/selection remain visible without interactive targets. | Locked 42 and selected choice checked in rendered UI, both themes. |
| F05 — equal starts acquire different mixer deadlines | One mixer-clock snapshot per reconciliation; all local buses pause atomically; initial rate is published with the scheduled voice. | Host tests force callbacks between clock/read/play calls. Offline mixer tests verify equal onset samples, pause/resume and fractional late catch-up at half rate. |
| F06 — pending announcement interrupts speech | Resolve readiness at playback time, including delayed cues. Pending/failed replacements leave the active voice intact. | Immediate/delayed pending and failed assets, plus an asset becoming ready before its cue, exercise the real host adapter. |
| F07 — reload changes an active track's duration | Active voices use their sample version's duration; completed voices retain their terminal duration. New playback uses the current clip. | Host one-shot/completion/loop regressions and engine sample-version swaps cover shorter replacements and subsequent playback. |
| F08 — failed optional cues exhaust the delay queue | Reject known failures and reclaim queued failures before admission and on ticks; preserve pending loads and valid deadlines. | Full 16-entry queue, failure published between tick and submission, required announcement admission, and mixed valid/failed cue ordering in the real host adapter. |
| F09 — loading completion and restart create practice twice | Decide practice creation once after preparation polling, including failure recovery. Remove the duplicate started assignment. | No/custom/ordinary practice: pending→ready, failed→ready, ready→ready, still pending and unchanged actions; external allocation failure verifies one attempt and balanced callbacks. |
| S01 — unused repeat allocation | Resolve flow before allocating presentation state. | Consumed opening with no briefing enters countdown with no instance allocation. |
| G01 — missing presentation physics | Cinematic/briefing use shared solver with phase clock and scoped controller/camera feedback; boundaries clear physical state. | Falls, branches, clock, submitted poses, pause/resume, redraw/resize, natural completion, skip, abort, handoff; controller UBSan. |
| G02 — cast tied to participants | `LcGame.actor_capacity` reserves wardrobe actor slots independently; Dawnstone intro uses five. | Five models with two participants and one eligible voter; live count/scene unchanged; invalid capacity unit test. |
| D03 — synchronized audio | Four managed tracks with source playheads, scheduling, seek/drift correction and explicit phase continuity. | Engine sample/mixer and async-decode tests; native host pause, natural handoff, Skip, repeat, redraw, one-shot completion, result and restore. |
| D05 — independent preparation/loading | Optional begin/poll/end instance, validated drafts, guide refresh, readiness and retries independent of practice. | No/custom/ordinary practice native variants, real required-audio failure/recovery, allocation injection and cancellation before unload. |

## Regressions and ownership

- [Host audio adapter regressions](../tests/audio.c) compile the real `src/audio.c` against controlled mixer doubles. They cover F05–F08, unchanged PLAY without mixer writes, and required/optional readiness. Engine offline tests independently verify the primitives; doubles are not evidence of hardware timing.
- [Audio/preparation fixture](../tests/fixtures/synchronized_preparation/game.c) and [host cases](../src/script_preparation_audio.c) cover Dance, One Plane, Pebble and Frontline contracts with silent generated PCM. F09 counts practice resets and begin/end lifetimes when configuration completes or retries preparation, including a failed allocation on the same action.
- [Native fixture](../tests/fixtures/presentation_ownership/game.c) uses only the public SDK for Toad-style independent physical actors, Clue-style required artwork, and OnePlane/Pebble-style locked settings.
- [Host cases](../src/script_ownership.c) exercise entry points and inspect submitted models, solved state and rendered UI. Both base/Midas themes run offscreen; redraw/resize, pause, completion, skip, abort and repeat paths are covered.
- [Allocation shim](../tests/fail_allocation.c) runs externally on Linux/glibc. No product allocator test hooks were added.
- [Controller tests](../tests/controller.c) check borrowed presentation physics and its scope, recovery, camera follow and unchanged live snapshot.
- [Integration runner](../tests/pregame.zig) packages the fixture and runs the cases; [reference](../tests/runner.zig), [conformance](../tests/conformance.zig) and [discovery](../tests/discovery.zig) cover existing games and exported packages.

Minigames own content, rules, camera choreography and cast reservation. Licornus owns validated configuration, instance allocation, input admission, phase clocks, physics/visual lifetime, countdown and majority votes. Fieldwork supplies rendering/physics/audio primitives, including the new mixer transport and worker decode; it has no tutorial, cinematic or minigame policy.

## Verification

The implementation passed a native release build, the reference suite, SDK conformance with offscreen rendering, discovery tests, extracted archive checks, and targeted controller UBSan. Pregame regression rendering passed in base and Midas themes, including a final run against the applied checkout and exported SDK. All automated rendering used offscreen mode and worker physics. The D03/D05 update additionally runs mixer sample/async-load regressions and focused ASan/UBSan/LSan through the engine quiet runner. The F05–F07 follow-up adds deterministic adapter regressions and paired-voice mixer checks, reruns the native/offscreen preparation paths, and retains the same ownership boundaries. The F08/F09 follow-up reruns the native build, reference suite, offscreen preparation paths in both themes and archive checks, with targeted host UBSan. Fieldwork and the public SDK contract are unchanged by these two fixes. Hardware output latency and remote synchronization are not covered.

Reproduce the relevant checks with `zig build -Doptimize=ReleaseFast`, `zig build test -Doptimize=ReleaseFast`, `zig build test-pregame -Doptimize=ReleaseFast -Drender`, `zig build test-conformance -Doptimize=ReleaseFast -Drender`, `zig build test-discovery -Drender`, then `zig build package` and `zig build test-archives`. Set `FW_TEST_OFFSCREEN=1` and `SDL_AUDIO_DRIVER=dummy` for standalone runs. See [controller tests](../tests/controller.c) for the targeted sanitizer case.

## Limits retained

The [known-gap description](pregame-gaps.md) separates missing capabilities, intentional limits, unverified behavior and unnecessary complexity. It includes the narrower scope of independent cast allocation and the original portrait-rendering requirement.

Custom practice continues simulation while input is inactive; a full inactive-scene pause policy is not supplied. There are twelve total scene actor slots, one local human with bots, no network transport and one rendering surface. Synchronized audio uses mixed source timestamps and four managed slots; full-clip decoding and bounded preparation polling are intentional contracts. Exact GameJam keycap/grid layouts remain separate UI work. Passing these contract fixtures does not establish complete native ports of every Unity game.

## Fieldwork review follow-up

| Item | Engine contract and regression |
| --- | --- |
| E01: disabling active rewind | Uses normal release before clearing history; the recorded branch, callback and retained track agree after playback (`test-rewind-policy`). |
| E02: disabled rewind input | Paused menus receive both events and held-action state; the rewind binding is not captured (`test-rewind-policy`). |
| E03: HDR relief normals | UI samples raw RGBA independently of world sprite sRGB; GPU readbacks agree with SDR (`test-ui-render`). |
| E04: scaled UI lighting | Relief dimensions and light offsets use the same logical canvas units; GPU readbacks agree at 1x/3x (`test-ui-render`). |
| S02: audio options | Named schedule fields, default unit pitch and explicit zero gain; exact mixer timing, late catch-up and seeks retained (`test-spatial`, Licornus audio adapter tests). |
| S03: transactional pose capture | Optional initial target captured atomically with source/velocity; invalid targets preserve all destination bytes (`test-ragdoll`, Licornus recovery checks). |

The consolidated source is Fieldwork main commit `830acb937053913d60389735e8f1d344e90c8971`, retained locally at `../Fieldwork-licornus-consolidated` on `feature/licornus-engine-consolidated`. The engine owns these generic primitives and their resource lifetimes. Licornus retains phase, track, UI composition and recovery policy; minigame contracts remain unchanged.

Validation for this follow-up passed: 25 focused Fieldwork targets; four additional match/recording/UI/core targets; five targeted ASan/UBSan/LSan targets; standalone native SDK packaging; Licornus release build, reference suite, pregame rendering in both themes, SDK conformance with rendering, discovery, extracted archives, audio-adapter UBSan and published recovery through rewind. All rendering was offscreen with worker physics. Each of the four defects was temporarily reintroduced in isolation and its new regression failed; the fixes were restored before final validation.

The initial sanitizer run completed its assertions but reported shutdown leaks in system graphics libraries. Restricting Vulkan to `/usr/share/vulkan/icd.d/lvp_icd.json` passed all five targets with leak detection enabled and no suppressions. Ordinary GPU regressions passed on NVIDIA. The Windows SDK was not rebuilt. Logs and exact source fingerprints are retained in `build/test-logs/engine-consolidation/verification.json`; the complete engine handoff is in `build/fieldwork-baseline/consolidated.patch` with `consolidated.json`.

Pre-merge native CI passed after moving async decode request storage to Fieldwork’s platform allocator. The allocation audit and audio regressions cover rejected paths, repeated status polling, busy requests and shutdown while pending. Targeted audio sanitizers, the native SDK, Licornus release/reference/pregame checks and release archives were rebuilt and revalidated. The pre-merge logs are in `../Fieldwork-licornus-consolidated/build/test-logs/publish-allocation-fix/`.
