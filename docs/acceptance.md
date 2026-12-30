# Pregame acceptance matrix

The GameJam source inventory contains 49 registered scenes. See [pregame design and migration](pregame.md) for the pattern mapping and [authoring](authoring.md#scene-actors-and-presentation-physics) for the contract. The full source review retains [43 acceptance criteria](acceptance/criteria.md), [34 transitions](acceptance/transitions.md), [49 registered scenes](acceptance/games.md) and [ownership boundaries](acceptance/ownership.md). The table below tracks the seven findings selected for implementation.

| Finding | Result | Regression evidence |
| --- | --- | --- |
| F01 — captured input leaks into holds | One admitted-binding record serves both custom and profile maps; UI/scene rejected presses cannot become held through alternatives or rewind. | Actual Pause mouse capture + Space alternative + restore, both maps; prior input suite also passes. |
| F02 — allocation failure reaches readiness | Failed custom creation blocks focus and ready; Start/configuration restart can retry. | External allocator injection on initial creation, repeated failure, reentry, restart and presentation creation; callback lifetime assertions. |
| F03 — briefing covers Pause | Shared Pause/countdown draws above authored briefing content. | Opaque briefing in base/Midas; order inspection and actual pointer activation. |
| F04 — disabled values disappear | Values/selection remain visible without interactive targets. | Locked 42 and selected choice checked in rendered UI, both themes. |
| S01 — unused repeat allocation | Resolve flow before allocating presentation state. | Consumed opening with no briefing enters countdown with no instance allocation. |
| G01 — missing presentation physics | Cinematic/briefing use shared solver with phase clock and scoped controller/camera feedback; boundaries clear physical state. | Falls, branches, clock, submitted poses, pause/resume, redraw/resize, natural completion, skip, abort, handoff; controller UBSan. |
| G02 — cast tied to participants | `LcGame.actor_capacity` reserves wardrobe actor slots independently; Dawnstone intro uses five. | Five models with two participants and one eligible voter; live count/scene unchanged; invalid capacity unit test. |


## Regressions and ownership

- [Native fixture](../tests/fixtures/presentation_ownership/game.c) uses only the public SDK for Toad-style independent physical actors, Clue-style required artwork, and OnePlane/Pebble-style locked settings.
- [Host cases](../src/script_ownership.c) exercise entry points and inspect submitted models, solved state and rendered UI. Both base/Midas themes run offscreen; redraw/resize, pause, completion, skip, abort and repeat paths are covered.
- [Allocation shim](../tests/fail_allocation.c) runs externally on Linux/glibc. No product allocator test hooks were added.
- [Controller tests](../tests/controller.c) check borrowed presentation physics and its scope, recovery, camera follow and unchanged live snapshot.
- [Integration runner](../tests/pregame_integration.py) packages the fixture and runs the cases; [reference](../tests/run.py), [conformance](../tests/conformance.py) and [discovery](../tests/discovery.py) cover existing games and exported packages.

Minigames own content, rules, camera choreography and cast reservation. Licornus owns validated configuration, instance allocation, input admission, phase clocks, physics/visual lifetime, countdown and majority votes. Fieldwork supplies rendering/physics/audio primitives; it has no tutorial, cinematic or minigame policy changes.

## Verification

The implementation passed a native release build, the reference suite, SDK conformance with offscreen rendering, discovery tests, extracted archive checks, and targeted controller UBSan. Pregame regression rendering passed in base and Midas themes, including a final run against the applied checkout and exported SDK. All automated rendering used offscreen mode and worker physics. The subsequent known-gap review was source-only; no additional test execution is claimed for this documentation update.

Reproduce the relevant checks with `python3 build.py --release`, `python3 tests/run.py`, `python3 tests/pregame_integration.py --render`, `python3 tests/conformance.py --render`, `python3 tests/discovery.py`, then `python3 tools/archives.py build/linux-x64-release` and `python3 tests/archives.py`. Set `FW_TEST_OFFSCREEN=1` and `SDL_AUDIO_DRIVER=dummy` for standalone runs. See [controller tests](../tests/controller.c) for the targeted sanitizer case.

## Limits retained

The [known-gap description](pregame-gaps.md) separates missing capabilities, intentional limits, unverified behavior and unnecessary complexity. It includes the narrower scope of independent cast allocation and the original portrait-rendering requirement.

Custom practice continues simulation while input is inactive; a full inactive-scene pause policy is not supplied. There are twelve total scene actor slots, one local human with bots, no network transport, no synchronized music timeline, one rendering surface and no independent asynchronous-preflight service. Exact GameJam keycap/grid layouts remain separate UI work. Passing these contract fixtures does not establish complete native ports of every Unity game.
