# Transition and failure-path matrix — implementation update

[Matrix index](../acceptance.md) · [Known gaps and limits](../pregame-gaps.md)

All 34 transitions retained. Updated rows include public native-fixture, offscreen and targeted allocation-failure evidence. [host ownership regressions](../../src/script_ownership.c); [public SDK fixture](../../tests/fixtures/presentation_ownership/game.c)

| ID | Transition | Required invariant | Review outcome |
| --- | --- | --- | --- |
| T01 | Catalog → activate | Validate metadata/API/assets before calling game hooks; keep discovery data-only. | Reviewed catalog/activation; existing manifest tests. Full asset-failure matrix not rerun. |
| T02 | Activate → roster/visual/state/audio failure | Abort entry safely; no custom practice/end on an unbegun instance. | Reviewed attempt/activation cleanup. Exhaustive allocation/I/O injection not done. |
| T03 | Activate → tutorial with no practice | Build guide/bindings/settings; leave gameplay uninitialized until Start. | Existing ready_only fixture passes (A12/A16). |
| T04 | Activate → ordinary practice | Zero/initialize practice round, draw at time0, focus off. | Existing practice_cycle/host fixtures pass. |
| T05 | Activate → custom practice | Create and begin independent state before it can be focused or passed to ready. | Fixed F02: failed creation cannot acquire focus or reach ready. Initial/retry/reentry/restart failures and successful retries injected. |
| T06 | Tutorial → focus practice | Clear stale input; entering with pointer must not fire the exercise action. | Existing input integration passes; no additional failure reproduced on focus entry. |
| T07 | Focused practice → guide via Escape/unbound Tab | Release input, preserve exercise; author controls inactive animation. | Input regression passes. D01 is documented: custom simulation/physics continues without input; full scene pause is outside this change. |
| T08 | Practice → focus lost | Clear held/delta/pointer state; restore only on explicit input/focus. | Existing input integration/source review. D01 distinguishes input from simulation pause. |
| T09 | Tutorial navigation → Start by keyboard | Navigation Enter starts only when the exercise does not own it. | Pachi/Enter integration passes. |
| T10 | Tutorial configure → reject / unchanged / invalid | Keep settings, revisions, bindings and exercise unchanged. | Existing configuration fixture passes. |
| T11 | Tutorial configure → apply | Commit round/local values and binding changes; rebuild guide without restarting practice. | Configuration integration passes; F04 rendered checks preserve disabled values and selection in both themes. |
| T12 | Tutorial configure → restart | Dispose old custom instance, clear physics/cues/history, recreate with new settings. | Successful restart and failed restart/retry verified by callback assertions and external allocation failures. |
| T13 | Tutorial roster edit → reopen same pending round | End practice, update visuals and roster, reconcile setup, preserve pending seed/round ID. | Existing roster/RNG fixture passes. |
| T14 | Tutorial → invalid initial configuration | Show static fallback; no custom begin/step/draw/focus/Start. | Existing invalid setup tests pass; game-authored invalid declarations require correction. |
| T15 | Start → ready false | Keep tutorial and custom state; explain refusal, allow retry. | Readiness rejection retains state; custom allocation failure cannot invoke ready until begin succeeds. |
| T16 | Start → invalid timing / presentation allocation failure | Leave tutorial and current practice alive. | Invalid timing remains covered; injected presentation allocation failure preserves exercise. S01 eliminates unused repeat allocation. |
| T17 | First Start → optional cinematic | End practice; reset live snapshot without advancing rules; begin presentation at time0. | Lifecycle passes; G01 physics and G02 five-actor cast verified while participant count stays two and live clock stays zero. |
| T18 | Repeat Start → briefing/countdown | Skip consumed optional intro; preserve required per-round content. | Repeat preserves required briefing; repeat with no presentation allocates no presentation state. |
| T19 | Cinematic → natural completion | Final sample then end(COMPLETED), consume opening, begin next nonempty phase. | Natural completion/end callback verified; physics clears before next segment. Phase-end audible semantics remain unverified A35. |
| T20 | Cinematic → majority skip | Validate identities; end(SKIPPED), consume opening, retain briefing, recompute repeat countdown. | Policy/skip tests pass; new test skips with active NPC physics and checks clean handoff into required briefing. |
| T21 | Cinematic → insufficient / duplicate / stale vote | Remain in cinematic; no repeated callback/end. | Policy unit passes. |
| T22 | Cinematic roster membership change → threshold re-evaluation | Drop ineligible voters; evaluate against connected human participants only. | Policy unit passes; actual remote join/disconnect not implemented in this host. |
| T23 | Cinematic/briefing → pause → resume | Freeze schedule, clear input, resume same phase; controls remain visible above art. | Presentation clock and solver freeze together. Rendered Pause is above opaque briefing and pointer activation works. Music synchronization remains D03. |
| T24 | Cinematic → abort before completion | end(ABORTED), clear owned cues/state; uncompleted opening may run next attempt. | Active physical intro abort invokes end(ABORTED) once, clears scene/state and permits retry. |
| T25 | Briefing → natural completion | Never skippable by intro ballot; final sample/end before gameplay. | Short-phase fixture plus natural required briefing with physical actors pass; briefing has its own clean solver clock. |
| T26 | Countdown GO → protected presentation tail | Show countdown independently; hold gameplay until both finish. | Standoff-style unit/timing fixtures pass. |
| T27 | Countdown/presentation → live | Free presentation state; clear overlays; refresh input; begin live ticks without practice RNG leakage. | Live state/clock and input start independently; no cinematic body/branch or extra actor command leaks into gameplay. |
| T28 | Live → menu-captured pointer / alternative gameplay key | Captured press must never count toward gameplay held state. | Fixed F01: custom and profile mappings exclude host-captured presses from alternative holds and rewind restoration. |
| T29 | Live → result / rematch / next game | Practice cannot award result; subsequent same-game round in session omits optional intro. | Existing lifecycle/policy tests plus session source review; complete party/game permutation sweep not run. |
| T30 | Selector Back/reselect/refresh → same game | Dispose active state before unload; preserve consumed IDs for current session. | Ownership source reviewed; native refresh/discovery suite rerun successfully. Exhaustive selector permutations not claimed. |
| T31 | Home / new Party series → next game | Close old preparation then start fresh intro history. | Source reviewed; session reset unit/lifecycle tests pass. |
| T32 | Any visible preparation → resize / redraw | Recalculate surface; draw from current state without step/cue duplication. | Existing surface suite plus new physical-presentation redraw/resize checks pass in base/Midas. |
| T33 | Ordinary practice/live → rewind / restore | Checkpoint only eligible gameplay state and re-resolve physical input; custom practice/presentation excluded. | Existing rewind/input checks pass; captured and rejected physical presses stay excluded from restored held actions. |
| T34 | Any preparation → application shutdown | End active phase/practice once before freeing state/unloading callbacks and visuals. | Callback assertions and repeated close/leave verify teardown of exercised practice/presentation instances; full shutdown fault sweep not claimed. |
