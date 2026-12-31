# Verification and limits

The reference suite runs the 20 bundled party games and an installed Neon Rash with one and eleven bots. Discovery also checks Playground in its Studio role. The tests derive the roster from game manifests. See the [port notes](gamejam-ports.md) for individual games and remaining differences.

A temporary package staged an injured runner facing another player and then placed a bomb among six runners. The [targeting capture](dawnstone-target.png) shows the held shell with an unobstructed view down the course, and the [blast capture](dawnstone-blast.png) shows multiple separated branches. The test positions and forced events are absent from the shipped game. The [practice capture](dawnstone-aim.png) and [guard hit](dawnstone-impact.png) came from the bundled game.

The [pause menu](paused.png) was checked in all eight themes. The [tackle capture](tackle-wind.png) comes from an offscreen sprint through the bundled course. The scripted runner then turns to test the direction of new particles. A separate run without the wind sheet still completed the practice, opening and fall replay sequence.

Two tests check momentum. Model Studio releases the right arm at the same point in the run cycle during playback and while paused. The gameplay test gives a character 6 m/s sideways and 3 m/s upward, changes the fallback clip and zeroes the jump height on the hit tick, then checks the body and detached head after an extra kick.

## SDK conformance

The conformance suite discovers bundled and packaged manifests, opens each game at its minimum roster size and exercises practice. It also compiles a two-player walking fixture with the exported SDK, reuses its native binary with two runtime tables, checks compatibility failures and verifies required and optional assets. Its rendered test clicks a torso in front of a second player and confirms the hit expires on the next tick.

Camera regressions check Dawnstone’s original framing at rest and in motion, both pitch limits, intact and broken cover, jumping, the finish boundary and the intro blend. Shared camera tests cover preset compatibility, independent axis controls, shoulder offsets, floor clearance and first-person visibility during recovery.

The controller tests cover slot reversal, simultaneous attacks, parallel tackles, reach, limb loss, independent look and movement, and camera placement. The discovery suite tests the Studio role through both package builders, refresh and removal, conflicting tools, and the same walking fixture in both installation modes. The reference suite separately checks the specific animations and games that ship.

## Reproduce

Run the commands below from the repository root with the appropriate exported Fieldwork SDK. Zig builds the product required by each suite. The tests use a temporary application copy and set `FW_TEST_OFFSCREEN=1` and dummy audio. No existing install or player profile is needed. The render pass requires an offscreen Vulkan device.

`zig build test` runs the motion checks, native component and game rule tests, snapshot field checks, pregame fixtures and reference lineup. `-Drender` includes GPU checks. Run `zig build test-render -Doptimize=ReleaseFast` for just the offscreen reference checks. Use `zig build --help` for the individual suites. The archive suite checks every entry’s CRC, then compiles the guide examples with the extracted native SDK. For a cross-target release it verifies the archive layout and data without executing the target binaries.

```sh
zig build test-snapshots -Doptimize=ReleaseFast
zig build test-conformance -Doptimize=ReleaseFast -Drender
zig build test
zig build test -Doptimize=ReleaseFast -Drender
# Optional timing of 64 moving rays against the displayed character
FW_TEST_OFFSCREEN=1 SDL_AUDIO_DRIVER=dummy LC_STUDIO=1 LC_AIM_BENCH=1 \
  LICORNUS_PROFILE="$(mktemp -d)/test.sav" LICORNUS_EXPORT_DIR="$(mktemp -d)" \
  build/linux-x64-release/app/licornus --smoke
zig build test-export -Dsdk=build/fw-integrated-linux/engine
zig build test-discovery -Drender -Dsdk=build/fw-integrated-linux/engine
zig build test-archives
zig build test-archives -Dtarget=x86_64-windows-gnu
```

To check on a Windows x64 machine, use the source repository alongside its generated Windows release, a native Windows Fieldwork SDK for rebuild tests and Zig 0.16. The application and Neon Rash archives can also be tested independently.

```powershell
zig build test -Doptimize=ReleaseFast -Drender
zig build test-discovery -Drender -Dsdk=build\fw-integrated-windows\engine
zig build test-archives
```

