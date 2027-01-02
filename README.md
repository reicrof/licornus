# Licornus

A party game and small C11 SDK for Fieldwork. One player can practice or compete with bots. Quick Tap also supports **2–20 players online** through Licornus's shared session host; see [online setup and play](docs/online.md). Choose **Customize** to name the player, equip a look and preview it in 3D. **Save** keeps the same appearance for future games and relaunches.

In **Customize** and **Model Studio**, left-drag to orbit, right-drag to pan, scroll to zoom and press **F** to reset the view. Customize keeps the character centered horizontally while panning. Both cameras stay above the floor. Click a swatch to select a color or material. Press **P** in Customize to cycle optional game previews.

[Customize](docs/customize.png) · [Color swatches](docs/colors.png)

Under **Customize → Materials**, **Metal I** and **Metal II** control the two metal dyes. New profiles start with two shades of gold. Armor keeps its polished finish when you change the colors.

![All six outfits on both bodies](docs/outfits.png)

[Compare the arena helmet, knight helm and facial hair on both head shapes](docs/headwear.png). The [Cap](docs/cap.png) uses Player color for the crown and Fabric I for the brim and star.

## Play

**F11** cycles through the compact frame/network panel in the top-right corner, wireframe and normal view. Offline diagnostics encode game state plus the round, scene, scores, cosmetics, audio plans, physical falls and effects. The scene includes the active canvas layer. Client-side sand trails stay local. Every bundled and newly packaged game gets a field serializer at build time. The total is an uncompressed baseline per peer including fragmentation and Fieldwork framing, before transport overhead or future deltas. Repackage older installed games with the current SDK to add their encoder. Estimated outgoing KB/s per peer uses snapshot bytes × 20 updates/s ÷ 1000; the panel marks this offline send rate as assumed.

In a release directory, start `app/licornus` on macOS or Linux, or `app/licornus.exe` on Windows. Keep the adjacent `assets.zip`, engine resources, shaders, bundled games and licenses together. With the ZIP downloads, extract the application archive first. macOS uses Metal. Windows and Linux require a Vulkan driver.

* Scroll the game selector and long instructions with the wheel or drag the scrollbar. Use arrow keys, Page Up/Down, Home and End to navigate the game list. Reduced motion makes wheel scrolling immediate.
* **Quick Play** opens a shared tutorial with rules, controls and optional illustrated content when you pick a game. Click **Try controls** or its practice viewport to experiment; Esc returns focus to the tutorial; Tab also does so unless the game binds it. Change **Bot rivals** there to restart practice with the new roster. Press Enter while navigating the tutorial or **Start round** to play. Games can bind Enter inside focused practice and live gameplay. Games can opt into an opening cinematic on their first play per session. Repeat rounds skip it; Home or a new Party series resets that history. Esc pauses the match. Enter or **Skip** votes to skip an opening; a strict majority of connected human participants is required. Bots do not vote, so the current one-human host needs one vote. Required briefings still run. Replays can be skipped immediately.
* **Party Mode** starts with the selected pool and a random first game. Set a target from 1 to 25 wins and choose random without repeats, voting without repeats, or voting with repeats. Rematches are optional. The host draws one vote uniformly from the player and bot votes. It counts only played rounds when refilling the pool. Each winner gets one point. Draws leave the scores alone.
* Hold **Backspace** to rewind a live round, interactive practice or Playground. Release it to play from the selected moment. Pausing preserves the buffer. A restart, roster change or new round clears it.
* **Settings** contains eight GameJam themes, a reduced motion preference, two volume controls and eleven key bindings. **Achievements** retains the local player's first unlock per game. The score screen can show the same badge again for any player.
* A session records a Play of the Game when a game nominates a moment. Party champions can replay the top three in-memory clips from that series. Returning Home clears the reel.

