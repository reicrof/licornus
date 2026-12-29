# Verification and limits

These checks cover the initial distribution of two bundled games and one native package. The game list is a fixture of the integration tests. Runtime discovery and the build do not depend on the names in this list.

## Reproduce

Use the commands below from the repository root after building the appropriate target. The tests use a temporary application copy and set `FW_TEST_OFFSCREEN=1` and dummy audio. No existing install or player profile is needed. The render pass requires an offscreen Vulkan device.

```sh
python3 tests/run.py build/linux-x64 --dev
python3 tests/run.py build/linux-x64-release --render
python3 tests/export.py --sdk ../Fieldwork/zig-out/engine
python3 tests/discovery.py --sdk ../Fieldwork/zig-out/engine
python3 tests/archives.py linux-x64 windows-x64
```

To check on a Windows x64 machine, use the source repository alongside its generated Windows release, a native Windows Fieldwork SDK for rebuild tests, Python and Zig. The application and Neon Rash archives can also be tested independently.

```powershell
py tests/run.py build/windows-x64-release --render
py tests/discovery.py --sdk ..\Fieldwork\zig-out\engine
py tests/archives.py windows-x64
```

## Results in this workspace

Linux x64 was the native platform. The build used Zig 0.16.0 and the local Fieldwork SDK, with worker physics and networking disabled in the SDK build. Rendering ran offscreen through Vulkan llvmpipe. Native Windows execution remains unverified.

| Check | Observed result |
| --- | --- |
| Linux development and release | Passed rule and integration suites. Each game completed with one bot and eleven bots. The host copied and played recorded frames. |
| Rendering | Inspected the home menu, selector, practice, gameplay, bike preview, all six outfits on both body shapes, all eight themes and the Midas’ Touch results layout. Audio used a dummy device. |
| Model Studio | Selected an outfit, scrubbed and stepped the walk, toggled bones, saved walk and idle, played the saved file, dropped the pose, pushed the ragdoll, inspected props and returned Home. A separate physics check sampled each clip and applied another impulse after settling. |
| Expression textures | Rendered all 18 catalog entries on both head shapes. Tested isolated eye and brow color changes, all six stubble masks, missing optional art, invalid required art in a native game and the SDK scene size guard. |
| GLB export | Merged all 17 clips cumulatively, reopening the file between saves. Verified joint targets, rotation values, timing, mesh, materials, skin, textures and original binary bytes. Rejected duplicates, a wrong parent and a stale save. |
| Packaging | Linux ELF and Windows PE x64 builds succeeded. Both app archives contained only Quick Tap and Dawnstone Keep as games. Each package had its own library, assets and platform declaration. Verified the Windows DLL export. |
| Independent author | Extracted the Linux app, Neon Rash and SDK. Built the guide's First Press example from the extracted SDK, installed it and finished a round. |
| Source discovery | A clean build with only Quick Tap matched the same seed and outcome with the unchanged source installed into an empty catalog. Removed it and rebuilt Dawnstone Keep alone with the saved name and armor. Added and removed an independent example without changing host source. |
| Runtime discovery | Installed and removed a package within one process. Checked duplicate IDs, wrong platforms, malformed manifests, wrong SDK versions and broken libraries. |
| Scale | Two real games and 398 synthetic manifests exercised catalog scanning, no eager library load, unique selection, exhausted pool refill and removal. This is a catalog test. It does not measure 400 fully authored games or continuous GPU memory use. |
| Saves and sessions | Name, outfit, metal dye and achievement survived relaunch. Repeated badges produced one saved entry. Practice did not record a play. Exercised all three selection modes, a single-game pool, rematches, ranked highlights and a missing recorder. |
| Asset failure | Removed a shared sound and equipped garment in a temporary copy. The profile survived. Rejected corrupt props and missing clips. Reordered rig nodes and added an unrelated joint successfully. A missing finger and an incorrect parent failed with named diagnostics. |
| Neon Rash | Covered lift and boost energy, ramps, wall crossings, charged launch, banks, recall, guard coverage, low wheel hits, clash damage and the five-second disc return, overtime and the three-point wreck threshold. |

## Design limits

- This is offline one-player play with bots. The host separates input, fixed simulation, recorded presentation and round outcomes. There is no network transport, matchmaking or online account system.
- Native games are trusted. The host checks declared dependencies, but cannot contain a faulty library. It has 512 catalog slots, six cards per page and one persistent badge definition per game in SDK 1.
- The themes, wardrobe shading, expression fitting, hand animation, grip position and logo projection adapt the Unity originals to Fieldwork. Palette swatches and projected logos can differ from the source materials. Neon Rash uses new C simulation and simpler arena presentation. Its collision geometry, bots, aiming, hand contact and balance have not been validated for frame-by-frame parity with every GameJam2026 test.
- Each recorded scene holds up to 768 box instances. The bike arena draws nearby trails first and stores 1,536 segments per rider. Distant geometry may be culled in dense or extended overtime. Fieldwork owns loaded prop libraries until renderer shutdown.
- These are automated smoke, integration and rule checks. Human playtesting, audible sound quality, native Windows input and GPU behavior remain to be verified.
