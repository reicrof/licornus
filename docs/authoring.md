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
  "cinematic": {"policy": "none"},
  "requires": {
    "licornusApi": 7,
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

static void initialize(void *data, LcRound *r, const LcPregameContext *context) {
    const LcSettings *settings = &context->settings;
    (void)settings;
    ((Race *)data)->deadline = 45 + lc_rand(r, 60);
}
static void step(void *data, LcRound *r) {
    Race *race = data;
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

LC_GAME(.id="first_press", .state_size=sizeof(Race), .initialize=initialize, .step=step, .draw=draw,
        .practice={.mode=LC_GAME_PRACTICE}, .cinematic={.policy=LC_NO_CINEMATIC},
        .badge="Lightning", .description="Win in the first twelve ticks.")
```

Run `zig build -Doptimize=ReleaseFast`. The new card appears in Quick Play. Select one bot. Change `distribution` to `package` to produce an installable game, or use `-Dexternal=first_press` for one build. Delete the source folder and rebuild to remove it. Runtime installations live separately under `app/installed`. Never reuse a retired ID for an unrelated game because the profile retains that ID.

## Build outside the source repository

Place the extracted `sdk` and `app` folders next to one another. Install Zig 0.16 and run the native packager from their parent directory. On Windows the executable is `sdk\package.exe`. The SDK includes the native asset checker. It reads the actual shared assets from the target app.

```sh
./sdk/package path/to/first_press --out packages
```

Specify `--app path/to/app` for a different layout. On macOS or Linux, add `--windows` to produce a Windows package. Use a new output directory for each platform. The compiler sees only the public include directory, the game's files and standard C headers. There is no dependency on Fieldwork headers or a local engine checkout. Copy the resulting `first_press` directory into `app/installed`, then click the circular arrows at the top right of the Quick Play or Party Mode game selector. The host rejects conflicting IDs. Return Home before replacing the directory to release the loaded native module.

### Duplicate assets

When two games contain identical files, the build lists both paths and the byte count, then suggests moving the file into the base `assets/` folder. The comparison includes renamed files in subfolders, even when the manifest omits them. If the base already has that content, the warning points to the shared file. For example, remove a redundant local `assets/audio/tap.wav` and keep `sound.tap` in the manifest to use the shared version.

A full build checks all discovered games together, including separately packaged games. `zig build game -Dgame=quick_tap` compares Quick Tap with the base and other source games, showing only matches involving Quick Tap. The standalone `sdk/package` command checks against the target app's base assets only. There is no runtime scan.

Shared references produce no warnings. Packaging continues and keeps local overrides. Before moving a file, check that both games can use a shared asset ID for its type.

Only install trusted code. Native libraries share the process and its permissions. Manifest checks catch mistakes and incompatible data. A module containing arbitrary faulty C can still crash or corrupt the process.

## Offline network diagnostics

The shared F11 panel measures a full baseline, including the host's round and presentation state and the shared fields of the game's `sizeof(State)` record. The host encodes the active plot or sprite layer using `LcScene.spriteLayer`. Empty plots without a background add no record. The sand patch center and width are shared. Contacts, gait, blast commands and track histories stay local to the client and its replays. The builder and exported packager generate the codec from the target C declarations; adding a scalar or fixed array automatically updates the estimate. Use a named struct typedef for the state. Replace native pointers with IDs or indices. Padding, asset addresses, heap bookkeeping and unused arena capacity are never counted as game data. This defines a full-snapshot budget; it does not enable multiplayer or predict compression, delta updates or transport overhead. The bandwidth row uses the full encoded snapshot at an assumed 20 updates/s (KB/s = bytes × 20 / 1000), independent of rendering and diagnostics refresh. Older installed packages need repackaging with the current SDK.

Run `zig build test-snapshots` for serializer-only checks of the active canvas, local sand exclusions, shared game fields, array endpoints, source immutability and the exported package encoder. It does not run gameplay or open a renderer.

## Contract

* Keep `id` identical to the folder and `LC_GAME.id`. Use a lowercase letter followed by up to 42 lowercase letters, digits or underscores. Keep it stable across releases.
* `manifestVersion` describes the file schema. `version` identifies the game release. `requires.licornusApi` identifies the exact SDK ABI. Version 7 supports 1–20 players. Use a narrow range if appropriate. The packager writes `platform` and builds `game.dylib` on macOS, `game.so` on Linux or `game.dll` on Windows with entry point `licornus_game`. The host checks platform, SDK, struct size, ID, state size and callbacks.
* `game.c` is the one translation unit. Put helper code in local headers. Give internal functions static linkage. Include only the SDK and standard headers. Do not add an engine include, copy a rig, load a file, create threads, or reach into another game.
* The host zeroes state for every ordinary practice and real round and calls `initialize(state, round, context)` before its first draw. Custom/no-practice games defer gameplay initialization until Start passes readiness. Initialize positions, random choices and rules there without advancing time or emitting effects. The countdown draws this initialized live state with simulation stopped. Use at most 32 MiB of plain state. In `step`, use `tick`, `dt` and `lc_rand`. Offline slot zero is local. Read `lc_player_input(round, slot)` for each participant and use `lc_player_bot(round, slot)` before running bot decisions. Routed authority inputs use dense slots frozen for the current round; `localPlayer` identifies the local view. Use participant IDs for identity across rounds. See [multiplayer](multiplayer.md) for the initial declarative replication contract and its current integration limits. Inputs include `held`, `pressed`, `released` and aim according to the manifest input map. The host resets the round after practice. Avoid external side effects.
* Live rewind works automatically for bundled and installed games. Keep all mutable simulation data in the supplied state block and `LcRound`. Use indices or IDs for references, including references within the block. Its address may change on restore. Globals, heap objects, wall clocks and external random generators cannot rewind with the game. There is no save callback, manifest entry or special rewind input to handle.
* `draw` receives a fresh scene. It can run without advancing a tick. Leave simulation state alone. Return only values and asset IDs. All handles, clips, mixer voices and frame allocations belong to the host. The host records fixed presentation fields and a separate stream of sand changes. New fixed fields increase the cost of every replay frame.
* Set `"preview": true` and supply `.preview` to draw an optional 3D preview. The host provides the saved character and orbit camera. Players cycle previews with **P** in Customize. Read `r->metal`, `r->logo` and `r->color`. Do not change the equipped outfit. The preview disappears with the game.

| Task | SDK operations |
| --- | --- |
| Finish once | `lc_win(round, slot)` or `lc_win(round, -2)` for a draw |
| Award a feat | `lc_badge` sets a bit per slot. The SDK has one named badge per game and one permanent unlock per local game ID. |
| Nominate a play | `lc_highlight` takes a player, short label and rank. The highest rank wins. Use 30 for a setback, 60–80 for a good play and 90–100 for a rare finish. |
| Present the game | `lc_camera`, `lc_actor`, `lc_box`, `lc_beam` and `lc_prop`. Angles are radians. Use RGB colors. |
| Use the active theme | `lc_heading`, `lc_detail` and `lc_meter` feed the common HUD. Use the shared instruction, result, voting and achievement pages. |
| Request audio | `lc_sound` queues complete IDs in order for one tick. The 48-byte field includes a comma between names and a final zero. Use `lc_try_sound` to detect invalid names or overflow. Identical names remain separate. A game may combine simultaneous identical effects before requesting them. The host resolves local and shared effects, then an optional default or silence. |
| Draw a ring or cue | Use `lc_ring` for a horizontal ring. Emit `lc_burst` once per event with a stable seed. Up to 32 bursts fit a frame. The host handles particle lifetime and replay. |
| Show a cooldown | `lc_ability(scene, SPRINT, fraction, "Ready")` displays a key and themed ring. Use `ACTION` for the player's main action. |
| Show a fall | Call `lc_actor` with a fallback pose, then `lc_fall` every frame while down. The body inherits movement and animation from the last two fixed ticks. Supply only additional impact velocity in world metres per second. Pass `(LcVec){0}` for an unassisted fall. The host records simulated bodies separately. Keep collision and recovery rules in the game. |

### Shared character controller

Start with `games/playground/game.c` for a floor, a local character and optional bots. For a minimal two-character package see `tests/walker.c`. Include only `<licornus/game.h>`. All characters use the equipped humanoid with hands.

Use `"features": ["character.controller"]` for the full controller. The checker and loader automatically require the body, idle, run, tackle, shove and stumble clips and include the optional character sounds, hurt face and blood sheet. You can omit `requires.assets` when a character feature provides everything. List extra game assets as usual. An explicitly required sound remains required. An optional declaration cannot weaken a required clip. Run `sdk/check path/to/game.json --resolve folder_id` to see the effective requirements. A plus indicates required and a question mark indicates optional.

For a smaller game, combine the features below in place of the full controller. Each includes the shared body and idle. The host supplies the resulting mask as `round->capabilities`.

| Manifest feature | Capability | Effect |
| --- | --- | --- |
| `character.move` | `LC_MOVE` | Run and play footsteps |
| `character.jump` | `LC_JUMP` | Jump and land |
| `character.tackle` | `LC_TACKLE` | Includes movement, dash, wind and impact |
| `character.shove` | `LC_SHOVE` | Delayed close-range shove |
| `character.throw` | `LC_THROW` | Allow the game's item rules to pick up and release objects |
| `character.ragdoll` | `LC_RAGDOLL` | Fall, recover and stand up |
| `character.dismember` | `LC_DISMEMBER` | Cut limbs, inherit velocity and recover into the shared crawl pose after losing a leg. Includes `animations.crawl` |

Keep one `LcCharacter` in game state per player. Spawn at a world position in `initialize`. Positive course distance maps to negative world Z. A game may narrow the mask for any participant. Use `lc_character_can(body, LC_THROW)` at item pickup and release so a missing arm pair or disabled ability takes effect. Shoving is independent of throwing. The game chooses the item and its trajectory.

Save these two files under `fps_sample` to try walking and jumping in first person with throwing disabled. Cross the stripe before the timer expires.

```json
{
  "manifestVersion": 1, "id": "fps_sample", "title": "First Steps", "version": "1.0.0",
  "instructions": "Cross the stripe in ten seconds.",
  "controls": "{boost}{left}{guard}{right} move    {action} jump    Mouse look",
  "min": 1, "max": 1, "distribution": "package",
  "input": {"look": "free"},
  "requires": {"licornusApi": 7, "features": ["character.move", "character.jump"]}
}
```

```c
#include <licornus/game.h>

static void initialize(void *state, LcRound *r, const LcPregameContext *context) {
    const LcSettings *settings = &context->settings;
    (void)settings;
    LcCharacter *p = state;
    *p = lc_character_spawn((LcVec){0}, r->capabilities);
    p->motor.facing = LC_FACE_LOOK;
    p->speed = 6;
}
static void step(void *state, LcRound *r) {
    LcCharacter *p = state;
    LcRoster team = {.body = {p}, .input = {lc_player_intent(lc_input(r))}};
    lc_characters_step(&team, r);
    if (p->distance >= 10) lc_win(r, 0);
    if (r->time >= 10) lc_win(r, -2);
}

static void draw(const void *state, const LcRound *r, LcScene *s) {
    const LcCharacter *p = state;
    lc_floor(s, 50);
    lc_box(s, 0, .01f, -10, 50, .01f, .25f, 0xffdd33);
    lc_character_draw(p, 0, r, s);
    LcCameraProfile camera = lc_camera_profile(LC_FIRST_PERSON);
    lc_character_view_profile(s, p, 0, r, &camera);
}

LC_GAME(.id="fps_sample", .state_size=sizeof(LcCharacter), .initialize=initialize, .step=step, .draw=draw,
        .badge="", .description="")
```

**Movement and view** are independent. `LC_FACE_TRAVEL` turns toward motion. `LC_FACE_LOOK` follows each intent's look yaw while strafing or backpedaling. `LC_FACE_MANUAL` leaves yaw to the game. Tune `speed`, `motor.jumpSpeed`, `motor.gravity` and `motor.tackleSpeed` after spawning. Supply an explicit `LcIntent` for bot logic, world axes or custom controls. Direction fields `x` and `d` are normalized by the motor. The default local intent maps Action to jump or rise, Throw to shove, Sprint to tackle and Recall to a voluntary fall.

**Input ownership** starts with a copy from `lc_input(r)`. It carries held, pressed and released actions plus yaw and pitch. A bot can supply the same `LcInput` or a world-space `LcIntent`. For an item that shares a button with shove, take the press once using `bool use = holding && lc_take_press(&local, THROW | RECALL)`. Pass the remaining input to `lc_player_intent(local)` and use the same decision for detection and release. The round retains its original input.

**Multiplayer and hazards** use a temporary `LcRoster` per tick. Fill all body pointers and intents before calling `lc_characters_step` once. Null slots are absent. The roster borrows pointers only during the call. Keep it out of saved state. Each `contact[i].knocked` contains the target bits for that attacker. Simultaneous shoves and opposing tackles can fell both players. The nearest eligible shove target strictly inside 1.8 metres wins, with lower slot breaking exact ties.

**Contact without knockdown** uses `LcTouches hit` and one call to `lc_characters_touch(&team, r, eligibleMask, &hit)` in place of the normal step. The mask selects targets. Each row in `hit.shove[attacker]`, `hit.tackle[attacker]` and `hit.headOn[attacker]` is a set of target bits. Check `1u << target` and choose the outcome after the solver finishes. Omit the ragdoll and dismemberment capabilities for a game with no falls or cuts. When those capabilities are enabled, explicit fall requests and laser hits still work. Keep these temporary results out of the scene.

For a custom course, call `lc_character_control` for each participant. Set the corresponding `team.active` bit only when control succeeds and the game allows movement. Call `lc_characters_move` once. Inactive bodies can still block. Dawnstone uses this path for its guard, cover, items, obstacles and scoring. Use `lc_shove_target` for the same cone and reach, `lc_body_point` for deterministic region samples, and `lc_character_trip` or `lc_character_cut` for hazards. A cut returns false for a disabled or already absent region. The game decides whether a cut should cause a fall.

**Presentation** uses `lc_character_draw` for each slot or `lc_character_pose` with a temporary `LcPose` for a clip, phase, yaw, lift or fall impulse. Use `lc_character_ability` for a typed HUD state and recovery or tackle timing. `lc_floor(scene, 50)` creates a 50 metre decal receiver and grid before any other boxes. The game sets spawn points and boundaries.

### Recovering from a ragdoll

`character.ragdoll` includes the shared recovery mechanism. After the initial fall delay, Action requests a get-up through the controller. Bots use `LcIntent.jump` in the same way. Rules can call `lc_character_recover(body, now)` after their controller update; it returns false while the fall delay is active, when already upright, or when ragdoll is disabled. Games still decide whether an injured, eliminated or blocked character may request recovery. Keep death, respawn and course clearance rules in the game.

The controller holds movement for `LC_RECOVERY_SECONDS` (2.4 seconds), retains the last solved horizontal location and publishes the normal destination pose with a recovery clock. The host captures the last two physical poses before retiring the main body. It chooses once among the shared stomach, back, left-side and right-side recovery clips. Licornus supplies trunk-dominant joint weights and excludes missing limbs; Fieldwork fits each evaluated entry's yaw and horizontal placement and scores its pose error. The initial velocity blend lasts 0.32 seconds. The authored rise lasts 2.1 seconds, followed by 0.3 seconds into the requested idle, run or custom pose. Placement gradually meets the game-owned destination during the rise. Studio uses the same selection and sampler and keeps the fitted placement. A crawling character blends directly into the supplied crawl pose. Cuts remain missing and detached parts continue independently. Another fall or hit interrupts recovery from its current pose and motion.

A custom controller can use the same presentation without storing a Fieldwork handle:

```c
// In draw, during a recovery started by the game's rules:
lc_actor(scene, slot, x, groundY, z, yaw, "idle", round->time);
lc_recover(scene, slot, round->time - recoveryStarted);
```

Begin the clock at zero and stop issuing `lc_recover` at `LC_RECOVERY_SECONDS`. Keep the destination actor in the game-selected location. `lc_fall` takes precedence on an interruption. To respawn immediately, omit `lc_recover` and draw the new actor. A discontinuous clock or teleport discards the old transition. Use the ragdoll feature to receive all four recovery clips as optional dependencies, or explicitly declare the shared body, destination clip and desired `animations.recover_*` entries. Unavailable entries are excluded from selection; without any recovery clip the host blends directly into its destination. Rebuild packages that call `lc_recover` directly so their duration constant agrees with the updated SDK. Packages using the shared controller receive host timing automatically.

Rewind and highlight playback retain the source body snapshots, their collider layout, chosen clip, fitted placement and recovery clock. They rebuild rig bindings and transitions after a seek. Rendering and picking sample the same result without advancing it. The shared sampler checks the posed body colliders against Licornus's flat floor to keep blended limbs from entering it or injecting an impulse when a hit interrupts the rise. It preserves contact tolerance at the entry and destination.

The authored stomach recovery stays low on its hands while the lead foot comes forward; the side recovery keeps its lower hand down until the lead foot lands; the back recovery transfers from both hands into a planted squat. A folded knee supports the low poses in the clips. The trailing foot reaches the final stance before the lead foot moves. These poses and arm relaxation are baked into the animation assets. Runtime recovery uses pose blending and the existing collider-floor clearance correction; it does not apply hand or foot contact IK.

These character services retain Runtime 1. `LcScene` includes a recovery command, and `lc_character_recover` is appended to the service table. ABI 7 packages using `lc_character_draw` receive the new recovery when the host updates; packages using the new explicit calls require the updated host and SDK. The 20-slot round and scene layout in this release requires ABI 1–6 packages to be rebuilt.

### Camera profiles

Start with `lc_camera_profile(LC_CHASE)`, `LC_FIRST_PERSON` or `LC_FIXED`. Each call returns an independent value. Keep it in game state for persistent tuning or adjust a copy in `draw` for temporary constraints. Pass it to `lc_character_view_profile` with the viewed character and slot. Camera changes leave the movement motor, aim inputs, and other players alone.

```c
LcCameraProfile camera = lc_camera_profile(LC_CHASE);
camera.distance = 7.f;
camera.pitch = -LC_PI * .1f;
camera.minPitch = -1.22173f;
camera.maxPitch = -.087266f;
camera.features &= ~LC_CAMERA_FOLLOW_Y;  // Hold the pivot steady during jumps.
lc_character_view_profile(s, player, 0, r, &camera);
```

Set `yaw`, `pitch` and vertical `fov` in radians. The angles describe the resting view before input. Set `distance`, pivot `height` and rightward `shoulder` offset in metres. A zero distance puts the camera at the pivot. A fixed view tracks position with a fixed orientation.

| Feature | Behavior |
| --- | --- |
| `LC_CAMERA_YAW`, `LC_CAMERA_PITCH` | Add the corresponding aim axis using `yawScale` or `pitchScale`. Negative scales invert an axis. The resulting pitch stays within the configured limits. |
| `LC_CAMERA_FOLLOW_Y` | Add the character's vertical movement to the pivot. |
| `LC_CAMERA_FLOOR` | Keep the eye above `floorY + clearance`. This safety limit takes precedence over aim. |
| `LC_CAMERA_HIDE_SELF` | Hide only the viewed slot from rendering and picking. |
| `LC_CAMERA_CRAWL` | Use `crawlHeight` while crawling. |
| `LC_CAMERA_FALL_BACK` | Pull back to chase distance and show the actor during a fall or recovery. |

During a fall, the shared controller takes the horizontal position from the last solved hips before checking for stand-up. The character recovers where they landed. Apply course boundaries after the controller, including on inactive ticks. A scripted visual fall without a downed controller leaves respawn rules alone. Character cameras follow the viewed player's physical hips. The host uses the last completed physics pose, filters vertical bounce and eases back to the gameplay position on recovery. Aim and roll stay independent of the tumbling body. Disabling `LC_CAMERA_FOLLOW_Y` keeps the pivot height fixed. A first-person camera with `LC_CAMERA_FALL_BACK` follows in third person until the player stands up. Direct `lc_camera` and world-space `lc_orbit` views retain their authored positions.

Dawnstone tightens the pitch limit near intact cover and applies its own finish boundary and intro path. Playground switches profiles independently of its movement settings. For a different camera, use `lc_camera` directly or `lc_orbit` around a world point. Supply `orthoHeight` for an orthographic projection.

The original `lc_character_view` still accepts the compact `LcCamera` value with angular offsets. Its runtime slot and layout are unchanged. The profile services extend the runtime 1 table, so install the updated host before installing games compiled with this SDK.

### Native runtime compatibility

The game ABI is **7**. This release deliberately changes `LcGame`, `LcRound` and the player/input layouts for 20 participants and declarative networking; rebuild every native package against the exported SDK. ABI 1–6 packages are rejected. There is no binary compatibility adapter. Keep the `LC_GAME` entry guard.

Runtime 1 preserves the original service offsets and appends new functions at the end. The packager records `runtime`, `runtimeBytes`, `sceneBytes` and `roundBytes` from the matching checker. Discovery validates these requirements before loading code, and the entry checks host, scene, round and service sizes. Source manifests should omit the generated size requirements. Runtime implementations live in `src/runtime.c`; games include only `<licornus/game.h>` and standard C headers.

For future releases, treat the published ABI as a compatibility boundary. Changing a layout or callback signature requires an explicit ABI/version decision and coordinated package rebuilds. This release is that boundary for the multiplayer API.

### Studio tools and pointer hits

Use `"role":"studio"` for a practice tool. Distribution independently selects `bundled` or `package`. Legacy `"distribution":"studio"` also works. One Studio slot is available. A bundled tool takes precedence, duplicate roles are diagnosed, and a tool never enters Quick Play or Party Mode. Refresh after installing or removing a tool. Studio also discovers its local clips and models.

On a Studio tool, use a top-level `"studioTools":["firstPerson","fall","laser"]` to expose only the requested buttons. An empty list hides all three. Older tools that omit the list use capability defaults. First person reads `r->firstPerson` independently of movement. Fall requires ragdoll and sends a single `fallRequested` tick to the local controller. Laser requires dismemberment and skin hits. With Laser off, ordinary primary hits also work in Studio.

Declare `skin.hits` for a primary click against the equipped skin. Only the closest visible actor is reported. Read `r->hit.valid` during the next simulation step, then use `player`, `region`, `at`, `from` and `direction`. A torso uses `LC_REGION_COUNT` and occludes limbs. Picking has no automatic damage policy. Studio's Laser also provides `r->laser` on a severable hit. Both events expire after one tick. Pointer motion never performs a skin query.

### Wind trails

Call `lc_wind_trail(scene, player, round->tick)` each frame during a tackle or dash. The host uses the actor's position, yaw and scale to emit staggered particles from both shoulders. Streaks follow the direction at emission, including during replay. Stop calling it to let the trail dissipate. The optional `assets/effects/wind.png` sheet can be regenerated with `python3 tools/wind.py` using pycairo. Without the sheet, only the wind effect is skipped.

### Character regions

In `draw`, call `lc_detach` for each missing region every frame. The host launches the part once, when the region first goes missing. It removes the corresponding colliders from the body, including on later falls. Stop issuing the command for a region when the player recovers it.

```c
if (runner->missing & (1u << LC_RIGHT_ARM)) {
    lc_detach(scene, player, LC_RIGHT_ARM, (LcVec){1.6f, 2.1f, 0});
}
```

The vector adds velocity in world metres per second. Supply the actor with `lc_actor` as usual. Add `lc_fall` if the rest of the character should fall. A character in motion keeps its velocity through a cut. Licornus samples the last visible animation before the fallback pose, so changing the clip or clearing jump height on the hit tick does not erase momentum. During an existing fall, the previous physics tick supplies motion to both bodies. Teleports over two metres per tick, gaps and respawns discard the corresponding history. Licornus simulates the joints, updates the equipped skin and records the solved poses for replay. A loose part lasts ten seconds. The oldest piece retires if a new one would exceed `LC_FRAGMENTS`.

Use `lc_hide_region` to remove a region and its colliders without launching a part. Use `lc_fragment` only to supply a custom world-space pivot, yaw and pitch for a manually posed branch. It shares the scene’s fragment slots with the physics system.

The shared body uses a skull-centered head sphere and mass concentrated in the torso and thighs. Joint drives provide passive resistance, with separate neck, spine, shoulder, hip, wrist and ankle limits. Elbows and knees are hinges with minimal backward travel. These settings live in `src/body_physics.h` and apply equally to Studio, falls and detached branches. `--studio-test` checks both head meshes, transformed collider placement, head mass, joint travel and settling.

Games choose their hazards and damage rules. The controller supplies movement and recovery. The host simulates a flat floor at y = 0 and other active ragdolls in the same scene. Course props and animated runners have no bodies in this cosmetic simulation. Collision results never decide wins or damage. See the shared character controller for launch velocities and Dawnstone Keep’s injury rules for target selection. Model Studio uses the same command and solver for its Laser tool.

### Local light, fog and particles

Require `scene.volumes` in the game manifest. Submit up to ten volumes in priority order during draw. The host stores the descriptors and simulation time in the scene for replay. A volume uses world coordinates, radii in metres and an RGB tint. Use a small extinction per metre for a broad mist. Scatter sets how much sunlight reaches the camera.

```c
lc_volume(scene, (LcVolume){LC_MIST, {0, 1, 0}, {15, 3, 15}, 0xabc07c, .009f, .003f});
lc_halo(scene, contact, (LcVec){.8f, .5f, .8f}, 0xffba43, .52f);
```

- `lc_halo` adds a soft, depth-tested glow. `lc_beacon` also lights nearby surfaces and requires `scene.lights`.
- `lc_sunbeam` takes an opening position, vertical drop, width and strength. It follows a downward shadow-casting sun. Use `LC_PLUME` for rising smoke.
- `lc_motes` emits one drifting particle per call. Use a simulation tick as the seed. Declare `scene.particles`. For a custom trail, use `lc_emit` and choose a short lifetime.
- `lc_stage_lighting` combines a key, rim, shaft, pool of reflected color and dust for a floating table. Declare `scene.volumes`, `scene.sun`, `scene.lights`, `scene.bloom` and `scene.particles`.
- Use `LC_REVIEW_EFFECTS=1` during an offscreen game capture to log the rendered and dropped volume counts, active decals and particles.

### Ground decals and cuts

Declare `effects.blood` as an optional asset. Set `scene->bloodyCuts` for marks attached to the cut surfaces of hidden and separated regions. The host emits droplets, a trail and contact stains for physical cuts. After submitting a stationary ground prop, use `lc_ground_marks(scene, round->tick, NULL)` to receive the automatic marks. Pass your own mark ring in place of `NULL` to add more stamps.

Keep a zero-initialized `LcMarks` in round state. During step call `lc_mark` with the round tick, kind, ground contact, radius in metres and rotation in radians. The kinds are `LC_BLOOD_SPRAY`, `LC_BLOOD_DROPS` and `LC_BLOOD_POOL`. Immediately after a successful `lc_prop` for a stationary floor, call `lc_ground_marks(scene, round->tick, &state->marks)` on every draw. Only that prop receives the upward-facing projections.

The latest 128 stamps travel with the replay. They last up to 24 seconds, fading over the final four. Missing optional artwork disables the visuals and leaves the simulation intact.

For impact marks, declare `effects.impacts` in `optionalAssets`. Use the same ring and prop registration. The receiver can include fixed walls. Use `LC_SCORCH` for blasts, `LC_TREAD` for tracks and `LC_DART` for floor hits. For `LC_DART_WALL`, pass `atan2f(normal.x, normal.z)` as the rotation. Stamp once at impact or after travelling a fixed distance. Treads and dart prints fade over 5.6 seconds and scorch marks last 18 seconds. The host uses one world decal sheet at a time. Scenes with `bloodyCuts` select the blood sheet. For deformable terrain, use sand contacts. Large blasts can use this sheet directly on the sand while character cuts use the blood sheet.

### Timed effects and dialogue

Use `lc_sound` for immediate effects in `step`. For dialogue or delayed effects, emit `lc_cue(&scene->audio, "name", kind, delaySeconds)` once on the relevant tick. Declare `sound.name` as usual. A missing timed cue plays silently. The host accepts up to six cues per scene and holds up to 16 pending cues, with delays from zero to ten seconds. Known failed assets are rejected, and queued entries are discarded as soon as the host observes their asset has failed, freeing capacity before new cues are admitted. The delay runs on unpaused ticks. It can outlive a winning step, so a round can still end immediately. Skipping the opening, resetting the round or unloading the game cancels outstanding cues. Playback never resubmits recorded cues.

| Kind | Playback |
| --- | --- |
| `LC_EFFECT` | Mix with other effects. |
| `LC_VOICE` | Play a line if the speaker is free. |
| `LC_ANNOUNCEMENT` | Interrupt the current line. Use for signals and other essential calls. |

For decisions made in `step`, keep an `LcCues` in game state. Reset its `count` at the start of the step, add the cues, then copy it into `scene->audio` during draw. Dawnstone Keep uses a separate seed for voice takes to keep sound choices independent of gameplay. Its opening emits its own cues on the separate presentation clock; setup does not submit gameplay sounds.

### Synchronized audio

Use `LcScene.tracks[0..LC_AUDIO_TRACKS-1]` for music, narrated tails or other sounds that need seeking and continuity. The four slots are independent. Each uses a declared `sound.ID` asset; the host loads it asynchronously and keeps all mixer handles outside game state. Legacy `lc_cue` remains useful for transient effects.

```c
// Save this anchor once in begin/initialize; do not reset it on every draw.
state->song_start = context->round_info.audio.clock + 0.5;
// In draw, publish the same values until the authored plan changes:
scene->tracks[0] = (LcAudioCommand){
    .action = LC_AUDIO_PLAY, .kind = LC_AUDIO_MUSIC, .id = "song",
    .start = state->song_start, .offset = 0, .gain = .8f, .loop = false
};
```

`start` is an absolute time on the host audio clock, in seconds. `offset` is a nonnegative source offset, `gain` is 0–1 and `rate` is .25–4 (zero defaults to one). Future starts are scheduled in the mixer. Late starts seek forward. Tracks submitted together share a mixer-clock anchor; the host pauses/resumes their buses atomically. Identical requests are idempotent and do not resubmit mixer controls; changing the anchor/offset/rate explicitly seeks. Loops wrap. A completed one-shot stays complete until a changed plan requests playback again. `LC_AUDIO_STOP` releases a slot; zero/default `LC_AUDIO_KEEP` retains it. Music, speech and effect kinds select the appropriate user volume preference. Managed music replaces legacy automatic background music.

Read `round->audio` in gameplay and `context->round_info.audio` in preparation/practice/presentation. Each frame has the host clock and per-slot position, duration, remaining delay, availability and playing status. The host corrects drift with bounded pitch adjustment and a seek for larger errors. These snapshots are mixed source time, **not** device presentation timestamps; use persistent local latency calibration for rhythm judgement. Rendererless/no-audio sessions supply a virtual clock/playhead; duration is zero when no decode occurred. Muted playback keeps advancing. Whole-game Pause freezes clocks and every game audio bus, including background music.

Natural cinematic → briefing → countdown → live transitions retain managed tracks, so a narration tail can finish after its source presentation instance is freed. Skip, abort, practice reset/exit, result and package change stop them. A briefing can explicitly request its own continuation after Skip using an appropriate anchor/offset. Ordinary `lc_cue` effects/voices still stop at each phase boundary, including natural completion; use a managed track for a terminal line that must finish. Repeated rendering never submits commands. Development reloads affect subsequent playback; active tracks retain their original sample version and duration. Checkpoints retain only clock/plan/completion values and recreate playback on restore; highlights never replay transport commands.

Read `lc_audio_asset(context, "song")` for a declared sound's loading state and duration before choosing cinematic timings or building a chart. The borrowed metadata remains owned by Licornus. Decoding is serialized per mixer on an engine worker; Start and practice wait for required resources. A required decode failure shows a retryable error; optional resources load in the background, including after Start, and missing optional resources remain unavailable. Transient cues check readiness when due: an unavailable announcement is dropped without interrupting active speech, and a delayed cue may play if its asset has become ready by its deadline. Encoded audio is fully decoded into memory, not streamed from disk. Close waits for the outstanding decode before releasing its storage.

### Rigid animated props

Use `lc_animated_prop` when the parts of a model move independently. Export the geometry in a common rest frame. Each `LcPartKey` stores a translation and a unit quaternion in XYZW order. Pass one evenly spaced track per part, a normalized phase, and the same world origin, facing and scale for each part. The helper interpolates the shortest rotation path, rejects invalid rotations and returns false on a full prop list. The host records the sampled transforms. The guard in `games/dawnstone_keep/export.py` and `courtyard.h` is a worked example. Character clips continue to use the shared humanoid rig.

Set `scene->minimalHud` to offer the race status panel on P instead of showing it continuously. A saved player binding takes priority. Practice keeps the panel visible. A short `scene->itemLabel` displays the right-click item reminder during play.

### Tutorials, practice and cinematics

Every game gets a host-owned tutorial menu. The title comes from the manifest. Add `tutorial.objective` and up to 64 ordered `tutorial.blocks` with types `text`, `heading`, `control`, `image` or `card`. Text fields hold up to 383 UTF-8 bytes. A control has `binding`, `text` and a `gesture` (`press`, `hold`, `release`, `chord` or `alternatives`). Binding tokens such as `{action}`, `{primary}` and `{left}` resolve against the player's current bindings. A card has expandable `detail`. The host handles scrolling, keyboard navigation, theme and focus.

```json
"tutorial": {
  "objective": "Reach the goal before the other players.",
  "blocks": [
    {"type":"control", "binding":"{action}", "gesture":"hold", "text":"Charge your jump"},
    {"type":"image", "image":"course", "text":"Watch the moving obstacles."}
  ]
}
```

Declare `images.course` in `requires.assets` and place the PNG at `assets/images/course.png`. Up to 24 images, each at most 4096 × 4096, are supported. The packager validates and fits them into 512-pixel atlas cells, preserving aspect ratio. The host loads the generated `assets/tutorial.png`; individual declared files remain available for validation. Missing optional images leave an empty slot, while their textual captions remain. Use images for diagrams, portraits, instructions and card artwork.

For roster-dependent rules, implement `tutorial(context, guide)`. It receives the manifest content and may append or replace blocks using `lc_guide_add`, `lc_guide_control` and `lc_guide_image`. `LC_GUIDE_CHOICE` and `LC_GUIDE_NUMBER` expose configuration widgets: give them stable `id`, `value` and bounds. Setting `disabled` removes interaction while preserving the numeric value or selected state.

`LcSettings` separates `round` setup from persistent `local` preferences. Each is a bounded array of finite values with a host-owned revision. The optional `settings(context, draft)` callback supplies defaults when a revision is zero and reconciles choices with the current roster. It runs on tutorial entry and roster changes. Roster changes preserve the pending round identity, seed and still-valid choices. New rounds receive fresh round setup; local preferences survive Home, new sessions and application restarts in the host's game preference store.

Widgets dispatch to `configure(context, action, draft)`. Validate the semantic action and return `LC_REJECT_CHANGE`, `LC_APPLY_CHANGE`, or `LC_RESTART_PRACTICE`. An unchanged value is a no-op. Apply-only changes update custom practice's context without discarding its state, which supports calibration and speed adjustment while an exercise keeps running. Restart when changed rules require fresh practice state. An accepted restart makes at most one creation attempt after polling preparation, even when that action also completes loading or recovers a failed preparation. If loading remains pending or failed, practice waits until ready. The host increments revisions, persists changed local preferences, and rebuilds bindings from the accepted configuration. `initialize(state, round, context)` receives the frozen choices for live play. Keep pointers and resource handles out of settings.

### Independent preparation and loading

`LcGame.preparation` is optional and independent of `practice.mode`. It contains `state_size`, `begin`, `poll` and `end`. Only `poll` is required when opting in. The host zeroes and owns this instance; games can keep incremental chart/configuration work there without inventing an exercise viewport.

`poll(state, context, draft)` runs on entry, tutorial ticks, accepted configuration changes and Start, with or without input focus. Several polls can share the same clock value. It returns `LcLoading`: `LC_LOAD_PENDING`, `LC_LOAD_READY` or `LC_LOAD_FAILED`, a bounded reason, and a `refresh` flag. A READY instance continues polling while the tutorial remains open, allowing externally delivered selections or control charts to change. Refresh rebuilds guide content and bindings even if settings are unchanged. Draft settings pass the same finite-value/binding validation, revision tracking and local persistence as configuration actions. Invalid results fail preparation without committing the draft.

Both preparation and `context->resources` must be READY before starting practice or invoking the final `ready` hook. Returning PENDING after READY releases the exercise, clears its physics/audio/input and waits; returning READY recreates it. Use that transition when a delivered rule change requires new exercise state. A FAILED instance stops polling. Start retries with a fresh instance; an accepted configuration change can also retry. Allocation failure never reaches game callbacks. Resource retries reload the audio queue independently.

`context->prepared` borrows the preparation state. Tutorial, bindings, practice, timing and `initialize(state, round, context)` can inspect it; `initialize` copies the needed plain results into live state. Defaults/initial binding resolution occur before preparation creation, so callbacks must accept NULL there. After Start, polling stops and the instance is retained until round close so presentation callbacks can still read it. Practice resets do not reset preparation. Roster changes and new attempts close it and reconcile a fresh instance. Teardown orders presentation/practice end before preparation end and module unload.

Do bounded work in `poll`, or poll work owned by the preparation instance. Workers own private results; publish them into prepared state only from the host-thread polling callback. If the game launches work, `end` must cancel/join it before returning; no callback or borrowed pointer may outlive the instance. Licornus supplies lifecycle and host-resource loading, not a game-specific job graph or network service. Keep handles/pointers out of round settings and checkpointable live state.

Practice has its own random stream. The host allocates one live seed when opening a new round; practice loops, configuration edits and roster reconciliation do not consume playlist randomness.

Choose practice explicitly in `LC_GAME`:

* `LC_NO_PRACTICE`: instructions and configuration only.
* `LC_GAME_PRACTICE`: the existing `step`/`draw` loop with `round.practice=true`, automatically reset after a result. Simulation and its result timer pause while the tutorial owns input. The host clears state, input, random stream and effects before real play. Practice never publishes scores, achievements, highlights or cinematic history.
* `LC_CUSTOM_PRACTICE`: host-allocated, zeroed `state_size` and separate `begin`, `step`, `draw`, `end` callbacks. This supports a small controls exercise, a 2D dance panel or a different simulation. Draw returns an `LcScene` and optional `LcPresentationOverlay`; the latter supports normalized text, image and rectangle elements. Custom practice is not in the live rewind buffer.

An optional `LcGame.ready(context, custom_practice, reason, capacity)` performs the final Start check after independent preparation and required resources are ready. Use it for configuration/exercise graduation requirements; use `LcGame.preparation` for loading. It runs before allocating presentation state or discarding practice, and its reason appears in the tutorial. The second argument is always a successfully begun custom practice instance, or NULL for ordinary/no practice. If custom-practice allocation fails, focus and readiness stay blocked; Start retries creation before invoking readiness. A changed configuration action returning `LC_RESTART_PRACTICE` can also retry, but ordinary tutorial ticks do not retry a failed allocation. A failed presentation allocation preserves the exercise for retry. Read configuration from the context; no live state has been initialized yet.

The practice area uses the existing world renderer, fitted into an embedded viewport with preserved aspect and remapped pointer picking. It is one scene, not a second independent renderer. Click **Try controls** or the viewport to capture controls. Esc releases focus and clears held actions. Tab does the same unless the game binds it. Declaring an action bound to Enter gives it to focused practice and live play; Enter starts a round only when tutorial navigation owns it. The Start button remains available. Game practice retains live rewind; custom practice owns its own state lifetime. Both paths consume action edges and pointer deltas once per tick. `context.surface` reports the current surface width, height and aspect, including after a window resize. Cinematics and briefings use the full window surface; practice uses the embedded surface. Normalized overlays cover the same surface, including on 4:3 and ultrawide windows. Items may cross its edges: the host clips rectangles, text and images to the surface, preserving image sampling and text layout. Custom reticles use the same surface as pointer input: the embedded practice viewport or full live world, independently of the navigation safe area. Practice reticles are clipped to their viewport. Render-only redraws reuse solved practice fragments and floor marks without advancing physics.

Custom practice receives the same `LcInput` snapshot returned by `lc_input(round)` in live rules. `active` is true while the game owns input. Custom practice callbacks continue while inactive so loading or idle previews can animate; gate player actions and scoring on `input->active`. Shared cosmetic physics also continues while custom practice is inactive, so physical exercises should keep their simulation clock advancing; input inactivity is not a full scene pause. Ordinary practice pauses its simulation while inactive. Focus loss clears held actions and transient input; recapturing controls resumes without restarting practice. An invalid initial settings/binding declaration blocks practice callbacks and Start. During custom practice callbacks, shared character controls and cameras borrow the same solved physics as ordinary practice, including when the exercise owns its own `LcRound` snapshot. That borrowed context ends when the callback returns.

`input.pointer.x/y` are normalized from the top-left of the displayed surface. They may leave `[0,1]`; `inside` is false before the first pointer location, outside the surface or after window focus loss. `dx/dy` are window-pixel motion and `wheel` is scroll steps, positive up. These deltas accumulate between ticks and clear after consumption. Position is retained and remapped after resizing. `yaw/pitch` retain the manifest-selected look policy. Live `LcRound.pointer` and `inputActive` expose the same values for games using round fields directly.

### Game-defined actions

The optional `bindings(context, out)` callback declares up to 32 semantic actions. Each has a stable ID, one bit in `LcInput`, and up to three physical bindings. Use uppercase ASCII letters/digits, `[`/`]` and the portable `LC_KEY_*` values (including Tab, F1–F12 and side-specific modifiers); no SDL or engine types enter game code. The host validates unique IDs, bits and physical keys. An empty map uses the existing shared character/action bindings and the user's profile remaps.

```c
static void bindings(const LcPregameContext *c, LcBindings *out) {
    (void)c;
    lc_bind(out, "send", ACTION, LC_KEY_SPACE, LC_KEY_ENTER);
    lc_bind(out, "left", LEFT, 'A', LC_KEY_LEFT);
}
```

Use `{send}` in a guide control's `binding` field to show these exact effective bindings. Practice and live play receive the same action bits through `lc_input`; alternative keys count as one held action until the last accepted key is released. Only presses admitted by gameplay routing contribute to held actions. UI-captured keys/buttons and clicks rejected by the scene never become held through an alternative key or rewind. Releases retire admitted keys even when navigation consumes the event. Resolve per-player or per-round key layouts from `context.local`, stable roster identity, seed and settings. The map is frozen during play. `LC_KEY_SHIFT`, `LC_KEY_CONTROL` and `LC_KEY_ALT` accept either side and remain held until both are released. Use side-specific values when the sides have distinct meanings; overlapping declarations are rejected. Escape and Backspace remain host navigation/rewind keys. Tab belongs to focused gameplay when bound. Custom action declarations own their bindings; an empty map uses the generic profile mapping. Prompts resolve only actions in the active map; unknown tokens remain literal, and HUD hints omit unbound actions. With `input.look="drag"`, RMB belongs to the camera: conflicting custom bindings are rejected before changing settings or input. Put the action description in the tutorial control block; bindings only declare identity, action bit and keys.

Declare `cinematic.policy` in the manifest (`none` or `first_per_session`) and match it in `LcGame.cinematic`. An opted-in presentation implements `timing(context)` and `draw`; `state_size`, `begin`, `step` and `end` are optional. A no-intro game can still implement a required briefing. `context` includes stable session/round IDs, seed, settings, local slot, roster names/colors/human status and reduced motion. Games should use the latter to replace camera travel with a stable shot.

```c
static LcPregameTiming timing(const LcPregameContext *c) {
    LcPregameTiming t = lc_pregame_timing(c->count * 2.0f, 4);
    // Sequential by default; repeat/Skip overlaps the four-second briefing.
    t.repeat_countdown_at = 1;
    return t;
}
```

`lc_pregame_timing(cinematic, briefing)` sets both countdown markers to `-1`; start with it unless intentionally overlapping. The sequence is tutorial → optional cinematic → required briefing → gameplay, with a host-owned three-second countdown. `countdown_at` is relative to the start of the full cinematic. `repeat_countdown_at` is relative to briefing start and applies both on repeat appearances and immediately after a successful Skip. A value of `-1` starts countdown after all presentation on that path. For a ten-second introduction that overlaps the last three seconds, use `{.cinematic=10, .countdown_at=7, .repeat_countdown_at=0}`. Gameplay waits for the entire cinematic/briefing and countdown to finish, allowing a protected transition tail after the countdown. Required briefings are retained on every path; authored cinematic content never becomes mandatory merely to overlap a countdown. Durations must be finite and within 0–600 seconds. The game never writes the phase, countdown or skip state.

Callbacks receive `LcPresentationTime`: phase-local nonnegative `elapsed`, `previous`, `duration` and `dt`. Emit one-shot cues using `lc_presentation_crossed(time, marker)`. Render from the presentation's disposable state; never advance live rules to drive an intro. Host entry/exit calls `begin`/`end` for the cinematic and briefing separately, even for nonempty phases shorter than one fixed tick. A completed phase receives its final `step`/`draw` sample at `duration` before `end`, so markers near its end are not lost. A skipped or aborted phase is not advanced to its end. `end` identifies completed, skipped or aborted phases. It cancels outstanding one-shot phase cues and releases state on exit. Managed audio tracks retain their timeline across natural phase boundaries; Skip and abort stop them. Presentation overlays stay out of gameplay replay frames. The old `introSeconds` and negative gameplay clock convention are removed.

### Scene actors and presentation physics

Set `LcGame.actor_capacity` when a scene needs more characters than the participant roster. Zero retains the roster-sized default. Licornus prepares `max(participants, actor_capacity)` shared wardrobe actors, bounded by `LC_PLAYERS` (currently 20 total scene slots). Extra slots receive stable host wardrobe variations and colors; they do not become players, voters, score entries or nameplate subjects. A scene only renders slots supplied by `lc_actor` / `lc_character_draw`, so reserving capacity does not populate gameplay with NPCs. The same reservation works for practice, cinematics and live scenes. Actor capacity is not an additional player limit or a promise of 20 participants plus 20 NPCs.

Dawnstone Keep reserves five actors for its independent introduction while the live roster can have two participants. Its intro initializes and draws from a private copy of `context.round_info` with a cast count of five. Never change the host's participant count to obtain visual slots. Keep NPC simulation in the presentation's own state and use individual shared character controls or a private roster snapshot as needed.

Cinematics and required briefings support the existing `lc_fall`, `lc_detach`, `lc_recover`, character control and camera APIs. The host supplies the previous solved pose during step/draw, advances cosmetic physics on the fixed presentation clock, and republishes solved fragments/marks on redraw without stepping. The live round clock stays stopped. Pause freezes both presentation and physics. Completing, skipping or aborting a phase clears its bodies, branches and marks before the next phase; a required briefing starts a fresh physical scene. Live play starts from its independently initialized rules. Use `LcPresentationTime` for authored timing; `context.round_info` is the pending live snapshot, not the cinematic clock.

Shared Skip/Pause/countdown controls are composed above authored overlays. A full-screen image or opaque role reveal cannot hide the applicable host control. Presentation memory is allocated only when an optional cinematic or required briefing actually runs; a consumed opening without a briefing uses the ordinary countdown without allocating an instance.

Rebuild native packages for the extended `LcGame` declaration. No compatibility adapter is provided; the host validates the game structure size.

**Skip is a strict-majority vote:** floor(connected human participants / 2) + 1. Bots and spectators are excluded. Each stable participant ID has one vote; round/session stamps reject stale votes. Departures update the denominator and remove departed votes. Skip ends only the optional cinematic; the required briefing and countdown still run. Offline play has one local human plus bots, so one local vote passes. Online Quick Tap uses the same vote policy through the shared coordinator; see [online play](online.md).

Cinematic history is keyed by stable game ID for the current session. Completion, a successful skip, or beginning real play consumes the first appearance. Aborting an unfinished cinematic permits a retry. Repeat round and returning to the selector preserve history; Home, a new Party series and champion **Play again** reset it. Catalog refresh preserves history. Practice never consumes an intro. See Quick Tap and Dawnstone Keep for migrated 3D intros, and `tests/fixtures/preparation_fixture` for custom 2D practice, configuration and a required role reveal.

## Assets

Use stable, case-sensitive IDs. A leaf name has up to 31 ASCII letters, digits or underscores. Face IDs start with a lowercase letter and accept lowercase letters, digits, underscores and hyphens. Declare necessary items in `requires.assets` and extras in `optionalAssets`. Declare only features used by the game. Current features are `humanoid.hands`, `race_movement`, `sprint` and `trails`. Their rules and collision policy remain game code.

| Manifest ID | File or lookup |
| --- | --- |
| `characters.humanoid` | The host's `assets/characters/humanoid.glb` with both articulated hands |
| `faces.focused` | Shared expression on both fits of the humanoid head |
| `animations.idle` | Shared motion named `idle` in the built humanoid GLB |
| `local.button_press` | Game's `assets/animations/button_press.clip` |
| `sharedProps.weapons` | Host `assets/weapons.glb`, when supplied |
| `props.ion` | Game's `assets/ion.glb` |
| `effects.blood` | Shared `assets/effects/blood.png` for ground stains and cuts |
| `effects.warning` | Shared `assets/effects/warning.png` for projected hazard rings, generated by `tools/warning.py` |
| `sound.impact` | Game's `assets/audio/impact.wav` followed by the shared audio directory |

Use `requires.parts` for indispensable GLB node names, for example `["base","cap"]`. Up to 32 names can resolve across the game's declared prop libraries. Both packaging and activation check the actual library. A missing required part warns in development and fails that game in release. The optional `.glb.parts` browser index contains names and bounds for Studio. Delete it after manually replacing a library or rebuild the package. Loose files and old packages still open through the normal decoder.

Use the leaf name for actor clips. Up to 48 clip names must be distinct. Call `lc_prop` with a GLB node name. Up to eight declared part libraries are searched in order. A full scene refuses additional boxes or props. An unavailable part or actor clip is skipped with a bounded, once-per-name diagnostic. The checker decodes required WAV files even on systems without a mixer. Local sounds take precedence over shared sounds. The current limits are 768 boxes, 128 props and 96 explicitly declared effects. Controller defaults have separate capacity. Both immediate and delayed requests resolve the same local override or shared sound. `assets/cover.r8` is an optional 192×108 single-channel screenshot. The game folder may also supply `assets/audio/music.ogg` and `assets/audio/action.wav`. Packaging copies declared local files and those conventional extras. Include game-specific sound credits in `assets/audio/CREDITS.md` to package them.

## Online game declarations

Quick Tap is the complete example. Games still include only `<licornus/game.h>`;
they do not open sessions, serialize packets, synchronize clocks or receive
network callbacks. Declare the fields needed by `draw` in `LcNetwork.groups`,
declare the input action mask, and bump `network.revision` when rules or field
meanings change. Package versions and the effect dictionary are also checked.
Use the optional `.network.guest_stats` callback to format result columns from the replicated state. The authority runs the rules and determines the outcome.
Set `.network.playable = true` only after the complete guest view is supported.
A declaration such as Tag's can remain available for development without opting
into the app's online runner.

Licornus supplies the compact clock/results fields and combines them with a
shared singleton when space permits. Fixed pool indices and packet timestamps
are reused from Fieldwork metadata. Games do not declare duplicate clocks,
round IDs or winner fields, or implement their own packing for these services.

The shared coordinator calls live `initialize` and `step` only on the authority.
Guests begin with zeroed state and receive explicit fields; private RNG, bot
thinking and padding remain local. `draw` must work without running live rules
on a guest. Use `round.localPlayer` for the local charge display, camera and HUD,
and `lc_player_input` / `lc_player_bot` for rule inputs. A simulation slot stays
fixed for a round; use `LcParticipant.id` for identity across rematches, where
departures may cause slot compaction.

Continue calling `lc_sound` with installed asset IDs. Licornus converts those
cues to compact dictionary IDs, rejects stale rounds, deduplicates and expires
them on guests. Author visual effects from replicated events/deadlines and the
shared clock. Scenes, audio samples, geometry and skeletons are never replicated.
The ordinary cinematic callbacks run locally using the shared initial seed and
phase timeline, including majority Skip and the host countdown.

The current complete online path supports Quick Tap's pure rules, field-driven
presentation and standard loading. Shared movement prediction, networked
physics, custom preparation/practice synchronization and arbitrary game changes
remain future work. Do not opt in a game that depends on those services yet.
See [online setup](online.md) and [multiplayer design](multiplayer.md) for the
implemented boundaries and tests.

## Shared controls and presentation

The host runs `step`, consumes round sounds, advances time, clears input edges and hits, then draws a fresh scene. Record `lc_event_tick(r)` when an event occurs in simulation. In `draw`, check `lc_event_now(r, stamp)` before adding a burst. Repeated draws describe the same frame. Only a completed simulation step submits audio. Highlights store the scene and any solved fall poses so seeking never calls the game to reapply a hit.

Use `lc_item(s, label, actions, ready)` for the item prompt. The host resolves a bound key and suppresses the instruction while unavailable. Pass the actual action to `lc_ability`. Use `lc_meter` for progress, `lc_vitality` for a labeled status bar and `lc_reticle(s, x, y)` for a normalized position measured from the top left. Older modules that set only the reticle flag retain their existing aim point.

Declare `input.startHeld` and set `bindings->startHeld` to the action bits that may carry over from the countdown. Only bound keyboard actions held through Go are admitted. They set `held` without a new press. Leave the mask zero for timing games.

The optional top-level `input` object separates pointer look from actions. For example, Playground uses `{"look":"drag","primary":"throw","shift":"sprint"}`. Right drag controls the view, left click requests a shove, and Shift tackles. Use `look` values `off`, `free` for accumulated aim, `drag` for accumulated right drag, or `delta` for motion cleared after each step. Right drag reserves the secondary button.

Map `primary`, `secondary`, `middle`, `shift` and `block` to `action`, `throw`, `recall`, `boost`, `guard`, `sprint` or `none`. Unspecified shortcuts in an explicit map are disabled. Keyboard actions remain available. Without an input object, the host uses legacy mouse-aim and sprint defaults. Use binding tokens such as `{action}`, `{primary}`, `{secondary}`, `{sprint}` and `{block}` in the controls text to display active bindings.

Use `lc_crossed` for the tick containing an event, `lc_cooldown` to reserve a cue interval, `lc_take` for non-repeating choices with a zero-initialized history, and `lc_shuffle` for a seeded permutation. Keep presentation randomness on a separate stream. `LcXZ` uses world X and Z. `lc_sweep` takes a relative starting displacement and relative travel, returning the nearest distance and optionally a fraction along the tick. `lc_reflect` expects a unit normal. Use `lc_grid`, `lc_band`, `lc_ring` and `lc_smooth` for common presentation.

Opt into the following features by setting scene fields in `draw`. Each frame starts at zero. New SDK builds check the host scene size before accepting a package.

* Set `nameplates` to label visible actors with player names and colors. Licornus handles projection and overlap. Declare `scene.labelFade` and set `nameplateFadeDistance` in world units for translucent labels that fade with distance from the camera.
* Declare `animation.blend` and call `lc_blend_actor(scene, seat, clip, time, weight)` after submitting the primary actor. Declare both clips. The host blends joint poses at the same world transform and keeps the primary pose if the second sample fails.
* Declare `scene.groundWarning` and the `effects.warning` asset to show a timed hazard. Register the floor with `lc_ground_marks`, then call `lc_ground_warning(scene, center, radius, remaining, color)` each frame. The outer ring stays at the blast radius in metres. The inner ring shrinks as the remaining fraction drops from 1 to 0. The scene supports one active warning, including on floors without blood effects.
* Declare `canvas.sectors` and use `plotSectors` to repeat strokes around the board center. Use 2 to 32 sectors and keep the expanded stroke count within `LC_RADIAL_LIMIT`.
* Set `orthoHeight` to the vertical extent in world units for an orthographic camera. Keep zero for perspective. Set `blackStage` to use the indoor stage lighting setup.
* Use `lc_radial_prop` for a centered circular prop whose diameter scales with the lobby size while its height stays fixed. Supply `clickCenter` and a positive `clickRadius` to restrict primary clicks in live play to a horizontal disk. Practice and keyboard play remain unrestricted.
* Call `lc_charges` with the current charge count, maximum and next-charge fraction for a segmented display. Use `lc_meter` for shared progress.

## Facial expressions

Use `lc_actor` as usual. The shared head uses `normal` by default. For a reaction, add `"faces.focused"` to `optionalAssets` and call `lc_face(scene, slot, "focused")` after placing the actor on each frame that should show the expression. The host records this selection with the scene. The game decides when the reaction happens. It never loads a texture or updates a material.

Browse the available IDs in **Model Studio → Faces** or `assets/characters/faces` inside `app/assets.zip`. File stems are case-sensitive. For example, `closed-smile.png` maps to `faces.closed-smile` and the call `lc_face(scene, slot, "closed-smile")`. `_stubble.png` is a wardrobe mask. Declare only the expressions you use, up to 29 per game. Undeclared and missing optional expressions resolve to the neutral face. Missing required faces prevent a release from shipping or the affected installed game from starting.

### Player logos

When the local player equips an emblem, the wardrobe projects it onto the chest automatically. Call `lc_prop_logo` after a group of co-located parts to put it on the rear of a vehicle instead. The first argument after the scene is the index of the first part in this group. The center and full size and depth are measured in prop-local units. Use positive extents. The local rear points along −Z.

```c
unsigned first = scene->props;
lc_prop(scene, "body", x, y, z, yaw, 1, paint);
lc_prop(scene, "trim", x, y, z, yaw, 1, metal);
lc_prop_logo(scene, first, (LcVec){0, .72f, -1.23f}, .35f, .42f);
```

Call it once per scene for the local player's vehicle. The host handles tile selection, dyes, size, projection and replay. See `games/neon_rash/game.c` for a complete example. Rebuild modules against ABI 7; the loader validates the matching scene capacity.

## Independent animation files

Author shared clips in `assets/animations/` and game-specific clips in `games/<id>/assets/animations/`. The filename stem is the runtime ID. Each build starts with the original humanoid and bakes the validated shared clips in filename order. Removing a source removes that animation on the next build. Development builds also keep the loose shared files for iteration. A packaged host loads the shared keys from the GLB and binds them to each fitted avatar. Both builds keep game-owned animations as separate files.

Declare shared clips as `animations.<name>` and game clips as `local.<name>`. Package validation checks shared IDs against the target app's GLB. Extract `app/assets.zip` into a temporary directory and run `sdk/check <directory>/assets/characters/humanoid.glb --animations` to list them. An installed game's own clip always resolves inside its package, even if a shared clip has the same name.

Declare `animations.walk` and pass `"walk"` to `lc_actor`. Licornus selects `walk_f` for the female body and falls back to `walk` if the variant is unavailable. The host binds the variant for each avatar, including bots, without using another manifest slot. Declare `animations.walk_f` explicitly only to request it by name. Game-owned clips such as `local.walk` keep their own motion.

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

Author rotation and translation tracks with the same sample count and duration. Cycles repeat their first pose at the end. Non-looping actions should settle into the stance they return to. Static hand poses intentionally use one sample. Model Studio preserves both channel types when merging a GLB. View final uses Fieldwork’s 30 Hz playback. The host and Studio's source view retain the original key counts and timing.

The host resolves names against the loaded rig and checks each required parent. Track order, joint indices and unrelated additions are immaterial. The same validator runs in the native build tool and on first activation of a newly loaded package. Bundled clips rely on their build validation. Cheap lookup, pose and lifetime checks still apply. In development, incompatible clips are dropped with diagnostics. A required incompatibility blocks release packaging or disables that installed game in a release. Fix the source clip and rebuild or refresh. No shared binary edits or automatic retargeting are involved.

## Shared services

Use `LcRound.held` for continuous input and `pressed` or `released` for transitions. A tap can set both during one tick. Multiple bindings for one action produce one press and one final release. Device keys, rebind conflicts, focus, pointer capture and offline pause belong in the host. A game must never pause the engine or maintain its own device map.

Submit props by declared name and finish. The host groups compatible instances and isolates personalized projections. Reuse the shared wardrobe. Model Studio, the host and the games share independent clips through the same rig. Clips keep their own files even when you export a merged GLB.

The exported checker and the catalog use the same metadata parser. To diagnose a package, run `sdk/check installed/example/game.json --manifest example linux-x64` with matching paths. Omit the platform for a source manifest. Declare each asset once across required and optional lists. Local and shared clips cannot have the same short name. Validation of clip data is separate from metadata checks.

## Review before merging

1. Include deterministic rule tests in `tests.c` beside `game.c`. Define a local `LC_ENTRY` and include `"game.c"` as the other examples do. Exercise practice, normal play, a draw or timeout, bot decisions, the award and an unusual edge case.
2. Check the header and sibling implementations for repetition. When a second game needs a behavior, move it into Licornus, update both callers, add shared coverage and document the small new operation. Keep art and rules specific to a single game inside its folder.
3. Validate the package with the target app. Remove the game, rebuild and make sure other games and old saves work. Run `zig build test-conformance -Doptimize=ReleaseFast -Drender` against a native release. This suite derives the lineup from manifests and exercises installed runtime compatibility. Use offscreen tests. The repository's `tests/discovery.zig` demonstrates this workflow in disposable copies.

## Overhead boards and repeated scenery

Set `scene->boardView` to keep the status panel in the side margin and disable cast shadows and distance fog. Use `lc_player_label(scene, seat, position)` for a named marble, pawn or vehicle. This reserves the seat's actor slot for the anchor. A game with no humanoid model, clips, faces or skin hits can skip the wardrobe entirely.

For a circular stage, remember `unsigned first = scene->boxes`, submit one sector with normal box helpers and call `lc_radial_copies(scene, first, sectors)` before drawing anything else. It returns false for invalid ranges, counts outside 2–32, more than 6,144 instances or a second group in the same scene. The count includes the original. Replays store the source sector. Collisions and any sector-specific gameplay stay in the game.

Use `python3 tools/gamejam.py games/ball_race /path/to/GameJam2026` to refresh a port's cover, tutorial image and optional audio from its media.json and sounds.json. Paths in media.json are relative to the original Assets directory.

## Screen-space games

Use the scene's `canvas` for an in-world scoreboard or a whole board. `lc_panel`, `lc_line`, `lc_text`, `lc_name` and `lc_image` accept 1280 × 720 logical coordinates. `lc_over` tests the corresponding pointer rectangle in play and embedded practice. Each recorded frame owns up to 256 commands and 2048 bytes of strings. A full buffer drops the next command safely. Names resolve from the roster. Images come from the same 24 declared `images.*` slots as tutorial illustrations. Keep the top right corner free for Pause. See dating_sim for the complete flow.

Music defaults to the optional `assets/audio/music.ogg`. Games with phase changes can include `music1.ogg` through `music8.ogg` and set `r->music` to the desired number in simulation. Start numbered tracks at 1. Use LC_MUSIC_SILENT for a silent finish. The host decodes these optional tracks asynchronously after the initial sounds, then caches them until leaving the game. Use synchronized audio commands for timing-sensitive playback. They take priority over numbered background music. No mixer handle belongs in a game's state.

## Hand-held and joint-mounted props

`lc_attach(scene, seat, "RightHand", "part", offset, yaw, scale, tint)` places a declared prop in a named joint's local frame. It accepts the same height, tilt and quaternion overrides as lc_prop. The host uses the final animated or physics pose, including avatar scale. A missing or detached joint suppresses the prop. Author the grip with the motion and compute changing fill levels or other dimensions in the game. Beer Miles provides an example.

`lc_look_at` takes an eye, a focus point and vertical field of view in radians. Use `lc_segment` for a solid beam between two 3D points. For opaque FBX and OBJ geometry see tools/blender_parts.py. Generate game-specific motions alone with `animations.export(root, game=folder.name)`.

## Trapdoors and celebrations

`lc_trapdoor(s, x, z, outwardYaw, open)` draws the shared two-leaf pit relative to the actor. Supply a normalized opening fraction. The caller owns the timer and the seat's fall distance. `lc_confetti(s, x, z, seconds, rgb, sparks)` emits a timed burst. Both services are appended to Runtime 1. Door, fire and screams live in the shared audio library under door, flame and cry0 through cry11. See assets/audio/Elimination-Credits.md.

Use `lc_score_label(scene, seat, points)` to include an integer total in a player's nameplate. It works with both a scene actor and an explicit `lc_player_label` position and uses the same overlap handling.

## Scoring and flat artwork

Declare `round.stats` for result details. Use `lc_rank_progress(round, progress, winner)` to give higher scores a better place. Equal scores share a place unless a game has already resolved a winning tie. Pass -1 to rank without a tie break. The host owns the winner banner, badges and Party standings.

Call `lc_points(round, seat, value)` to populate a results column. `lc_leaders(round, eligibleMask)` returns every top-scoring eligible seat, including negative and tied scores. Use `lc_win` for a single winner or draw and `lc_share_win` to give each selected seat one win. Empty masks draw. Party Mode recognizes simultaneous champions. PachiPachi resolves ties as a draw and DoubleDBounce shares them.

For 2D art submitted through rigid parts, set boardView and a positive boardLight on the scene to use uniform ambient light. The default zero keeps regular stage lighting. `Library.shape_keys` exports up to four ordered position deltas. Assign their weights on the prop in draw.

Use `lc_limit(v, maximum)` for bounded movement or impulses in a plane. It preserves direction and returns zero for a nonpositive bound.

Use `lc_bind_movement(b)` in a game's bindings callback to map WASD and the arrow keys to the left, right, up and down actions (LEFT, RIGHT, BOOST and GUARD). For solid surfaces without atlas seams, `tools/parts.py` provides `cuboid`. Legacy FBX sources can be sampled offline with ufbx 0.0.13 and `tools/fbx_parts.py`. The helper duplicates UV seams consistently across sampled positions and generates normals. Use triangulated meshes or convex faces.

Use `lc_pregame_round(context)` when drawing a cinematic that shares gameplay drawing. The embedded `LcRoundInfo` is the original fixed-size input snapshot. Keeping its size stable preserves context offsets for previously installed games. Extend live round state only at the tail. Set `r->pointScale` for fractional results, e.g. 2 for scores in half points.

Use `lc_xz` and `lc_xyz` to switch between planar and spatial motion. `lc_vadd`, `lc_vsub`, `lc_vmul`, `lc_vdot`, `lc_vlength`, `lc_vunit` and `lc_vreflect` work on LcVec. `lc_aim` takes yaw and pitch in radians. Sphere, box and cylinder casts use offset from centre and full tick displacement. They return a contact fraction in [0,1] or 2 for a miss.

For dense 2D geometry, draw into `scene->plot` with `lc_stroke` before overlaying text and sprites via the canvas. Coordinates use the same logical board. An optional nonzero background fills the board. Each stroke holds endpoints, width, RGB, opacity and halo strength. Up to 1856 strokes are stored with the frame. Invalid, offscreen or excess strokes return false. Submit gameplay-critical lines first.

Require the `canvas.plot` feature before writing to the plot extension. `lc_rotate` uses yaw in radians, positive from +Z toward +X. The offscreen smoke capture accepts `LC_REVIEW_AUDIO=1` to check every declared cue was decoded, including optional effects.

### Aiming and results

`lc_ray(forward, verticalFov, aspect, pointer)` unprojects a normalised pointer into world space. `lc_cast_rounded_box` and `lc_cast_triangle` test a swept sphere against a centred axis-aligned box or a two-sided triangle. Both return the first fraction in [0,1], or 2 on a miss.

For multi-column recaps require the `round.stats` feature. Use `lc_stat(r, seat, 0, "Time (s)", "%.2f", seconds)` before declaring a winner. Columns 0–3 use short labels and formatted cells (11 and 15 bytes respectively). Column zero switches on the table in place of the single points column. `lc_place(r, seat, rank)` optionally orders rows by one-based place, preserving ties and putting unranked rows last. Placement never declares a winner. Party wins remain host-owned.

### First-person movement, lights, repeated props and audio

Set `input.look` to `captured` for a first-person game requiring unbounded mouse travel. Licornus owns mouse capture for live play and focused practice. Use `lc_player_intent` and `lc_character_step_solo` for a character that moves independently of other bodies, then apply arena boundaries. Use `lc_cast_capsule` with the relative displacement and the heights of the two sphere centres for swept contacts.

Require `props.copies` for up to 256 extra placements of simple, unattached prop geometry. After a successful `lc_prop`, retain its index and use `lc_prop_copy(s, index, position, yaw, pitch)` to share geometry, scale and tint. Copies have independent angles and no morph weights. `lc_prop_angles` adds local pitch and roll to the last ordinary prop. Set rollFirst for camera-local rotations. Use `lc_sunlight` with `scene.sun` to set a directional light and ambient colour. Board lighting takes precedence.

Use `lc_sound_at(r, id, position, nearDistance, farDistance)` with the `audio.spatial` feature to play a nearby sound relative to the scene camera. Coordinates and distances are in metres. Up to 16 requests per tick share the host's effects bus. Use `lc_sound` for UI and listener-local effects. An optional `loop_ms` array in media.json sets the import-time crossfade per supplied music track.

For tile games, require `canvas.sprites` and declare a square 512×512 image. Start the frame with `lc_sheet(scene, "sheet", background)` and use `lc_sprite(&scene->sprites, u, v, sw, sh, x, y, w, h, rgb, opacity)`. Sources use image pixels, destinations use 1280×720 canvas coordinates. Sprites draw in insertion order below the canvas. Up to LC_SPRITES quads share recording storage with the line plot. Choose one of these layers per frame. Use `lc_approach(value, target, maxDelta)` for a bounded step without overshoot.

Require `canvas.center` for `lc_center` and `lc_center_name`. They take the same bounds and color as the left-aligned versions. Use the supplied width for localization and long player names. `lc_vlerp` and `lc_hermite` interpolate scene positions. The Hermite call takes endpoint velocities per unit of track time, segment duration and normalized progress. In Python clip exporters, `motion.seated(height)` supplies the pelvis and legs for a seated pose.

### Background characters and repeated props

Declare `scene.extras` to draw up to 64 independently animated nonparticipants. Set `.actor_capacity` high enough to prepare the source wardrobe slots. Use `lc_extra(scene, source, position, yaw, scale, clip, seconds)` with a zero-based slot and a declared clip. Each sample is visual only. Extras share the source model and ordinary face, cost no player seats and have no physics or mounts. Check the return value and omit associated props on failure. See Frontline Arcade for a crowd using a dedicated slot.

Declare `props.copies` and start a zeroed `LcPropGroup` each draw for each distinct part, tint and scale. `lc_repeat` creates the template on first use, then submits transformed copies for that frame. For a perspective camera, `lc_project` returns visibility and 1280 by 720 canvas coordinates. Use `lc_ground_hit` with a ray and a fallback point for aiming over a plane at zero height.

### Ion equipment

Use `uniform.ion` for the shared suit and helmet and `sharedProps.ion_disc` for the shared disc. The default metal slots use graphite for Ion games. Custom swatches carry through previews and rounds. `lc_ion_wrist` binds the wearable to the right hand. `lc_ion_flight` evolves a free projectile with a remaining speed budget, `lc_ion_return` steers in the carrier's velocity frame, and each game owns its collision surfaces. `lc_segment_gap` measures the closest distance between two closed XZ segments, including a point and a segment.

### Moving sound sources and scene controls

Require `audio.loops` to submit `lc_loop_at(round, slot, id, position, near, far, gain, pitch)` each step. Use a stable slot below `LC_PLAYERS` per moving sound. The listener is the active camera. Gain ranges from 0 to 1 and pitch from 0.25 to 4. Omitting a slot fades the sound out. A sound ID or distance change restarts it. Declare sounds as usual. Playback handles stay in the host so a rewind can recreate the right mix.

For games with captured look, require `input.cursor` and call `lc_free_cursor(scene)` on each draw of a pointer-driven picker. For distance haze, require `scene.fog` and submit `lc_fog(scene, linearRgb, start, end, strength)` in world units. Use `lc_turn_toward` and `lc_wrap_angle` with radians. `lc_push_disk` resolves a disk in box-local coordinates and `lc_disk_exit` returns the movement fraction to a circular boundary.

### Balanced teams and presentation

`lc_teams(&teams, round, count)` deals the shuffled seats in order around the teams. Use `teams.side[seat]`, the zero-based `teams.slot[seat]`, `teams.size[team]` and `lc_share_win(round, teams.members[team])`. Keep roles, control of shared items and score rules inside the game.

Require `scene.sky` for a camera-centered inward-facing background. Call `lc_sky(scene, name, radius, tint)` after setting the camera. The host excludes this one prop from shadow casting, capture probes, picking and decals. For time-based overlays, save the canvas count before adding commands, then use `lc_canvas_fade(canvas, first, factor)` to fade that group.

For repeatable offscreen checks, `LC_REVIEW_STEPS` takes comma-separated `tick:held[:dx:dy:wheel]` samples. The mask uses the game's logical input bits. It persists to the next sample, and the host derives press and release edges. Mouse deltas and wheel apply once. For example, `LC_REVIEW_STEPS=0:8,90:1,390:0` holds forward for 90 steps, then Action for 300, then releases.

### World lighting and particles

The scene owns these effects for the current frame. Opt in via manifest features.

- `scene.lights` enables up to eight `lc_point_light` submissions. Colors are linear RGB. Reserve shadow casting for important lights.
- `scene.emission` enables `lc_emission` after a successful box or segment draw. This gives the geometry a glowing surface without blocking its own lights. Submit lights separately for illumination.
- `scene.bloom` enables `lc_bloom(scene, strength, threshold)`. The host restores its normal HDR settings when leaving the scene.
- `scene.particles` enables `lc_emit` with a seed, lifetime in seconds and a velocity vector. It shares the frame's 32 burst slots. Use `lc_burst` for the standard presets.
- `lc_project` supports both perspective and orthographic 16:9 views. Place the camera before projecting labels.

### Shared presentation for the playtest games

Declare each feature you use in `requires.features`. The host checks this before activating a native package.

- **Moving throws** use `animation.upperBody`. Submit the normal walk or run with `lc_actor`, then call `lc_upper_body(scene, seat, "serve", seconds, weight)`. This uses the secondary clip slot. The host resolves the spine and its descendants on the active rig, so the base stride and hips continue through the action. Keep the action clock separate from locomotion.
- **Tinted indicators** use `canvas.marker`. Give `lc_marker` the center, dimensions, RGB and byte opacity of a declared image. For an animated square sheet use `canvas.tile` and `lc_tile` with the top left, dimensions, grid width (2 to 16), zero-based row-major frame and opacity. Regenerate the current indicators with `python3 tools/hud_sprites.py` and pycairo.
- **Neon trim** uses `props.gain`. Call `lc_prop_gain` immediately after a successful `lc_prop` to scale its linear tint. For orthographic full-screen line boards, finish the plot with `lc_neon_plot` before adding HUD text. Require `canvas.plot`, `canvas.neon`, `scene.emission` and `scene.bloom`. The plot owns the view and uses the scene box budget for glow. Use `LC_FLUSH_ENDS` for connected segments whose rounded caps would overlap.
- **Static instances** use `props.scenery`. Set `.scenery` and `.sceneryCount` on the game descriptor to a table of up to 64 immutable `LcScenery` groups. Keep each group's declared part name and `LcPlacement` array alive for the module lifetime. The combined limit is 4,096 placements. Set `scene->scenery = true` on the frames where the batches should appear. Only this flag is recorded. Keep destructible objects separate. Tank Rumble's exporter shows how to leave non-uniform transforms in the level mesh.

### Client-side sand

Require `scene.sand` and `scene.sandEvents` for round and practice play. Use `games/frontline_arcade/game.c` for the short form and `games/dawnstone_keep/game.c` for sliding objects and wide blasts. Games supply the current tick’s contacts. Licornus keeps the accumulated surface on the client. Treat these commands as local presentation output and exclude them from gameplay replication.

1. Keep an `LcSand` for the patch and an `LcGait` per runner. Initialize the patch center and square width in metres, up to 500. A zero width disables the effect.
2. At the start of each fixed step call `lc_sand_begin(&sand, NULL)`. It preserves the patch geometry. Call `lc_sand_step` with the previous and current positions and the ground contact flag. Use `lc_imprint` for small impacts. Licornus adds drag marks from ragdolls and detached limbs.
3. During draw call `lc_sand_surface(scene, &sand, round->tick, 0, NULL)`. Repeat draws of a tick leave the surface unchanged. With default recovery the client retains up to 320 contacts. Require `scene.sandHistory` and supply a recovery time in seconds for up to 2,048 contacts. For explosions pass a pointer to the latest `LcSandBlast` with the impact location, radius and `lc_event_tick(round)` from the step. Two independent blast slots keep footsteps from erasing a crater. The depression spans up to four metres. The spray and optional `effects.impacts` scorch use the full blast radius.
4. For a shallow layer and object trails, require `scene.sandTracks`. Set `scene->sandCover` to the floor width, length, thickness and loose and packed sRGB colors. Keep an `LcSandTracks` for this tick, pass its address as the second argument of `lc_sand_begin`, and copy it to `scene->sandTracks` during draw. Call `lc_sand_stroke` for grounded XZ segments up to four metres. Use a stable slot from 1 to 255 per object or zero for independent marks. The client merges connected strokes, retaining up to 192 object and 192 solver strokes.

The host reconstructs the start of each highlight, then records only changes to contacts, blasts and strokes. The same code handles backward seeks and rewind branches. No game replay callback is required. Packages without `scene.sandEvents` can still submit assembled journals via the original SDK 6 layout. Cinematics that support arbitrary seeks should draw the surface for the requested time directly.

### Related games with a shared media collection

Declare a top-level `"mediaCollection": "fleet"` and require the feature `media.collections`. Use `bankImage.portrait` for `assets/collections/fleet/images/portrait.png` on the host and `bankSound.launch` for `assets/collections/fleet/audio/launch.wav`. Call `lc_image` or `lc_sound` with the short names. Local images, normal sound overrides and implicit character cues keep their existing lookup rules. Don't declare the same short image or cue name twice. Put optional tracks in the collection's audio directory as `music.ogg` or `music1.ogg` through `music8.ogg`. A local file takes priority for that slot.

Both build paths validate the same declarations and preserve image indices in the game's generated atlas. The SDK packager expects the host to supply the collection. Required media missing on a target host disables only the affected game. Use optionalAssets for effects that can be silent. Keep each variant's registration, rules specific to that mode, cover and instructions in its own game folder. The two VoidWars entries define `LC_WITH_VOID_WARS` before including `<licornus/game.h>` to reuse the optional sector module. Neither entry needs its sibling folder. The module compiles into each game, so changes specific to the sector require repackaging those two games. Common runtime services still come from the host.
