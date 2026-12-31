# Fieldwork integration

## Reproducing this build

Use Fieldwork main at `98a18dc` with just the scrolling and surface overlay changes from `licornus/playtest-scroll` at `8133c0e`. Main supplies the F11 snapshot writer, synchronized audio and pose capture APIs. The playtest branch supplies scroll clipping and overlays for displaced surfaces. The combined SDK uses engine plugin ABI 87 and Licornus ABI 6.

To prepare a separate worktree, run the following in a Bash shell from a Fieldwork clone with both commits. The filter selects only the scrolling and surface hunks where both revisions changed the same file.

```bash
set -eo pipefail
base=98a18dc5f93d2a58b285937aebb50c96de8bd4a9
ports=8133c0e9560b284e55622ef466f796829c2c0a03
git worktree add --detach ../fieldwork-ports-main "$base"
cd ../fieldwork-ports-main
git diff --no-color --no-ext-diff "$base" "$ports" -- \
  shaders/{layer.frag,material.glsl,overlays.glsl,ui.vert,wet_layer.frag} \
  src/fieldwork/{ui.h,ui/ui_widgets.c,surface_layer.h} \
  src/fieldwork/rendering/{renderer_layers.c,renderer_shadow.c} \
  docs/surface-layers.md test/tests/{rigid,ui_widgets}.c | git apply
# Keep the current F11 panel, linear UI atlas and lighting in these four files.
git diff --no-color --no-ext-diff --diff-algorithm=myers -U1 "$base" "$ports" -- \
  shaders/ui.frag src/fieldwork/rendering/{renderer.c,renderer_internal.h} docs/interface.md |
  awk '
    function emit() { if (keep) printf "%s", hunk }
    /^diff --git / || /^@@ / { emit(); hunk = ""; keep = /^diff --git / }
    /^\+.*(Scrolling a viewport|reveal|offsetof\(fw_ui_quad_t, color_glyph\)|gpu_draw_layers\()/ { keep = 1 }
    { hunk = hunk $0 "\n" }
    END { emit() }
  ' | git apply
git diff --check
export FIELDWORK_TREE="$PWD"
```

