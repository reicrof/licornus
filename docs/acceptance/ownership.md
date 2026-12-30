# Ownership after implementation

[Matrix index](../acceptance.md) · [Known gaps and limits](../pregame-gaps.md)

Minigames own content/rules/actor reservation. Licornus owns lifecycle, input admission, voting, clocks, wardrobe provisioning and scene cleanup. Fieldwork owns generic primitives and is unchanged. No new minigame-specific host branches or lifecycle framework were introduced.

| Responsibility | Owner | Clean boundary | Current assessment |
| --- | --- | --- | --- |
| Rules, ready conditions, practice scenarios, role reveals, camera choreography | Minigame | Provide plain data and instance callbacks; use LcScene/overlay/input. | No named game logic in Licornus or Fieldwork. |
| Tutorial content, setting meanings and action IDs | Minigame | Text/images/gesture semantics; round vs local values; configure result. | Host owns layout/validation/focus; F04 is host rendering. |
| Settings storage, revision, pending-round seed, selected roster | Licornus | Commit validated changes, persist local values, reconcile via game callback. | Do not put transport or persistent preferences in game globals. |
| Instance memory and lifecycle | Licornus allocates; minigame initializes/disposes its resources | Host calls begin/end once and blocks use of failed instances. | F02 fixed: failed creation blocks use; Start/configuration restart retries. No new readiness callback. |
| Session history, strict majority, countdown and phase transitions | Licornus | Game supplies policy and timing; host owns voter IDs and authoritative flow. | Fieldwork must not learn cinematic, vote, briefing or game IDs. |
| Raw input, UI admission and semantic action state | Licornus | Host captures/navigation first, then updates admitted gameplay bindings. | F01 fixed with one admitted-binding model for profile and custom maps; no rejected-primary flag. |
| Presentation/practice surface and UI layers | Licornus using Fieldwork primitives | Host computes viewport, clips content, puts shared navigation above authored art. | F03 fixed in shared composition; authored overlays remain unrestricted within their surface. |
| Authored actor cast and appearance intent | Minigame; Licornus provisions reusable visuals | Renderable actors need not be voters or live players. | G02 implemented with LcGame.actor_capacity; five actors/two participants tested. Total slots still bounded at 12. |
| Physics scene lifetime, active clock and solved-state exposure | Licornus adapter; Fieldwork solver | Game states intent; host runs/reset/publishes solver at the correct phase time. | G01 implemented with phase clock, borrowed solved context and phase cleanup; Fieldwork unchanged. D01 continuing custom simulation documented. |
| Graphics resources, worker physics, low-level audio, window/offscreen | Fieldwork | Generic rendering/solver/device APIs only. | No engine source change was required to establish the findings. |
| Cue intent and music continuity | Minigame authors; Licornus phase/bus ownership | Stop phase-owned cues at boundaries; define continuous music separately. | D03 needs explicit synchronization semantics before a full Dance port. |
| Asynchronous preflight/network state | Scope pending | Transport and host lifecycle should deliver instance-owned readiness/state changes. | D02/D05: current synchronous ready hook and one-local-human host do not supply a network/loading framework. |
