# Ownership after implementation

[Matrix index](../acceptance.md) · [Known gaps and limits](../pregame-gaps.md)

Minigames own content/rules/actor reservation. Licornus owns lifecycle, input admission, voting, clocks, wardrobe provisioning and scene cleanup. Fieldwork owns generic primitives; this change adds only audio transport/decode primitives there. No game-specific product branches or task graphs were introduced.

| Responsibility | Owner | Clean boundary | Current assessment |
| --- | --- | --- | --- |
| Rules, ready conditions, practice scenarios, role reveals, camera choreography | Minigame | Provide plain data and instance callbacks; use LcScene/overlay/input. | No named game logic in Licornus or Fieldwork. |
| Tutorial content, setting meanings and action IDs | Minigame | Text/images/gesture semantics; round vs local values; configure result. | Host owns layout/validation/focus; F04 is host rendering. |
| Settings storage, revision, pending-round seed, selected roster | Licornus | Commit validated changes, persist local values, reconcile via game callback. | Do not put transport or persistent preferences in game globals. |
| Instance memory and lifecycle | Licornus allocates; minigame initializes/disposes its resources | Host calls begin/end once and blocks use of failed instances. | F02 fixed: failed creation blocks use; Start/configuration restart retries. Independent preparation has begin/poll/end; the final ready gate is unchanged. F09 consolidates completion/restart into one host creation decision after polling; no new minigame callback or engine responsibility. |
| Session history, strict majority, countdown and phase transitions | Licornus | Game supplies policy and timing; host owns voter IDs and authoritative flow. | Fieldwork must not learn cinematic, vote, briefing or game IDs. |
| Raw input, UI admission and semantic action state | Licornus | Host captures/navigation first, then updates admitted gameplay bindings. | F01 fixed with one admitted-binding model for profile and custom maps; no rejected-primary flag. |
| Presentation/practice surface and UI layers | Licornus using Fieldwork primitives | Host computes viewport, clips content, puts shared navigation above authored art. | F03 fixed in shared composition; authored overlays remain unrestricted within their surface. |
| Authored actor cast and appearance intent | Minigame; Licornus provisions reusable visuals | Renderable actors need not be voters or live players. | G02 implemented with LcGame.actor_capacity; five actors/two participants tested. Total slots still bounded at 12. |
| Physics scene lifetime, active clock and solved-state exposure | Licornus adapter; Fieldwork solver | Game states intent; host runs/reset/publishes solver at the correct phase time. | G01 implemented with phase clock, borrowed solved context and phase cleanup; Fieldwork unchanged. D01 continuing custom simulation documented. |
| Graphics resources, worker physics, low-level audio, window/offscreen | Fieldwork | Generic rendering/solver/device APIs only. | Generic bus clock, scheduled stereo playback with initial pitch, playhead, seek, atomic all-bus pause and worker decode live in a separate Fieldwork worktree. |
| Cue intent and music continuity | Minigame authors; Licornus phase/bus ownership | Plain scene commands and snapshots; host owns resource handles, drift correction and phase policy. | D03 implemented: natural continuity, Pause, Skip/abort, result and restore tested. F05–F08 keep common deadlines, cue readiness, failed-queue cleanup and clip-version reconciliation in the host; device latency remains outside the clock contract. |
| Preparation work and external state | Minigame produces results; Licornus owns instance, validation and guide refresh | Poll bounded work; cancel/join game-owned work in end. Fieldwork owns host audio decoding. | D05 implemented independently of practice. D02 network transport remains a separate product capability. |