See [Fieldwork integration and measured costs](fieldwork-integration.md) for the SDK baseline, regression cases and the 400-entry package workload.

## Results in this workspace

Linux x64 was the native platform. The build used Zig 0.16.0 and the local Fieldwork SDK. Tests used worker physics with networking disabled. The Linux release suite and both target archive checks ran with only Zig on `PATH`. Rendering ran offscreen with Vulkan on an RTX 3060 Ti and on llvmpipe. Native Windows execution remains unverified.

| Check | Observed result |
| --- | --- |
| Linux development and release | Passed rule and integration suites. Each game completed with one bot and eleven bots. The host copied and played recorded frames. |
| Rendering | Inspected the home menu, selector, practice, gameplay, bike preview, all six outfits on both body shapes, all eight themes and the Midas’ Touch results layout. Audio used a dummy device. |
| Model Studio | Selected an outfit, scrubbed and stepped the walk, toggled bones, saved walk and idle, played the saved file, dropped the pose, pushed the ragdoll, inspected props and returned Home. The headless test also cut all five regions in flight, checked each collider’s starting point, removed the previous body, simulated recovery and another fall, and moved a settled head separately from the torso. It checked that loose colliders expired after ten seconds. |
| Playground | Verified solo spawn with a saved knight outfit, ragdoll, reset, adding and removing bots, skin picking, independent head motion, ground marks and a keyboard tackle that knocked down a bot. Back and Esc restore the Studio selection. |
| Colliders | Compared the animated preview to the bound rig and checked the live shape counts after two cuts. The preview leaves the simulation stopped. |
| Practice and intros | Clicked color and material swatches, navigated from Home to Quick Play, changed bot count, skipped the opening and triggered a guard penalty. Checked body snapshots in the replay. Checked all 46 Dawnstone and 16 Quick Tap WAVs for non-silent mono PCM and loaded them on dummy audio. Verified the opening voice, cancellation on skip, the timed first call, grouped impacts, reactions and both round endings. Subjective mix levels still need listening on speakers. |
| Impulse targeting | Scrubbed a clip, armed and canceled targeting, checked that misses preserved the pose, then started physics on contact. Also pushed a moving arm. Checked the marker, response, pause and reset. Also tested Impulse directly from the decal editor and sent pointer clicks to a hand on the raw Humanoid and a leg in a saved GLB. |
| Laser | Selected Laser from the dropdown, checked torso rejection, detached an arm and leg, paused, checked both landing pools and verified that no collider remained on both bodies. Reset the pose, detached the head, clicked it with Impulse, scrubbed to restore the model and switched back with the keyboard. |
| Game selector | Excluded a game in Party Mode, clicked the circular arrows and checked that the exclusion survived the scan. |
| Menus | Captured the eight home screens, checked the atlas and four recordings, then tested hover onset, repeated motion over one button and the Midas cooldown. Offscreen tests render the hand and leave the system cursor alone. |
| Dawnstone | Checked 128 course seeds, the guard backflip, a delayed bomb, blocked and unblocked waves, item respawn, all four item types, a held shell without a trajectory guide, direction lock during a throw, blue shell eligibility, cover for individual limbs, laser protection, bleeding, crawling, bomb damage, recovery on respawn and a detached arm during replay. Compared the recovered limb snapshots with the recorded frame. Checked a simultaneous cut across 12 ragdolls at the 20-piece limit. Verified ground stamp counts and pool placement on landing, seeking into a clip, rewinding before the hit and running without the optional decal atlas. |
| Wardrobe materials | Verified the HDR pass in Studio and compared the neutral GLB finish map with the live wardrobe pixel by pixel. Checked the knight in Quick Tap, Dawnstone Keep and Neon Rash and reviewed all six outfits on both bodies offscreen. |
| Material decals | Previewed artwork on the same mesh, adjusted rotation and opacity, moved a logo directly, reset a layer, saved to an isolated file and checked relaunch and corrupt-file recovery. Verified the rear bike mark offscreen. |
| Camera and lists | Injected left and right drags and wheel input in both views. Verified vertical-only Customize panning and floor clearance at multiple pivot heights. Exercised model and clip selection, scroll following, timeline stepping and Shift + right-drag placement. |
| Wardrobe | Rendered both helmets, all beard and moustache options on both heads, and the western outfits. Checked facial mesh bounds and normals, the helmet opening and the forward axis of each western fit. |
| Expression textures | Rendered all 18 catalog entries on both head shapes. Tested isolated eye and brow color changes, all six stubble masks, missing optional art, invalid required art in a native game and the SDK scene size guard. |
| GLB export | Merged all 65 shared and game clips cumulatively, reopening the file between saves. Verified joint targets, rotation values, timing, mesh, materials, skin, textures and original binary bytes. Rejected duplicates, a wrong parent and a stale save. Compared loose and reloaded Licornus playback at every sampled time. The generic glTF comparison uses common keys and midpoints because its spherical interpolation differs from normalized linear blending between keys. |
| Packaging | Linux ELF and Windows PE x64 builds succeeded. Both app archives include Quick Tap, Dawnstone Keep and the Studio-only Playground. Each package had its own library, assets and platform declaration. Verified the Windows DLL export. |
| Independent author | Extracted the Linux app, Neon Rash and SDK. Built both guide examples with the extracted native packager, ran First Press and activated the first-person sample. |
| Source discovery | A clean build with only Quick Tap matched the same seed and outcome with the unchanged source installed into an empty catalog. Removed it and rebuilt Dawnstone Keep alone with the saved name and armor. Added and removed an independent example without changing host source. |
| Runtime discovery | Installed and removed a package within one process. Checked duplicate IDs, wrong platforms, malformed manifests, wrong SDK versions and broken libraries. |
| Scale | Two real games and 398 synthetic manifests exercised catalog scanning, no eager library load, unique selection, exhausted pool refill and removal. This is a catalog test. It does not measure 400 fully authored games or continuous GPU memory use. |
| Saves and sessions | Name, outfit, metal dye and achievement survived relaunch. Repeated badges produced one saved entry. Practice did not record a play. Exercised all three selection modes, a single-game pool, rematches, ranked highlights and a missing recorder. |
| Asset failure | Removed a shared sound and equipped garment in a temporary copy. The profile survived. Rejected corrupt props and missing clips. Reordered rig nodes and added an unrelated joint successfully. A missing finger and an incorrect parent failed with named diagnostics. |
| Neon Rash | Covered lift and boost energy, ramps, wall crossings, charged launch, banks, recall, guard coverage, low wheel hits, clash damage and the five-second disc return, overtime and the three-point wreck threshold. |

