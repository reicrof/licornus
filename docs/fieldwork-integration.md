# Fieldwork integration

## Reproducing this build

This workspace uses an isolated engine checkout at `../Fieldwork-licornus` on `feature/licornus-integration`, based on `81ff402323039bbd157d0b562ab4a5e85df36232` plus local changes. The engine plugin ABI is 79. The game-facing Licornus API remains 1. The older SDK directories remain available for rollback with the old host.

The initial integration snapshot lives in `build/fieldwork-baseline/integration.patch`. Its accompanying `baseline.json` records the SDK hashes before keyboard list support. Both this snapshot and the subsequent `list-navigation.patch` predate the UI atlas. Use the current integration worktree for the matching renderer, headers and shaders. These generated files stay outside Git and the release archives. The UI and binding tests passed in normal and sanitizer runs.

Build with Zig 0.16.0 using the [source build instructions](../README.md#build-from-source). Both integrated SDKs disable the sample project and networking. Linux and Windows public headers match. Each host uses its own platform’s libraries and shaders. The standalone engine SDK and the two offline SDKs were built and the engine’s focused quiet preset passed 17 targets. The dedicated Unicode test also passed.

## Ownership and regression checks

| Responsibility | Implementation and verification |
| --- | --- |
| Input | Fieldwork maps device inputs. `src/controls.c` maps the active game’s actions to the original eleven SDK actions and the opt-in sprint bit and applies profile swaps in one draft. The host owns focus and menu routing. Test both release orders, fast taps and a reloaded profile. |
| Time | The host requests offline pause and keeps the menu interactive. Fieldwork stops publication to the replay track. The 65-scene Dawnstone control, 15-tick pause and 240-tick pause produce byte-identical highlight windows, including the last scene. The latter exceeds the 181-slot ring. |
| Catalog | `src/manifest.c` is compiled into the checker and the host. Assets are resolved after metadata validation. Check malformed text, duplicates across lists, conflicting short clip names, features, platforms, package removal and rescan. |
| UI | The menus use Fieldwork regions, text, icons, `fw_ui_image` and `fw_ui_plate`. A separate RGBA atlas keeps menu artwork independent of decals and particles. `fw_renderer_ui_light` positions the highlight in canvas coordinates. The Midas buttons use FW_UI_RELIEF with a normal atlas, while FW_UI_EMBOSSED shades the title. The focused UI widget and HDR tests cover the engine integration. Studio uses Fieldwork regions, capture and `fw_ui_list_event` for focused keyboard navigation. Buttons activate on release. Studio starts continuous manipulations on press and retains its own timeline speeds, looping and key snapping. An offscreen script exercises drag-off, theme selection, Unicode entry and cancellation, practice, paused settings and exit. |
| Animation | Fieldwork resolves and samples sparse local tracks with a rig-owned base pose. Licornus reads the file, enforces hierarchy compatibility and controls release policy. Keep skeleton data out of the manifest. For missing or detached regions, the host uses fw_pose_collapse and fw_pose_transform on a frame-local pose before finalizing the palette. The rig, source clips and saved ragdoll poses stay intact. |
| Dismemberment | `src/ragdolls.c` shares Fieldwork’s fixed-step scene and per-layout bindings across the game host and Studio. Each cut builds the remaining body and the detached subtrees from the same uncollapsed pose. The previous fixed sample supplies inherited motion. After successful creation the host retires the previous body before stepping. Cached layouts use the actual rig and disappear when the model unloads. The replay track records independent body and branch snapshots, including frames where the runner has stood up. |
| Picking | Studio requests CPU picking surfaces for raw, assembled and saved characters. Games that request skin hits use the same nearest-surface and body-region selection. Other games use ordinary render models. Fieldwork skips blocks of triangles outside the ray using the current joint matrices. Studio caches the last ray and hit or miss while the displayed pose stays unchanged. Impulse and Laser targeting require the rig mapping but only a successful click spawns physics. Shift + right-drag picks the selected head or outfit in its displayed pose. The bind point interpolates the original triangle with the hit weights. Numeric controls still set projection size, orientation, depth and opacity. The smoke test checks a rotated torso, save and reload. |
| Residency | A seat can keep one decoded non-Studio fit. Its appearance fields and color must match. Changed fits replace their predecessor. Refresh and shutdown discard cached fits. Clips, poses, sheets and game logic are rebound independently. Repeated props share a batch by part and tint. Individual logo projections remain isolated. |

## Recording and rewind

Licornus uses Fieldwork simulation tracks to record presentation frames for up to 180 ticks of highlights. The host keeps replay selection and retention in `src/highlights.c`. Recorded scenes contain the actual frame's poses, bursts, HUD values and ground marks. The companion track stores solved falls and detached limbs. Seeking backward displays the earlier frame. It does not roll the game rules back or let a player resume simulation from a prior tick.

The app has no private checkpoint tag or rewind history budget. Restoring a live round would require a checkpointable world containing game state, input and random choices, plus a way to reconstruct external resources. The profile, native library handles, audio mixer and drawing caches belong outside that world.

## Linux measurements

Run `python3 tests/measure.py --art 99` separately to exercise Studio with extra stage, courtyard and bike art. Each of the two offscreen app processes opens the same library. On the development machine the two 711-model opens took 773 and 709 ms before the packaging index, then 126 and 88 ms with the index. These are individual observations. The index is optional and the host still validates actual meshes on activation.


Run `python3 tests/measure.py --populate` on a Linux release with a C compiler and GNU time. The script uses temporary app copies, dummy audio, worker physics and offscreen rendering. It fills the remaining catalog slots with independently compiled Quick Tap variants with distinct IDs, native libraries, manifests and copied assets. It exercises lazy discovery, selection and activation of a late entry. The variants share one design. This test says little about the size of 400 distinct art sets.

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
