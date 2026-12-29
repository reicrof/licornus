# Licornus

A local party game and small C11 SDK for Fieldwork. One player can practice or compete with 1–11 bots. Choose **Customize** to name the player, equip a look and preview it in 3D. **Save** keeps the same appearance for future games and relaunches.

![All six outfits on both bodies](docs/outfits.png)

## Play

In a release directory, start `app/licornus` on Linux or `app/licornus.exe` on Windows. Keep the adjacent assets, shaders, bundled games and licenses together. With the ZIP downloads, extract the application archive first. A Vulkan driver is required.

* **Quick Play** lets you pick one game and the bot count. You can practice in How to Play, press Enter to start the countdown, then use Esc to pause. Use the pointer for menus. Enter or Skip advances through the replay.
* **Party Mode** starts with the selected pool and a random first game. Set a target from 1 to 25 wins and choose random without repeats, voting without repeats, or voting with repeats. Rematches are optional. The host draws one vote uniformly from the player and bot votes. It counts only played rounds when refilling the pool. Each winner gets one point. Draws leave the scores alone.
* **Settings** contains eight animated themes, a reduced motion preference, two volume controls and eleven key bindings. **Achievements** retains the local player's first unlock per game. The score screen can show the same badge again for any player.
* A session records a Play of the Game when a game nominates a moment. Party champions can replay the top three in-memory clips from that series. Returning Home clears the reel.

| Game | Controls and objective |
| --- | --- |
| Quick Tap | Tap Space or click. Time your five replenishing charges to land the final press on the shared counter. |
| Dawnstone Keep | Hold Space or the left mouse button to run. Release before red to keep your progress toward the gate. |
| Ultimatron – Neon Rash | Automatic acceleration. A/D steer, W or left Shift boosts and Space lifts. Aim with the mouse or arrows, charge and release with LMB or F, recall with RMB or R, guard with S, C or middle mouse. After a wreck, Space cycles surviving riders. |

### Install Neon Rash

The app ships with the first two games. Extract the matching `neon_rash-<platform>.zip` into `app/installed`. The manifest must be at `app/installed/neon_rash/game.json`. A source build also leaves the ready-to-copy folder in `packages/neon_rash`.

```sh
cd build/linux-x64-release
cp -a packages/neon_rash app/installed/
```

Click **Refresh games** at Home. The arena appears in Quick Play and Party Mode, and its bike becomes a character preview. Return Home before removing or replacing the folder, then refresh again. Use only trusted packages. They execute native code inside the host process.

![The optional bike preview](docs/bike.png)

### Saves

The host writes `profile.sav` through SDL's per-user preference directory for `licornus/licornus`. Override `LICORNUS_PROFILE` with an absolute writable filename for a separate profile. Appearance, name, settings and unlocks persist. The party score and highlights are session-only. The profile uses a checked binary layout. An unreadable or inconsistent profile loads defaults. There is no migration tool.

## Model Studio

At Home, select **Model Studio** or press **F6**. You can also start directly with `build/linux-x64-release/app/licornus --studio` or `licornus.exe --studio`. Press **Esc** or **F6** to return Home.

