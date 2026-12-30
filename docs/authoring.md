# Author a Licornus game

The public API is in `include/licornus/game.h`. Read it alongside `games/quick_tap/game.c` for an example with one action. The other examples are a race in `games/dawnstone_keep` and an installable game with props, clips, audio and a wardrobe preview in `games/neon_rash`.

## Start with one directory

Create `games/first_press`. The build discovers its manifest automatically. Here is a complete small example. The bot waits a seeded interval and the human can beat it by pressing Action first.

```json
{
  "manifestVersion": 1,
  "id": "first_press",
  "version": "1.0.0",
  "title": "First Press",
  "instructions": "Press Action before the bot.",
  "controls": "Tap Action",
  "min": 2,
  "max": 2,
  "distribution": "bundled",
  "requires": {
    "licornusApi": 1,
    "features": ["humanoid.hands"],
    "assets": ["characters.humanoid", "animations.idle"]
  },
  "optionalAssets": ["sound.tap"]
}
```

Save the JSON as `game.json` and the C below as `game.c`.

```c
#include <licornus/game.h>

typedef struct { unsigned deadline; } Race;

static void step(void *data, LcRound *r) {
    Race *race = data;
    if (r->tick == 0) race->deadline = 45 + lc_rand(r, 60);
    if (!(r->pressed & ACTION) && r->tick < race->deadline) return;
    int winner = (r->pressed & ACTION) ? 0 : 1;
    lc_sound(r, "tap");
    if (r->tick < 12) lc_badge(r, winner);
    lc_highlight(r, winner, "Fast fingers", 65);
    lc_win(r, winner);
}

static void draw(const void *state, const LcRound *r, LcScene *s) {
    (void)state;
    lc_camera(s, 0, 1.9f, 5, 0, -.2f, .85f);
    lc_box(s, 0, -.1f, 0, 9, .2f, 6, 0x283557);
    for (unsigned i = 0; i < r->count; ++i) {
        lc_actor(s, i, i ? 1 : -1, 0, 0, 0, "idle", r->time);
    }
    lc_heading(s, "Press Action");
    lc_detail(s, "First press wins");
}

LC_GAME(.id="first_press", .state_size=sizeof(Race), .step=step, .draw=draw,
        .badge="Lightning", .description="Win in the first twelve ticks.")
```

Run `python3 build.py --release`. The new card appears in Quick Play. Select one bot. Change `distribution` to `package` to produce an installable game, or use `--external first_press` for one build. Delete the source folder and rebuild to remove it. Runtime installations live separately under `app/installed`. Never reuse a retired ID for an unrelated game because the profile retains that ID.

## Build outside the source repository

Place the extracted `sdk` and `app` folders next to one another. On a machine with Python 3.10+ and Zig 0.16, run the following from their parent directory. The SDK includes the native asset checker. It reads the actual shared assets from the target app.

```sh
python3 sdk/package.py path/to/first_press --out packages
```

Specify `--app path/to/app` for a different layout. On Linux, add `--windows` to produce a Windows package. Use a new output directory for each platform. The compiler sees only the public include directory, the game's files and standard C headers. There is no dependency on Fieldwork headers or a local engine checkout. Copy the resulting `first_press` directory into `app/installed`, then click **Refresh games** at Home. The host rejects conflicting IDs. Return Home before replacing the directory to release the loaded native module.

Only install trusted code. Native libraries share the process and its permissions. Manifest checks catch mistakes and incompatible data. A module containing arbitrary faulty C can still crash or corrupt the process.

## Contract

* Keep `id` identical to the folder and `LC_GAME.id`. Use a lowercase letter followed by up to 42 lowercase letters, digits or underscores. Keep it stable across releases.
* `manifestVersion` describes the file schema. `version` identifies the game release. `requires.licornusApi` identifies the exact SDK ABI. Version 1 supports 2–12 players. Use a narrow range if appropriate. The packager writes `platform` and builds `game.so` or `game.dll` with entry point `licornus_game`. The host checks platform, SDK, struct size, ID, state size and callbacks.
* `game.c` is the one translation unit. Put helper code in local headers. Give internal functions static linkage. Include only the SDK and standard headers. Do not add an engine include, copy a rig, load a file, create threads, or reach into another game.
* The host zeroes state for every practice and real round. Use at most 32 MiB of plain state. In `step`, use `tick`, `dt` and `lc_rand`. Slot zero is local. Keep bot decisions separate from the rules consuming them so future network input can follow the same path. Inputs include `held`, `pressed`, `released` and pointer deltas for `.mouse_aim=true`. The host resets the round after practice. Avoid external side effects.
* `draw` receives a fresh scene. It can run without advancing a tick. Leave simulation state alone. Return only values and asset IDs. All handles, clips, mixer voices and frame allocations belong to the host. Recording uses a fixed-size, pointer-free scene. A new persistent field in that scene increases the cost of every replay frame.
* Set `"preview": true` and supply `.preview` to draw an optional 3D preview. The host provides a turntable and saved character. Read `r->metal`, `r->logo` and `r->color`. Do not change the equipped outfit. The preview disappears with the game.

| Task | SDK operations |
| --- | --- |
| Finish once | `lc_win(round, slot)` or `lc_win(round, -2)` for a draw |
| Award a feat | `lc_badge` sets a bit per slot. SDK 1 has one named badge per game and one permanent unlock per local game ID. |
| Nominate a play | `lc_highlight` takes a player, short label and rank. The highest rank wins. Use 30 for a setback, 60–80 for a good play and 90–100 for a rare finish. |
| Present the game | `lc_camera`, `lc_actor`, `lc_box`, `lc_beam` and `lc_prop`. Angles are radians. Use RGB colors. |
| Use the active theme | `lc_heading`, `lc_detail` and `lc_meter` feed the common HUD. Use the shared instruction, result, voting and achievement pages. |
| Request audio | `lc_sound` emits the last requested cue of a tick. The host resolves local and shared effects, then an optional default or silence. |