[GameJam port notes](docs/gamejam-ports.md) cover each game's source, tuning, differences from Unity, validation and asset import commands. Choose a game in Quick Play to see its controls and change the number of bots. *A Date With Her* retains the original mature illustrations. Keep this build private until the source media are cleared for distribution.

| Game | Controls and objective |
| --- | --- |
| Quick Tap | Press Space or click the button. Your five charges refill one at a time. The last press at the target or the 60-second deadline wins. |
| Ball Race | Roll with WASD or arrows. Brake by letting go. Reach the green center before your ball breaks. |
| A Date With Her | Click or press 1–4 to answer. At 100 points, swim with WASD and boost with Space. |
| Beer Miles | Hold E to brake and drink. Keep holding until empty. W moves and Shift walks. Finish the beer and run 500 m. |
| PachiPachi | Pick with A/D and send with Space or Enter. Neighbors react away from the receiver, then toward them. |
| DoubleDBounce | A/D steers, Space jumps. Collect hearts and stay on the springs. Steer rescue bubbles with WASD. |
| Lord of the Forest | WASD moves, mouse turns and Space flies. Click to peck or eat. Charge a slam in the air. |
| Ultimatron – Disc Arena | WASD moves, Shift sprints, Space double jumps and Q/E flips. Hold left to charge, release to throw, right to recall, middle or Ctrl to shield. |
| VoidWars | WASD thrusts. Left fires, Space deflects, T teleports and E buys upgrades. Right fires the laser and Q drops a gravity bomb. |
| VoidWars Teams | Set the number of teams and friendly fire before the round. Protect a shared base and spend team gold with the same controls as VoidWars. |
| Outrace the Sun | Steer with A/D, brake with S. Aim and release left to use a weapon. Right uses the hook. |
| Nerf War | Move with WASD, aim with the mouse and click to fire. Recover darts and collect special weapons at gold beacons. |
| Mushroom Siege | Race to the flag with A/D, Space and Shift. Defenders deploy enemies, steer with WASD, click to use abilities and leave with Q. |
| Roulette | Pick a card and drag it to the center. Space pulls the trigger. P banks points after a safe click. |
| Frontline Arcade | Move with WASD, aim with the mouse and hold left to fire. F stabs, R reloads, Space rolls and G throws a grenade. |
| Tank Rumble | Choose a tank with 1–3. Drive with WASD, aim with the mouse, fire with left and use a power-up with right. |
| Midas Touch | WASD moves. Hold E as Midas to turn objects gold. As a worker, press E to grab or drop treasure. |
| This is not a rip off (HotRope) | Tap Space or click to jump the rope. Release between jumps. R restarts practice. |
| Dawnstone Keep | Use WASD or arrows to run and the mouse to turn. Space jumps or gets you back up. Click to push or use a held item. Right click or R also uses items. Pick up gold cubes to restock. P toggles the race status panel unless rebound. Left Shift starts a 1.5-second tackle with a 15-second cooldown. Freeze when watched or stay hidden behind tall cover. Jump golden waves and leave bomb circles. Reach the checkered line in 90 seconds. |
| Ultimatron – Neon Rash | Automatic acceleration. A/D steer, W or left Shift boosts and Space lifts. Aim with the mouse or arrows, charge and release with LMB or F, recall with RMB or R, guard with S, C or middle mouse. After a wreck, Space cycles surviving riders. |

The menus use GameJam’s menu artwork and hover and click recordings. Midas’ Touch has its own cursor, typefaces, metallic lighting and sound set. Reduced motion holds the lighting still and turns off decorative sparkles.

In **Dawnstone Keep** practice you start with a green shell. Turn the camera to aim. Click to throw in that direction. The shell can bounce off walls. Blue shells track the leading eligible rival, bananas land behind you and the subwoofer sends out a shockwave.