The resulting diff touches 17 files with 284 insertions and 26 deletions. Return to the Licornus checkout in the same shell and follow the [SDK build commands](../README.md#fieldwork-sdk) for Zig 0.16.0. Both targets disable the sample and networking and enable the CJK font pack. Build the Windows and Linux libraries, headers and shaders from this same tree.

The selector and tutorial each keep a Fieldwork scroll state. The host draws only the visible catalog rows, clips their artwork and hit regions together, and reserves a separate strip for the countdown digits. The tutorial scrolls independently of the interactive practice viewport and fixed controls. See the Fieldwork interface guide for `fw_ui_scroll_update`, `fw_ui_scroll_event` and `fw_ui_scroll_clip`.

Fieldwork main supplies independent rotation tracks, skinned overlays, Unicode names, keyboard list navigation, metallic UI controls, the color UI atlas, accelerated skinned picking, pose isolation and transformation for detached limbs, and round-scoped rewind.

## Audio dependency

Fieldwork provides `fw_audio_load_async`, clip status/duration, per-bus mixer clocks, scheduled stereo playback, playhead queries and seeking. Worker decode publishes only on the main thread and is joined before mixer close. Scheduled starts and seek/query are protected by the existing mixer lock; pause freezes the bus clock as well as its voices. `fw_audio_pause` sets all buses under one lock, preserving their relative clocks. Scheduled playback takes one `fw_audio_schedule_t` value with named start/offset/gain/pitch/loop fields. Omitted pitch defaults to 1; zero gain means mute. Initial pitch (0.25–4) applies to late catch-up before publication; rebuild the SDK and host together. Fieldwork has no preparation, minigame, tutorial or voting policy.

Licornus adapts those primitives in `src/audio.c`: required-resource readiness, optional background loading, four value-only transport slots sharing one mixer anchor per reconciliation, active sample-version duration, drift correction, user volume and phase/rewind policy. `src/preparation.c` owns the independent preflight instance and publishes only validated settings/guide changes. See [authoring](authoring.md#synchronized-audio) and the [acceptance matrix](acceptance.md).

Engine regression commands, run from that worktree:

```sh
python3 test/tools/test_quiet.py test-audio test-spatial
python3 test/tools/test_quiet.py --instrument sanitize test-audio test-spatial
```

The mixer uses synthetic PCM for exact sample-offset/pause/seek tests; loader tests cover failure, busy and close with work outstanding. Host fixtures add phase continuity, drift, completion, restore and independent loading. No hardware latency/audibility or remote synchronization result is claimed.

## Ownership and regression checks

| Responsibility | Implementation and verification |
| --- | --- |
| Input | Fieldwork maps device inputs. `src/controls.c` maps the active game’s actions to the original eleven SDK actions and the opt-in sprint bit and applies profile swaps in one draft. The host owns focus and menu routing. Test both release orders, fast taps and a reloaded profile. |
| Time | The host requests offline pause and keeps the menu interactive. Fieldwork stops publication to the replay track. The 65-scene Dawnstone control, 15-tick pause and 240-tick pause produce byte-identical highlight windows, including the last scene. The latter exceeds the 181-slot ring. |
| Catalog | `src/manifest.c` is compiled into the checker and the host. Assets are resolved after metadata validation. Check malformed text, duplicates across lists, conflicting short clip names, features, platforms, package removal and rescan. |
| UI | The menus use Fieldwork regions, text, icons, `fw_ui_image` and `fw_ui_plate`. A separate RGBA atlas keeps menu artwork independent of decals and particles. `fw_renderer_ui_light` positions the highlight in canvas coordinates. The Midas buttons use FW_UI_RELIEF with a normal atlas, while FW_UI_EMBOSSED shades the title. The UI atlas uses a cached linear image independently of world sprite sRGB sampling, so HDR cannot distort filtered relief normals. Light offsets and relief dimensions both use logical canvas units. `test-ui-render` compares GPU readbacks at 1x/3x scale in SDR/HDR and exercises atlas clear, rebind and debug reload; `test-ui-widgets` covers command construction. Studio uses Fieldwork regions, capture and `fw_ui_list_event` for focused keyboard navigation. Buttons activate on release. Studio starts continuous manipulations on press and retains its own timeline speeds, looping and key snapping. An offscreen script exercises drag-off, theme selection, Unicode entry and cancellation, practice, paused settings and exit. |
| Animation | Fieldwork resolves and samples sparse local tracks with a rig-owned base pose. Licornus reads the file, enforces hierarchy compatibility and controls release policy. Keep skeleton data out of the manifest. For missing or detached regions, the host uses fw_pose_collapse and fw_pose_transform on a frame-local pose before finalizing the palette. The rig, source clips and saved ragdoll poses stay intact. |
| Dismemberment | `src/ragdolls.c` shares Fieldwork’s fixed-step scene and per-layout bindings across the game host and Studio. Each cut builds the remaining body and the detached subtrees from the same uncollapsed pose. The previous fixed sample supplies inherited motion. After successful creation the host retires the previous body before stepping. Cached layouts use the actual rig and disappear when the model unloads. The replay track records independent body and branch snapshots, including frames where the runner has stood up. |
| Picking | Studio requests CPU picking surfaces for raw, assembled and saved characters. Games that request skin hits use the same nearest-surface and body-region selection. Other games use ordinary render models. Fieldwork skips blocks of triangles outside the ray using the current joint matrices. Studio caches the last ray and hit or miss while the displayed pose stays unchanged. Impulse and Laser targeting require the rig mapping but only a successful click spawns physics. Shift + right-drag picks the selected head or outfit in its displayed pose. The bind point interpolates the original triangle with the hit weights. Numeric controls still set projection size, orientation, depth and opacity. The smoke test checks a rotated torso, save and reload. |
| Residency | A seat can keep one decoded non-Studio fit. Its appearance fields and color must match. Changed fits replace their predecessor. Refresh and shutdown discard cached fits. Clips, poses, sheets and game logic are rebound independently. Repeated props share a batch by part and tint. Individual logo projections remain isolated. |

## Recovery boundary

Licornus and Grenville use the same `fieldwork/recovery.h` primitives. Fieldwork captures and applies a hierarchy-aware pose transition with outgoing velocity. It receives evaluated poses, caller-owned joint storage and elapsed seconds; it has no humanoid joint names, animation file format, recovery timer or injury rules.

Grenville samples embedded GLB get-up clips selected with `fw_recovery_match` and owns support/clearance checks and revive authority. Licornus binds the original keys from its built humanoid GLB or loose clips, owns the four directional get-ups, chooses a standing or crawling destination, and supplies the shared character controller to native games. Both paths can interrupt a transition by sampling current and prior recovery poses before handing motion back to physics.

Licornus's moving target exposed a half-turn discontinuity in shortest-path blending. The optional `fw_pose_transition_desc_t.target` pins each rotation branch against an initial evaluated target as part of transactional capture, so crossing 180 degrees from the fallen pose does not reverse the blend. It stores values and keeps sampling independent of history. Failed source or target validation preserves the entire destination state and joint storage. Callers that omit the target retain shortest-path blending. Targets should stay within a half turn of that reference during a transition; authored intermediate transitions handle multi-turn motion. The engine has no Licornus-specific branch. `fw_ragdoll_pose_shapes` evaluates the same colliders that spawning would produce, without creating physics bodies. Licornus uses that generic query to keep intermediate recovery poses above its flat floor; Fieldwork makes no floor or clearance assumptions.

`src/recovery.c` is the common Licornus sampler for Studio and gameplay. `src/falls.c` owns physics handoff and records the two source snapshots plus collider layout, while `src/runtime.c` and the game own eligibility and the recovery clock. Checkpoint restore reconstructs derived joint data instead of serializing asset pointers. Highlight capture includes recovery-only windows as well as frames containing falls or detached parts.

Run `licornus --recovery-test` with `FW_TEST_OFFSCREEN=1` for entry continuity, crawl and cut recovery, interruptions, out-of-order review, restore and slot reuse. `LC_REWIND_TEST=playground-recovery licornus --smoke` checks published mid-recovery rewind, resimulation, interruption, world relocation and return to movement. The regular Studio tests exercise the same sampler through the toolbar. Fieldwork's focused ragdoll tests cover fox and trainer rigs, including affine poses and invalid inputs; Grenville's `tests/recovery.py` covers its authored entries and interruptions separately.

## Recording and rewind

Hold **Backspace** to move backward through a live round, interactive practice or Playground. Release it to resume at the selected tick. Fieldwork packs deltas on a worker within its 128 MiB default budget. The available duration depends on how much changes each tick. Rewind starts at the first completed simulation tick. Pausing preserves the history. A reset, roster change, countdown, completed round or exit clears it through `fw_game_set_rewind_enabled`. The host leaves disk checkpoint shortcuts unassigned.

`src/history.c` owns the Fieldwork world root. The game receives its usual zeroed state block from the level arena. The host saves the round, clocks, random state, scene, pending cue slots and the poses needed to release a moving actor. Fieldwork restores its particle and decal pools and the live ragdoll solver, including the contacts and velocities of detached parts. On a jump Licornus resolves level addresses, reconnects avatar bindings, stops obsolete effects and speech, and rebuilds held controls from current input. Loaded packages, profile changes, party results, music and renderer handles stay outside the world.

The client assembles sand from each fixed tick’s footprint, sliding-object and blast commands. Solver contacts join the surface after physics. The materialized scene is part of the ordinary local checkpoint. Restoring it also restores the client’s working journals, including in-place extensions of earlier strokes. Keep these effects out of multiplayer state. There is no network transport in this build.

`src/replay_scene.c` omits all sand journals from the fixed Fieldwork sample. A bounded local log uses the same completed sample numbers. It retains the state just before its oldest edit and only changed four-byte words after that. Each nominated clip owns its sparse first surface and subsequent edits, so sampling a frame in any order cannot change another clip. The first new sample on a branch replaces the discarded future. Games without sand allocate no change log. Older modules that supply their own complete journals use the same recording path.

The separate highlight tracks hold up to 180 ticks of scenes and solved poses per clip. The host copies three samples per live tick for each pending candidate, oldest first, ahead of eviction from Fieldwork’s 181-slot ring. It copies pose samples only when the scene needs them and finishes a winning clip before playback. See the [load and frame measurements](playtest-plans.md#a-separate-hitch-during-gameplay). Fieldwork trims later samples when play branches. Licornus discards future nominations and keeps two previous best clips for undo. A jump beyond that clip cache can lose an older highlight. The host then waits for a higher-ranked nomination instead of attaching an unrelated scene to the old score. Clips from completed party rounds survive a rewind within the current round.

`zig build test -Doptimize=ReleaseFast -Drender` runs the offscreen regression cases. They compare game state, round data, scene and poses after resimulation, check a held rewind and release, cut a falling character, move the world to a fresh allocation and verify package unload clears history. The sand probe also rewinds across a live detonation and checks the particle count and both sides of the cut in the resulting highlight.

## Linux measurements

Run `zig build measure -Doptimize=ReleaseFast -Dart=99` separately to exercise Studio with extra stage, courtyard and bike art. Each of the two offscreen app processes opens the same library. On the development machine the two 711-model opens took 773 and 709 ms before the packaging index, then 126 and 88 ms with the index. These are individual observations. The index is optional and the host still validates actual meshes on activation.


Run `zig build measure -Doptimize=ReleaseFast -Dpopulate` on a Linux release with Zig 0.16. The script uses temporary app copies, dummy audio, worker physics and offscreen rendering. It fills the remaining catalog slots with independently compiled Quick Tap variants with distinct IDs, native libraries, manifests and copied assets. It exercises lazy discovery, selection and activation of a late entry. The variants share one design. This test says little about the size of 400 distinct art sets.

The following runs used the same fixture and script on both sides of the cache and batching change. Times are single-run observations unless marked median. The preparation times include host and model setup. Presentation times include other frame work. RSS is process memory, separate from GPU residency.

| Measurement | Before | After |
| --- | ---: | ---: |
| Catalog scan, 400 entries | 34.7 ms | 31.5 ms |
| Open Studio | 36.7 ms | 30.8 ms |
| First Neon Rash preparation, 12 riders | 227.7 ms | 201.5 ms |
| Repeat preparation, same 12 fits | 178.0 ms | 2.0 ms |
| First frame on repeat | 182.0 ms | 4.4 ms |
| Batches for 60 prop instances | 60 | 20 |
| Median prop submission CPU time | 6.22 µs | 6.12 µs |
| Median practice frame | 2.46 ms | 2.33 ms |
| Offscreen workload peak RSS | 234.7 MiB | 232.4 MiB |
| Headless party peak RSS, three ranked highlights | 54.4 MiB | 54.1 MiB |

The clearest differences are repeat preparation and batch count. Small timing and memory differences can vary between runs. The party probe runs with the three reference games before the catalog is populated. One-character outfit changes ranged from 13 to 101 ms in the populated run. First-time model decoding and outfit changes remain areas to profile. The reusable fit eliminated most repeated work without requiring a raw mesh upload API.

Keep presentation snapshots for now. Moving to full match replay would require changes to game identity, simulation and recorded effects. Neither this measurement nor the pause failure justified that migration. Networking, new audio events, additional graphics effects and broad renderer changes remain separate decisions.

## Engine review follow-up

Disabling rewind during an active scrub now runs the normal release path before clearing history: recording release, client branch notification, public-match branching and track truncation remain engine responsibilities. Disabled rewind also leaves binding-held state available during paused menus. `test-rewind-policy` covers an active disable through private recording/playback and disabled held-key input; existing match/replay tests cover the shared release machinery.

The public API changes are limited to named scheduled-audio options and one transactional pose capture with an optional initial target. Licornus owns track reconciliation, round/practice rewind eligibility, recovery choice and floor clearance. Minigame headers and callbacks do not change. The consolidated engine adds no tutorial, cinematic, voting or humanoid policy.

Build headers, libraries and shaders together. The native SDK has been rebuilt for the new C signatures; its previous version is retained at `build/fw-integrated-linux/engine-before-consolidation`. The Windows SDK still needs rebuilding from these sources. Old SDKs remain usable only with the previous host. See the acceptance matrix for validation of this snapshot.