## Assets

The shared body uses a skull-centered head sphere and mass concentrated in the torso and thighs. Joint drives provide passive resistance, with separate neck, spine, shoulder, hip, wrist and ankle limits. Elbows and knees are hinges with minimal backward travel. These settings live in `src/body_physics.h`. `--studio-test` checks both head meshes, transformed collider placement, head mass, joint travel and settling.

Use stable, case-sensitive IDs. A leaf name has up to 31 ASCII letters, digits or underscores. Face IDs start with a lowercase letter and accept lowercase letters, digits, underscores and hyphens. Declare necessary items in `requires.assets` and extras in `optionalAssets`. Declare only features used by the game. Current feature names are `humanoid.hands`, `race_movement` and `trails`. The latter two describe capabilities used by the reference games. Their rules and collision policy remain game code.

| Manifest ID | File or lookup |
| --- | --- |
| `characters.humanoid` | The host's `assets/characters/humanoid.glb` with both articulated hands |
| `faces.focused` | Shared expression on both fits of the humanoid head |
| `animations.idle` | Shared `assets/animations/idle.clip` |
| `local.button_press` | Game's `assets/animations/button_press.clip` |
| `sharedProps.weapons` | Host `assets/weapons.glb`, when supplied |
| `props.ion` | Game's `assets/ion.glb` |
| `sound.impact` | Game's `assets/audio/impact.wav` followed by the shared audio directory |

Use the leaf name for actor clips. Up to 48 clip names must be distinct. Call `lc_prop` with a GLB node name. Up to eight declared part libraries are searched in order. A full scene refuses additional boxes or props. Optional missing nodes are skipped. The current limits are 768 boxes, 128 props and 12 named effects. `assets/cover.r8` is an optional 192×108 single-channel screenshot. The game folder may also supply `assets/audio/music.ogg` and `assets/audio/action.wav`. Packaging copies declared local files and those conventional extras.

## Facial expressions

Use `lc_actor` as usual. The shared head uses `normal` by default. For a reaction, add `"faces.focused"` to `optionalAssets` and call `lc_face(scene, slot, "focused")` after placing the actor on each frame that should show the expression. The host records this selection with the scene. The game decides when the reaction happens. It never loads a texture or updates a material.

Browse the available IDs in **Model Studio → Faces** or `app/assets/characters/faces`. File stems are case-sensitive. For example, `closed-smile.png` maps to `faces.closed-smile` and the call `lc_face(scene, slot, "closed-smile")`. `_stubble.png` is a wardrobe mask. Declare only the expressions you use, up to 29 per game. Undeclared and missing optional expressions resolve to the neutral face. Missing required faces prevent a release from shipping or the affected installed game from starting.

The scene gained a trailing expression array. Existing SDK 1 modules still work with this host. New SDK 1 modules check the host's scene capacity at entry and require the updated host.

## Independent animation files

One UTF-8 text file holds one local-space animation clip. The first line gives seconds and a uniform sample count from 1 to 48. Each following track gives an animated bone's name, its actual direct parent (`-` for a root), then one normalized local XYZW quaternion per sample. Export track metadata from the animation hierarchy. No skeleton version, signature, side table or full bone list is needed.

```text
1 2
RightIndexProximal RightHand 0 0 0 1 0 0 0 1
```

An optional `@translation` row gives the bone name, direct parent and one absolute local XYZ position in metres per sample. A bone may have one rotation and one translation row; duplicates of either channel are rejected. Existing rotation-only files remain valid. Translation clips require a host and checker built with this format extension; rebuild the app and packaged checker together. For example, this adds a gentle hip rise without moving the actor through the game world:

```text
1 2
@translation Hips - 0 0.78 0 0 0.81 0
Hips - 0 0 0 1 0 0 0 1
```

Author rotation and translation tracks with the same sample count and duration. Cycles repeat their first pose at the end. Non-looping actions should settle into the stance they return to. Static hand poses intentionally use one sample. Model Studio preserves both channel types when merging a GLB. GLB preview uses Fieldwork's 30 Hz bake; independent clips retain their original sample rate.

The host resolves names against the loaded rig and checks each required parent. Track order, joint indices and unrelated additions are immaterial. The same validator runs in the native build tool and on first activation of a newly loaded package. Bundled clips rely on their build validation. Cheap lookup, pose and lifetime checks still apply. In development, incompatible clips are dropped with diagnostics. A required incompatibility blocks release packaging or disables that installed game in a release. Fix the source clip and rebuild or refresh. No shared binary edits or automatic retargeting are involved.

## Review before merging

1. Include deterministic rule tests in `tests.c` beside `game.c`. Define a local `LC_ENTRY` and include `"game.c"` as the other examples do. Exercise practice, normal play, a draw or timeout, bot decisions, the award and an unusual edge case.
2. Check the header and sibling implementations for repetition. When a second game needs a behavior, move it into Licornus, update both callers, add shared coverage and document the small new operation. Keep art and rules specific to a single game inside its folder.
3. Validate the package with the target app. Remove the game, rebuild and make sure other games and old saves work. Use offscreen tests. The repository's `tests/discovery.py` demonstrates this workflow in disposable copies.