![Inspecting the knight's walk and timeline in Model Studio](docs/model-studio.png)

**Models** includes the shared humanoid with hands, your saved look, all six outfits and available props. **Parts** previews headwear, hair and facial hair on the same rig. Switching body or outfit here leaves your profile alone. A rigid prop such as the bike or disc shows its dimensions and material parts. Animation and physics controls apply to characters.

| Action | Control |
| --- | --- |
| Orbit, pan vertically, zoom | Drag in the viewport, Shift + drag, scroll |
| Frame the model, toggle grid, show bones | F, G, B |
| Play or pause, step through keys, toggle looping | Space, left or right arrow, L |
| Inspect an exact pose | Drag on the timeline. Click the speed control to cycle between 0.25×, 0.5×, 1× and 2×. |
| Drop the pose or reset it | R or **Ragdoll**. Scrubbing also returns to animation. |
| Apply an impulse | I or **Impulse**. Repeat to push the live ragdoll again. |

### Preview GameJam faces

Open **Faces** for a close-up of the 18 expressions on either body. Select a row and orbit the head, or play a clip to check the expression in motion. The preview uses the saved skin, hair and eye colors and temporarily clears headwear. Your saved look stays intact.

![Eight expressions captured in Model Studio](docs/faces.png)

Quick Tap and Neon Rash use **Focused** during a press or throw. A false move in Dawnstone Keep triggers **Hurt**. See [game integration](docs/authoring.md#facial-expressions) and [how to refresh the textures](docs/assets.md#gamejam2026-faces).

### Save a model with selected animations

1. Choose an animation in the right panel. Its subtitle identifies a shared clip, game or embedded animation. Scroll the panel to browse more clips.
2. Click **+** on a clip, or **Merge & save** for the selected one. Each successful save adds one animation to the same final GLB. A check mark identifies clips already embedded.
3. Select **View final** to reopen the saved file and play its embedded clips. **View source** restores the independent clip list.

From a standard source build, the first save creates `exports/humanoid.glb` in the repository, ready to review and commit. The outfit and expression are previews. The export keeps the neutral face. The GLB contains the original mesh, skeleton and materials with the selected animations. Games keep using the source rig and independent clips. Saving leaves those files untouched. Standalone builds write to `exports` beside the executable. Set `LICORNUS_EXPORT_DIR` to an absolute writable directory to choose another destination.

The host checks each clip against the actual rig and decodes the new GLB before replacing the export. If the file has changed since you opened it, reopen Studio to inspect it. To start a new collection, move the previous export aside first. Local exports stay out of application archives.

Studio reads `assets/characters/*.glb`, `assets/animations/*.clip` and rigid part libraries in `assets/*.glb` from the host and available games. Source builds can also preview assets in sibling `packages` without installing a game. Reopen Studio after refreshing the catalog. With Neon Rash present the current set has 10 model entries, 73 wardrobe options and 17 clips.

## Build from source

Use Python 3.10+, Zig 0.16 and the current exported Fieldwork SDK. Runtime assets are included. The build discovers `games/*/game.json` in stable order and uses `zig cc`. The default SDK path is `../Fieldwork/zig-out/engine`. If it is ready, run the following from this repository.

```sh
python3 build.py
python3 build.py --release
python3 tools/archives.py build/linux-x64-release
```

For fresh offline SDKs, keep outputs and caches separate from the engine checkout. These commands assume sibling `Fieldwork` and `licornus` directories. The commands below export existing engine code and do not change the engine source.

```sh
export ZIG_LOCAL_CACHE_DIR="$PWD/build/zig-local"
export ZIG_GLOBAL_CACHE_DIR="$PWD/build/zig-global"
mkdir -p build
(cd ../Fieldwork && zig build -j4 -Dsample=false -Dnetwork=false -p ../licornus/build/fw-linux)
(cd ../Fieldwork && zig build -j4 -Dsample=false -Dnetwork=false -Dtarget=x86_64-windows-gnu -p ../licornus/build/fw-windows)
python3 build.py --release --sdk build/fw-linux/engine
python3 build.py --release --windows --sdk build/fw-windows/engine --host-sdk build/fw-linux/engine
python3 tools/archives.py build/linux-x64-release
python3 tools/archives.py build/windows-x64-release
```

On native Windows use `py build.py --release --sdk PATH_TO_NATIVE_ENGINE`. Each build produces `app`, `sdk` and `packages` under `build/<platform>[-release]`. Archives include only the application, the SDK or one standalone game. The app ZIP always has an empty installed directory. A local rebuild preserves existing runtime installations. Custom `--out` paths are reserved for generated files.

## Where things live

| Layer | Owns |
| --- | --- |
| Fieldwork | Window, rendering, skin poses, audio, fixed ticks, worker physics and recording tracks |
| Licornus | Discovery, guarded asset loading, wardrobe assembly, independent animation binding, input, themes, menus, profiles, practice, scorekeeping, achievements, ballots and highlight selection |
| Game | Manifest, rules, bot decisions, scene description, optional preview, local clips, effects and geometry |

[Author a game](docs/authoring.md) · [Public header](include/licornus/game.h) · [Verification and limitations](docs/verification.md) · [Asset sources](docs/assets.md)

See [Quick Tap](docs/quick-tap.png), [interactive practice](docs/practice.png), [Midas’ Touch results](docs/midas.png) and [all eight themes](docs/themes.png) in the offscreen captures.
