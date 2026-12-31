# Playtest follow-up for plans two and three

The Linux working build has Neon Rash 1.2.0 installed. For an archive install, extract the matching platform’s Neon Rash ZIP inside `app/installed/` so it contains `neon_rash/game.json`. Refresh the game picker. The game stays independently removable.

The playtest names Frontlight Arcade, Ford War and Neon Rush correspond to Frontline Arcade, both Void Wars modes and the disc version of Ultimatron – Neon Rash. This pass leaves This Is Not a Ripoff, Quick Tap and Pachi Pachi as they were. All Fieldwork calls remain in the Licornus host. The [SDK guide](authoring.md#shared-presentation-for-the-playtest-games) covers the new shared operations.

## Playtest checks

| Game | Change and what to check |
| --- | --- |
| Lord of the Forest | Turns consume relative motion. The manifest now requests capture, and the host checks actual capture state when focus returns. Try rotating across a screen edge, switching away and returning, then resuming from pause. Bird health and ground indicators use tinted sprites. |
| Double D Bounce | All seats start on the widened center platform, with space on the adjacent pads. The local player has a gold halo. Nameplate backings are lighter. |
| Disc Arena | Throw while walking or sprinting. The serve blends over the spine while gait and hip motion continue. The octagonal skirt rounds into a deeper vault with matching disc sweeps. The updated lighting, shield, explosion and meters share the Ion rendering helpers. |
| Nerf War | Shoot across cover, into a wall and down at a shallow angle. Darts sweep against cover and moving players. Spent darts lose energy on contact, tumble, slide off edges and settle for pickup. Only the initial live hit can score. |
| Frontline Arcade | The HUD separates points, health, weapon and grenade status. The tutorial offers the two independent experiments described below. |
| Outrace the Sun | The reference sky is deep violet around the sunset. Distant road lines fade with distance, with less detail where the grid would shimmer. Hubs follow the rotated chassis, steering acts only on the front pair and tire spin uses distance traveled. Exhaust uses particles. The original motor logic varies pitch on one 55 Hz source. One host loop now varies gain and pitch without interrupting one-shot effects. |
| рулетка | The Russian title matches the Unity spelling. Check the lower camera, wrist grip, handoff, shot reaction, less opaque card area and snow at different depths. The source revolver mesh was already present. The missing rotation is the cylinder display. It now uses source disk and slot art, animating indexing and shuffle on all three capacities. Reverse already changed direction. Its art now uses the Skip paper with the direction overlay. |
| Tank Rumble | Check pickup cutouts against the grass, the sight ring, class HUD and burning tanks. Static scenery uses shared placements. Collision geometry and destructible walls stay independent. |
| Void Wars and Teams | Round stroke caps overlapped at joins under ordinary alpha blending. Connected strokes now have flush ends. An emissive plot behind the crisp lines supplies bloom. The laser and hit test use the same forward hardpoint and track the ship as it turns during the shot. This intentionally changes the former fixed-direction shot. |
| Neon Rash | Compare the rider close-up, side view, chase view and a jump against `UltimatronNeonRashDisc.png`. Both Ion games fit the split guard to the shared head. Reworked the dome, ramp trim, bike lighting, charge and shield feedback, dying trail and light-wall rails. The wall starts at the rear wheel and follows changes in elevation. Fieldwork’s opaque strips approximate Unity’s translucent wall shader. Occluding strips drop to low streaks near the camera. Collision history remains intact. |

### Quick Play focus recovery

The thumbnail cache tracked which cover belonged in a slot even when the backing artwork was gone. The host invalidates those slots when focus is lost, re-uploads the countdown sheet on return and fills visible covers on demand. A transient upload failure can retry. The offscreen regression compares the same scrolled page before and after three simulated artwork losses and requires identical pixels. Actual desktop Alt-Tab and window-manager mouse capture still need an interactive check.

## Measurements

Linux x64 release on an RTX 3060 Ti, Vulkan offscreen at 1280 × 720, worker physics and dummy audio. Each run starts a new process with a disposable profile and one player with seven bots. Load is game activation with a warm filesystem cache. Times are in milliseconds. Frame intervals include simulation and rendering, with no desktop presentation. RSS is peak resident process memory in MiB. These are workload comparisons, not desktop frame-rate predictions.

### Tank Rumble

Three runs of 720 live ticks per build. Load is the median. Frame statistics pool all 2,160 intervals and memory is the highest reading.

| Build | Load | Mean frame | 95th percentile | Worst | RSS |
| --- | ---: | ---: | ---: | ---: | ---: |
| Before | 455.73 | 1.448 | 1.849 | 4.561 | 492.93 |
| After | 58.68 | 1.088 | 1.298 | 4.433 | 450.77 |

Five flattened forest libraries totaled 47.06 MB and took a median 417.68 ms to load. The importer now preserves 1,376 repeated placements in a static table, with one copy of each source mesh. Nonuniform shapes stay baked. The remaining 2.25 MB forest library took 20.11 ms. Median activation dropped about 87%.

### A separate hitch during gameplay

The short load benchmark ended before the first expensive highlight. Extending the drive to 6,000 ticks exposed four spikes. The three runs below used the same drive with the optimized forest. All 6,000 ticks matched on random state, prop counts, copies and bursts. Each number is a single frame interval in milliseconds.

| Tick | Original highlight copy | Recording disabled for comparison | Incremental copy |
| ---: | ---: | ---: | ---: |
| 986 | 7.69 | 0.96 | 1.13 |
| 1,008 | 10.89 | 1.11 | 1.04 |
| 1,066 | 11.09 | 1.04 | 0.97 |
| 3,195 | 6.69 | 1.27 | 1.34 |
| Worst across the full drive | 11.09 | 5.72 | 5.32 |

Licornus copied up to 180 full scenes and a second track of ragdoll poses on the tick that nominated a highlight. It now copies three samples per live tick per retained candidate, starting with the oldest. A last-tick winner still completes synchronously before playback, so a round transition can still pay that cost. The game needs no changes. The tests compare bytes across overlapping nominations and 0, 15 and 240 ticks of pause.

### Frontline Arcade

One 1,500-tick run per combination with identical inputs and random-state progression. The active surface received 818 footprint and impact events. Up to four enemy ragdolls overlapped. The ordinary world solve counter was zero. The dedicated ragdoll step is timed separately and includes its physics work.

| Sand | Deaths | Mean frame | 95th percentile | Worst | Mean ragdoll step | Worst ragdoll step | RSS |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Flat | Animated | 3.211 | 4.397 | 6.818 | 0 | 0 | 407.76 |
| Tracks | Animated | 3.090 | 4.363 | 6.138 | 0 | 0 | 408.62 |
| Flat | Ragdoll | 5.275 | 7.793 | 12.747 | 1.717 | 4.231 | 448.42 |
| Tracks | Ragdoll | 5.480 | 8.152 | 9.422 | 1.853 | 4.375 | 448.41 |

Before incremental recording, all four runs peaked at tick 873. The original combined run took 36.26 ms on that frame, with 3.74 ms inside the ragdoll step. A matched repeat took 37.24 ms with recording and 7.69 ms without it. Incremental recording brought that same frame to 7.65 ms with both effects enabled. The table shows the final builds with recording enabled. Worst frames now occur at different times. Small timing differences in single runs should be treated as noise.

- **Keep sand available.** The final sand-only run was within 0.13 ms of the flat baseline. With ragdolls active, tracks added 0.21 ms on average. Fieldwork Surface Layer draws a 512-sample patch using a bounded history of 320 contacts. Rebuilding it from the recorded scene preserves the surface on seeks. Check lower-end hardware before changing the default.
- **Keep ragdolls opt-in.** The simulation and drawing together added about 2 ms on average and 41 MiB of peak resident memory. Enemies use up to five unused character slots, four in this setup. Excess deaths use the animated fall. Slots expire after four seconds. A test kills seven enemies together and checks allocation and scoring. Keep this cap even though the recording spike is gone.

The original flat surface and animated deaths remain the defaults. Reproduce the comparison from the worktree root on Linux. The script enforces offscreen operation, checks worker physics, and writes per-frame logs to `build/playtest-profiles/`.

```sh
zig build profile -Doptimize=ReleaseFast -- tank_rumble
zig build profile -Doptimize=ReleaseFast -- tank_rumble --long-drive --runs 1
zig build profile -Doptimize=ReleaseFast -- tank_rumble --long-drive --runs 1 --no-highlights
zig build profile -Doptimize=ReleaseFast -- frontline_arcade
```

## Verification limits

The final Linux release passed the full offscreen suite, including two roster sizes, replay, branching, invalid packages and a 400-entry catalog. The discovery and conformance suites passed, including an earlier SDK 6 package. The final Licornus sanitizer build also passed the practice transition, overlapping pause captures, recorded fall playback and installed Neon Rash rewind. The app, SDK and standalone game ZIPs passed integrity and layout checks for both platforms.

The project’s Unity source, shaders, audio setup and supplied stills were used for comparison. The local gallery in `build/playtest-review/index.html` includes both earlier Licornus frames and selected Unity stills. The audio comparison checked source parameters, generated files and playback commands. Output was muted during tests. Windows was cross-built and packaged on Linux. Native Windows behavior remains untested.

One Linux smoke run crashed while Fieldwork decoded a UV coordinate in the fitted Neon Rash character as the test cycled through practice games. The saved index and accessor bounds were valid. Eight debugger repetitions and three address/undefined-behavior sanitizer runs of the Licornus host and games at 1, 3 and 11 requested bots completed. The engine SDK in these runs was uninstrumented. The cause is unconfirmed. Preserve the next trace if this recurs.