## Design limits

- This is offline one-player play with bots. The host separates input, fixed simulation, recorded presentation and round outcomes. There is no network transport, matchmaking or online account system.
- Quick Tap, Dawnstone Keep and Playground use the shared hands rig and local roster. In Dawnstone Keep, the camera sequences, guard attacks and effect timing adapt the Unity versions. The opening is condensed to ten seconds. Each runner holds one item. Multi-slot inventories, original music transitions and persistent body obstacles remain outside this build. Fieldwork simulates visible knockdowns and records their poses. The game decides when a player may recover or respawn.
- Native games are trusted. The host checks declared dependencies, but cannot contain a faulty library. The host has 512 catalog slots, a scrollable selector and one persistent badge definition per game.
- The themes, wardrobe shading, expression fitting, hand animation, grip position and logo projection adapt the Unity originals to Fieldwork. Palette swatches and projected logos can differ from the source materials. Neon Rash uses new C simulation and simpler arena presentation. Its collision geometry, bots, aiming, hand contact and balance have not been validated for frame-by-frame parity with every GameJam2026 test.
- Each recorded scene holds up to 768 box instances. The bike arena draws nearby trails first and stores 1,536 segments per rider. Distant geometry may be culled in dense or extended overtime. Fieldwork owns loaded prop libraries until renderer shutdown.
- These are automated smoke, integration and rule checks. Human playtesting, audible sound quality, native Windows input and GPU behavior remain to be verified.