[Tackle wind](docs/tackle-wind.png) streams off the shoulders. Runners keep their momentum when they fall or lose a limb. The guard can hit any exposed arm, leg, head or torso. Cover matters even when only one arm sticks out. A headshot sends you back to the start. Other wounds bleed over time. Press Space to recover from a fall. Losing a leg forces a crawl and losing both arms prevents item use and shoves. Bombs can take several limbs in one blast. Detached limbs leave a [trail and landing pool](docs/dawnstone-blood.png) on the courtyard. A respawn restores the whole character.

Dawnstone Keep uses the original GameJam guard recordings. Listen for three takes each of red and green light, feints, taunts and runner reactions. The **Effects** setting controls both voices and effects. During speech, the other game effects dip so you can hear the call.

### Install Neon Rash

The app includes the bundled games and [Studio Playground](#try-playground). Neon Rash installs separately. Extract the matching `neon_rash-<platform>.zip` into `app/installed`. The manifest must be at `app/installed/neon_rash/game.json`. A source build also leaves the ready-to-copy folder in `packages/neon_rash`.

```sh
cd build/linux-x64-release
cp -a packages/neon_rash app/installed/
```

Open **Quick Play** or **Party Mode** and click the two circular arrows in the upper right of the [game selector](docs/game-selector.png). Refresh keeps your scroll position and Party exclusions when those games are still available. The arena appears in Quick Play and Party Mode, and you can press **P** in Customize to see your rider on the bike. Return Home before removing or replacing the folder, then refresh again. Use only trusted packages. They execute native code inside the host process.

![The optional bike preview](docs/bike.png)

### Saves

The host writes `profile.sav` through SDL's per-user preference directory for `licornus/licornus`. Override `LICORNUS_PROFILE` with an absolute writable filename for a separate profile. Appearance, name, settings and unlocks persist. The party score and highlights are session-only. The profile uses a checked binary layout. An unreadable or inconsistent profile loads defaults. There is no migration tool.

## Model Studio

At Home, select **Model Studio** or press **F6**. You can also start directly with `build/linux-x64-release/app/licornus --studio` or `licornus.exe --studio`. Click the top-left back arrow or press **F6** to return Home. **Esc** leaves the active tool first. Closing the window exits Licornus.

![Inspecting the knight's walk and timeline in Model Studio](docs/model-studio.png)

**Models** includes the shared humanoid with hands, your saved look, all six outfits and available props. **Parts** previews headwear, hair and facial hair on the same rig. Switching body or outfit here leaves your profile alone. For outfits, the default walk row shows **Walk** for Male and **Walk F** for Female. Changing body keeps the current stride phase. Both clips remain selectable and export under their own names. A rigid prop such as the bike or disc shows its dimensions and material parts. Animation and physics controls apply to characters.

**Shared animations.** Both development and release builds bake every valid shared `.clip` into `assets/characters/humanoid.glb` inside `app/assets.zip`. Edit the individual sources under `assets/animations/` and run `zig build -Doptimize=ReleaseFast` to ship them. The tracked GLB stays animation-free. Development builds include each source clip for Studio. Game-specific clips stay in their game folders in both builds.

**Live animation preview.** Edit or regenerate a loose `.clip` while Studio is open. The selected motion refreshes automatically, even when paused, and keeps its relative timeline position, speed and loop setting. Normal source builds also pick up newer files in `assets/animations` and `games/<id>/assets/animations` without a rebuild. Installed games use their own files. A bad edit leaves the last working preview in place and blocks saving it until the file is valid again. Ragdolls and get-ups finish before the preview changes. Embedded motions in a saved GLB stay fixed.

| Action | Control |
| --- | --- |
| Orbit, pan, zoom | Left drag, right drag, scroll |
| Choose a model or animation | Up and Down select a row. Left and Right focus the library and clip list. Tab switches lists. Home, End and Page Up/Down move through a long list. |
| Front, side or top view | Click **Z**, **X** or **Y** on the viewport compass. |
| Frame the model, toggle grid, show bones | F, G, B |
| Inspect physics | Toggle [**Colliders**](docs/colliders.png) beside **Bones**. Teal outlines track the attached body while you scrub or play. [Detached limbs](docs/colliders-loose.png) appear in amber. |
| Play or pause, step through keys, toggle looping | Space, Shift + left or right arrow, L |
| Inspect an exact pose | Click a diamond to select a key or drag the ruler to scrub freely. Click the speed control to cycle between 0.25×, 0.5×, 1× and 2×. |
| Start a fall | Scrub to a pose, then press **R** or **Ragdoll**. Physics starts immediately at that pose. A playing animation carries its joint velocities into the fall. A paused or scrubbed pose starts at rest. Space pauses and resumes at the selected speed. |
| Aim an impulse | Press **I** or **Impulse** to aim. Hover to identify a limb. Click the body to start physics at the displayed pose and push that point. A miss leaves playback unchanged. The amber marker follows the point of impact. Click again for another push. Esc exits targeting. |
| Sever a limb | Open the dropdown beside **Impulse** and select **Laser**. Click an arm, leg or the head. A hand selects its arm and a foot selects its leg. You can cut again during the fall. The torso stays intact. |
| Stand up | Click **Stand up** beside the Laser/Impulse control during a fall. It blends from the current ragdoll through a matching stomach, back, left-side or right-side recovery, then resumes the selected clip where the body landed. The authored clips transfer support from the hands to the feet and alternate the final steps. Space and the speed control also work during recovery. Cuts, loose parts and floor stains remain; another hit can interrupt the rise. |
| Reset physics | **Reset pose** or **R** restores the release pose and clears any cuts and stains. Scrubbing or stepping returns to animation at the chosen time. |

The blue marker shows the release pose. The amber track and elapsed time show the simulation. Physics can continue past the end of a short animation.

[See the impulse marker on the knight’s arm](docs/impulse.png), [preview Laser](docs/laser.png) or [see an impulse on a detached part](docs/loose-impulse.png).

Both tools work on the default Humanoid, equipped looks and saved models. Choosing a tool arms it. Physics starts on a hit. Press Esc to stop targeting. Studio, Playground and Dawnstone share the same physics. A cut removes the region’s colliders from the character. Arms and legs retain their own joints, and the head rolls freely. Choose **Impulse** and click a detached part to move it independently. A part leaves a pool where it contacts the floor. Resetting the pose or seeking clears the physics preview. The saved GLB stays intact.

### Try Playground

Choose **Playground** in the top toolbar. This opens a practice floor with your saved character. The first visit is solo. Use **Bots − / +** to set 0–11 moving targets. Changing the count restarts practice. **Reset** restores everyone, clears the floor and keeps the current count. There is no timer, scoring or party rotation.

| Default control | Action |
| --- | --- |
| WASD or arrows | Run relative to the camera. Right-drag to orbit. |
| **First person** | Right-drag to look. Strafe or backpedal while facing the aim direction. A fall temporarily switches to chase view. |
| Left Shift | Tackle. The status bar shows when the next tackle is ready. |
| F or left click | Shove a nearby character in front of you. |
| R or **Ragdoll** | Drop into physics with your current momentum. |
| Space | Jump, or stand up after a fall. |
| **Laser**, then left click | Sever a limb or head on your character or a bot. Toggle Laser off to shove again. |
| Esc or Back | Return to the selected model and timeline position in Studio. |

[See the solo floor](docs/playground.png) · [Tackle a bot](docs/playground-tackle.png) · [Read the SDK guide](docs/authoring.md#shared-character-controller)

Stand-up recovery is shared by Studio and games using the character controller. After a fall, press **Space** to blend out of the physical pose and return to control where you landed. Injured characters keep their missing regions; a lost leg recovers into crawling. A new hit can interrupt the get-up. Rewind and highlights preserve the transition. See [recovery integration](docs/authoring.md#recovering-from-a-ragdoll) for custom controllers.

### Preview GameJam faces

Open **Faces** for a close-up of the 18 expressions on either body. Select a row and orbit the head, or play a clip to check the expression in motion. The preview uses the saved skin, hair and eye colors and temporarily clears headwear. Your saved look stays intact.

![Eight expressions captured in Model Studio](docs/faces.png)

Quick Tap and Neon Rash use **Focused** during a press or throw. A false move in Dawnstone Keep triggers **Hurt**. See [game integration](docs/authoring.md#facial-expressions) and [how to refresh the textures](docs/assets.md#gamejam2026-faces).

### Place face and logo decals

Press **D** to switch between **Animations** and **Decals**, or click the tabs in the right panel. From a raw model, this opens **My character**. Select **Face** or **Logo**. The arrows preview the 18 expressions or 12 player logos without changing your profile. The artwork follows the current clip, timeline, ragdoll and impulses.

![Model Studio with the face decal inspector open](docs/decal-editor.png)

- Hold Shift and right-click or right-drag on the posed head or outfit to place the decal. Studio follows the visible surface back to the original mesh and updates X, Y and depth position. Missing the surface leaves the position unchanged. Left-drag still orbits.
- Drag a numeric value horizontally, use its **−** and **+** buttons or scroll over its row. Hold Shift when dragging a value for fine control. Adjust center, width, height, projection depth, rotation and opacity. A shallow volume keeps a logo off the back of a shirt.
- **Reset** restores the selected layer's factory placement. **Save both** applies both placements to all outfits and games. Leaving Studio discards unsaved edits. Change the equipped logo, its size and dye in **Customize**.
- Normal source builds update [assets/characters/decals.cfg](assets/characters/decals.cfg) in the repository. Review and commit that small text file, then rebuild to distribute it. Standalone packed apps save changes to the user's Licornus preferences directory. Set `LICORNUS_DECALS` to an absolute writable file path to work on a private copy.

The config holds one shared face placement and one shared chest placement. A game can provide a separate local anchor for a prop, as Neon Rash does on its bike. See [player logos](docs/authoring.md#player-logos).

### Save a model with selected animations

1. Choose a clip under **Animations**. The **Source** column shows which game supplied it or whether it’s shared or embedded. Use the wheel or drag the scrollbar to browse more clips.
2. Click **+** on a clip, or **Merge & save** for the selected one. Each successful save adds one animation to the same final GLB. A check mark identifies clips already embedded.
3. Select **View final** to reopen the saved file and play its embedded clips. **View source** restores the independent clip list.

From a standard source build, the first save creates `exports/humanoid.glb` in the repository, ready to review and commit. The outfit and expression are previews. The export keeps the neutral face. The export starts with the built humanoid, including all shared animations. Use Merge & save to add game-specific clips to this copy. A rebuild picks up shared edits automatically and leaves existing exports alone. If an older export uses a different base, move it aside before merging again. Standalone builds write to `exports` beside the executable. Set `LICORNUS_EXPORT_DIR` to an absolute writable directory to choose another destination.

The host checks each clip against the actual rig and decodes the new GLB before replacing the export. If the file has changed since you opened it, reopen Studio to inspect it. To start a new collection, move the previous export aside first. Local exports stay out of application archives.

Studio reads `assets/characters/*.glb`, `assets/animations/*.clip` and rigid part libraries in `assets/*.glb` from the host and available games. Source builds can also preview assets in sibling `packages` without installing a game. Reopen Studio after refreshing the catalog. Each shared motion has a single row even when a loose preview is available.

## Build from source

Games can choose [character abilities, movement and view](docs/authoring.md#shared-character-controller) independently. [Runtime 1](docs/authoring.md#native-runtime-compatibility) supplies shared behavior to installed games. A compatible host update reaches those games without recompiling their packages. The 20-slot input and replication foundation introduces ABI 7: rebuild all earlier SDK packages against this release. Older binaries are rejected.

Use **Zig 0.16.0** and a [matching exported Fieldwork SDK](#fieldwork-sdk). On macOS, install the Apple Command Line Tools (`xcode-select --install`) and run Zig natively. Zig builds the C11 host, minigames and native validator, compiles the Zig tools, stages assets and creates the release ZIPs. Standard builds require neither a system C compiler nor an external archiver. Packed releases can use the optional Python [texture tools](docs/release-textures.md) to build smaller packages with GPU mipmaps. Without those tools the default build retains the original images. The optional [asset importers](docs/assets.md) still use their own tools, including Blender and Python. Generated game assets are in the repository.

```sh
zig build
zig build run
zig build test -Doptimize=ReleaseFast
zig build package
zig build package -Dtarget=x86_64-windows-gnu
```

The build creates `app/assets.zip` alongside compilation. It compresses source data in parallel with validation and animation baking, then reuses the compressed bytes for unchanged entries. The ZIP includes shared and bundled game data. Optional packages such as Neon Rash stay separate. Keep editing the tracked source files. Use `zig build -Dpacked=false` to stage loose game data for inspection.

On first launch or after the content changes, Fieldwork unpacks the ZIP in a worker thread. Later launches use the same per-user cache. The SDK package tool also works before first launch. Use `FW_ASSET_TRACE=1` to see the cache path. To reset it, close the game and remove only that version's directory.

The default build keeps shared animation sources for live preview and warns about missing assets. Optimized builds such as `zig build -Doptimize=ReleaseFast` reject invalid required assets and ship the shared clips in the humanoid GLB. The `package` step selects ReleaseFast by default. `zig build run -- --catalog` forwards arguments to the native app.

Each build produces `app`, `sdk` and `packages` under `build/<platform>[-release]`. The platform is `macos-arm64` on Apple silicon, `macos-x64` on Intel Macs, `windows-x64` on Windows or `linux-x64` on Linux. A rebuild preserves `app/installed` and `app/exports`. Release archives in `archives/` contain the app with an empty installed directory, the public SDK, and one ZIP per separately distributed game. Reserve any custom `-Dout=PATH` for generated files on a single platform.

The build discovers `games/*/game.json`. Use `zig build -Dexternal=quick_tap` to ship a bundled game separately. To build an individual package from source, run `zig build game -Dgame=neon_rash`. This updates `build/games/<platform>/neon_rash/`. Supply `-Dgame-out=PATH` for a different destination. The [authoring guide](docs/authoring.md#build-outside-the-source-repository) covers the standalone native packager.

### Fieldwork SDK

Use the [matching Fieldwork SDK](docs/fieldwork-integration.md#reproducing-this-build) with UI scrolling, surface overlays, `fw_asset_pack_start`, `tools/fieldwork-assets`, `tools/zig/asset_pack.zig` and networking enabled (Licornus SDK 7). Keep headers, libraries, shaders and the shader compiler from the same revision. Licornus consumes the **exported SDK**. Fieldwork has its own build and tool requirements.

| Input | Override | Default |
| --- | --- | --- |
| Native SDK | `-Dsdk=PATH` or `FIELDWORK_SDK` | `build/fw-integrated-<os>/engine` with `macos`, `linux` or `windows` |
| Windows target from macOS or Linux | `-Dsdk=PATH` or `FIELDWORK_WINDOWS_SDK` | `build/fw-integrated-windows/engine` |
| Native checker and snapshot tools for cross-builds | `-Dhost-sdk=PATH` | Native SDK |
| Shader compiler running on the host | `-Dshader-compiler=PATH` | Native SDK's `tools/fieldwork-shader` for matching graphics backends, otherwise `bin/fieldwork-shader` next to the target `engine` directory |

#### macOS and Linux

To export the native SDK once, set `FIELDWORK_TREE` to the absolute path of the matching Fieldwork checkout. Run these commands from Licornus. The Fieldwork build needs Python 3 for font staging.

```sh
export FW_OUTPUT="$PWD/build"
mkdir -p "$FW_OUTPUT"
case "$(uname -s)" in Darwin) os=macos ;; Linux) os=linux ;; esac
(cd "$FIELDWORK_TREE" && zig build -j4 -Dsample=false -Dnetwork=true -Dcjk=true -Doptimize=ReleaseFast -p "$FW_OUTPUT/fw-integrated-$os")
zig build
zig build test -Doptimize=ReleaseFast
```

To also package Windows x64, keep the native SDK above and export the Windows SDK separately. On macOS the extra shader build produces a Mac executable that emits SPIR-V for Windows. The native Mac compiler always emits Metal source, even with a `.spv` filename.

```sh
(cd "$FIELDWORK_TREE" && zig build -j4 -Dsample=false -Dnetwork=true -Dcjk=true -Doptimize=ReleaseFast -Dtarget=x86_64-windows-gnu -p "$FW_OUTPUT/fw-integrated-windows")
if [ "$os" = macos ]; then
  (cd "$FIELDWORK_TREE" && zig build -j4 -Dclient=true -Dshaders-only=true -Dtarget=x86_64-windows-gnu -p "$FW_OUTPUT/fw-integrated-windows")
fi
zig build package -Dtarget=x86_64-windows-gnu
zig build test-archives -Dtarget=x86_64-windows-gnu
```

#### Windows x64

Use a native Windows SDK for the checker and shader compiler. With `$env:FIELDWORK_TREE` set to the matching checkout, run in PowerShell from Licornus.

```powershell
$outputDir = Join-Path $PWD 'build/fw-integrated-windows'
Push-Location $env:FIELDWORK_TREE
try {
    zig build -j4 -Dsample=false -Dnetwork=true -Dcjk=true -Doptimize=ReleaseFast -p $outputDir
} finally {
    Pop-Location
}
zig build
zig build test -Doptimize=ReleaseFast
zig build package
```

See [verification](docs/verification.md#reproduce) for offscreen rendering, SDK compatibility, source discovery and extracted archive checks.

[Fieldwork integration and measurements](docs/fieldwork-integration.md) covers the engine snapshot, service boundaries and regression checks.

The [multiplayer foundation](docs/multiplayer.md) adds a 20-participant transport adapter, compact state/input contracts and a shared online coordinator. [Quick Tap online](docs/online.md) includes readiness, loading, synchronized presentation, results, rematches and automatic resume. See the [GameJam networking assessment](docs/gamejam-networking.md) for the extraction plan.

## Where things live

| Layer | Owns |
| --- | --- |
| Fieldwork | Window, actions, UI interaction, rendering, skin poses, independent rotation sampling, surface picking, audio, fixed ticks, worker physics, checkpointable worlds, rewind and recording tracks |
| Licornus | Discovery, guarded asset loading, wardrobe assembly, character controls, limb physics, animation compatibility, action mapping, themes, menus, profiles, practice, scorekeeping, achievements, ballots and highlight selection |
| Game | Manifest, rules, bot decisions, scene description, optional preview, local clips, effects and geometry |

[Author a game](docs/authoring.md) · [Public header](include/licornus/game.h) · [Verification and limitations](docs/verification.md) · [Asset sources](docs/assets.md)

See [Home](docs/home.png), [Dawnstone Keep](docs/dawnstone-keep.png), [Quick Tap](docs/quick-tap.png), [the winner reveal](docs/winner.png), [interactive practice](docs/practice.png), [Midas’ Touch menu](docs/midas-home.png), [Midas’ Touch results](docs/midas.png), [shell targeting](docs/dawnstone-aim.png), [a guard hit](docs/dawnstone-impact.png) and [all eight themes](docs/themes.png) in the offscreen captures.
