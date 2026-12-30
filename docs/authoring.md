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

Specify `--app path/to/app` for a different layout. On Linux, add `--windows` to produce a Windows package. Use a new output directory for each platform. The compiler sees only the public include directory, the game's files and standard C headers. There is no dependency on Fieldwork headers or a local engine checkout. Copy the resulting `first_press` directory into `app/installed`, then click the circular arrows at the top right of the Quick Play or Party Mode game selector. The host rejects conflicting IDs. Return Home before replacing the directory to release the loaded native module.

Only install trusted code. Native libraries share the process and its permissions. Manifest checks catch mistakes and incompatible data. A module containing arbitrary faulty C can still crash or corrupt the process.

## Contract

* Keep `id` identical to the folder and `LC_GAME.id`. Use a lowercase letter followed by up to 42 lowercase letters, digits or underscores. Keep it stable across releases.
* `manifestVersion` describes the file schema. `version` identifies the game release. `requires.licornusApi` identifies the exact SDK ABI. Version 1 supports 1–12 players. Use a narrow range if appropriate. The packager writes `platform` and builds `game.so` or `game.dll` with entry point `licornus_game`. The host checks platform, SDK, struct size, ID, state size and callbacks.
* `game.c` is the one translation unit. Put helper code in local headers. Give internal functions static linkage. Include only the SDK and standard headers. Do not add an engine include, copy a rig, load a file, create threads, or reach into another game.
* The host zeroes state for every practice and real round. Use at most 32 MiB of plain state. In `step`, use `tick`, `dt` and `lc_rand`. Slot zero is local. Keep bot decisions separate from the rules consuming them so future network input can follow the same path. Inputs include `held`, `pressed`, `released` and aim according to the manifest input map. The host resets the round after practice. Avoid external side effects.
* `draw` receives a fresh scene. It can run without advancing a tick. Leave simulation state alone. Return only values and asset IDs. All handles, clips, mixer voices and frame allocations belong to the host. Recording uses a fixed-size, pointer-free scene. A new persistent field in that scene increases the cost of every replay frame.
* Set `"preview": true` and supply `.preview` to draw an optional 3D preview. The host provides the saved character and orbit camera. Players cycle previews with **P** in Customize. Read `r->metal`, `r->logo` and `r->color`. Do not change the equipped outfit. The preview disappears with the game.

| Task | SDK operations |
| --- | --- |
| Finish once | `lc_win(round, slot)` or `lc_win(round, -2)` for a draw |
| Award a feat | `lc_badge` sets a bit per slot. SDK 1 has one named badge per game and one permanent unlock per local game ID. |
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
| `character.dismember` | `LC_DISMEMBER` | Cut limbs, inherit velocity and restrict injured characters |

Keep one `LcCharacter` in game state per player. Spawn at a world position on tick zero. Positive course distance maps to negative world Z. A game may narrow the mask for any participant. Use `lc_character_can(body, LC_THROW)` at item pickup and release so a missing arm pair or disabled ability takes effect. Shoving is independent of throwing. The game chooses the item and its trajectory.

Save these two files under `fps_sample` to try walking and jumping in first person with throwing disabled. Cross the stripe before the timer expires.

```json
{
  "manifestVersion": 1, "id": "fps_sample", "title": "First Steps", "version": "1.0.0",
  "instructions": "Cross the stripe in ten seconds.",
  "controls": "{boost}{left}{guard}{right} move    {action} jump    Mouse look",
  "min": 1, "max": 1, "distribution": "package",
  "input": {"look": "free"},
  "requires": {"licornusApi": 1, "features": ["character.move", "character.jump"]}
}
```

```c
#include <licornus/game.h>

static void step(void *state, LcRound *r) {
    LcCharacter *p = state;
    if (!r->tick) {
        *p = lc_character_spawn((LcVec){0}, r->capabilities);
        p->motor.facing = LC_FACE_LOOK;
        p->speed = 6;
    }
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

LC_GAME(.id="fps_sample", .state_size=sizeof(LcCharacter), .step=step, .draw=draw,
        .badge="", .description="")
```

**Movement and view** are independent. `LC_FACE_TRAVEL` turns toward motion. `LC_FACE_LOOK` follows each intent's look yaw while strafing or backpedaling. `LC_FACE_MANUAL` leaves yaw to the game. Tune `speed`, `motor.jumpSpeed`, `motor.gravity` and `motor.tackleSpeed` after spawning. Supply an explicit `LcIntent` for bot logic, world axes or custom controls. Direction fields `x` and `d` are normalized by the motor. The default local intent maps Action to jump or rise, Throw to shove, Sprint to tackle and Recall to a voluntary fall.

**Input ownership** starts with a copy from `lc_input(r)`. It carries held, pressed and released actions plus yaw and pitch. A bot can supply the same `LcInput` or a world-space `LcIntent`. For an item that shares a button with shove, take the press once using `bool use = holding && lc_take_press(&local, THROW | RECALL)`. Pass the remaining input to `lc_player_intent(local)` and use the same decision for detection and release. The round retains its original input.

**Multiplayer and hazards** use a temporary `LcRoster` per tick. Fill all body pointers and intents before calling `lc_characters_step` once. Null slots are absent. The roster borrows pointers only during the call. Keep it out of saved state. Each `contact[i].knocked` contains the target bits for that attacker. Simultaneous shoves and opposing tackles can fell both players. The nearest eligible shove target strictly inside 1.8 metres wins, with lower slot breaking exact ties.

**Contact without knockdown** uses `LcTouches hit` and one call to `lc_characters_touch(&team, r, eligibleMask, &hit)` in place of the normal step. The mask selects targets. Each row in `hit.shove[attacker]`, `hit.tackle[attacker]` and `hit.headOn[attacker]` is a set of target bits. Check `1u << target` and choose the outcome after the solver finishes. Omit the ragdoll and dismemberment capabilities for a game with no falls or cuts. When those capabilities are enabled, explicit fall requests and laser hits still work. Keep these temporary results out of the scene.

For a custom course, call `lc_character_control` for each participant. Set the corresponding `team.active` bit only when control succeeds and the game allows movement. Call `lc_characters_move` once. Inactive bodies can still block. Dawnstone uses this path for its guard, cover, items, obstacles and scoring. Use `lc_shove_target` for the same cone and reach, `lc_body_point` for deterministic region samples, and `lc_character_trip` or `lc_character_cut` for hazards. A cut returns false for a disabled or already absent region. The game decides whether a cut should cause a fall.

**Presentation** uses `lc_character_draw` for each slot or `lc_character_pose` with a temporary `LcPose` for a clip, phase, yaw, lift or fall impulse. Use `lc_character_ability` for a typed HUD state and recovery or tackle timing. `lc_floor(scene, 50)` creates a 50 metre decal receiver and grid before any other boxes. The game sets spawn points and boundaries.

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

Dawnstone tightens the pitch limit near intact cover and applies its own finish boundary and intro path. Playground switches profiles independently of its movement settings. For a different camera, use `lc_camera` directly or `lc_orbit` around a world point. Supply `orthoHeight` for an orthographic projection.

The original `lc_character_view` still accepts the compact `LcCamera` value with angular offsets. Its runtime slot and layout are unchanged. The profile services extend the runtime 1 table, so install the updated host before installing games compiled with this SDK.

### Native runtime compatibility

The game ABI and runtime both start at version 1. The packager writes `requires.runtime`, `runtimeBytes`, `sceneBytes` and `roundBytes` from the matching SDK checker. Leave these generated requirements out of source manifests. Discovery reports the requested and available sizes before loading code. Older packages without sizes retain the entry checks. A native package built with this SDK records `requires.runtime` and binds the host's service table when `LC_GAME` runs. The loader checks host, round, scene and service table sizes, the runtime version and each required function. A missing service or incompatible version disables only that game. Discovery reads metadata without executing game code.

Updating the host updates the controller, pose selection, cameras, timing, grid and ring services used by already installed runtime 1 games. Native game rules, pure math and inline scene writers stay in the package. Earlier SDK 1 binaries still load with their original compiled helpers. Rebuild them once with this SDK to adopt host services. Source using the old per-player movement calls must gather intents and switch to one roster call per tick.

Keep the prefix of `LcHost`, `LcRound` and `LcScene` stable. Keep `LcGame` and the layouts and signatures of runtime 1 value types fixed. Append services to `include/licornus/runtime.def` and implement them in `src/runtime.c`. A breaking change requires another runtime version and continued support for the old table to keep old games working. Host-side tests link `src/runtime.c` directly. The native package build links no engine or controller implementation.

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

Games choose their hazards and damage rules. The controller supplies movement and recovery. The host simulates a flat floor at y = 0 and other active ragdolls in the same scene. Course props and animated runners have no bodies in this cosmetic simulation. Collision results never decide wins or damage. See the shared character controller for launch velocities and Dawnstone Keep’s injury rules for target selection. Model Studio uses the same command and solver for its Laser tool.

### Ground decals and cuts

Declare `effects.blood` as an optional asset. Set `scene->bloodyCuts` for marks attached to the cut surfaces of hidden and separated regions. The host emits droplets, a trail and contact stains for physical cuts. After submitting a stationary ground prop, use `lc_ground_marks(scene, round->tick, NULL)` to receive the automatic marks. Pass your own mark ring in place of `NULL` to add more stamps.

Keep a zero-initialized `LcMarks` in round state. During step call `lc_mark` with the round tick, kind, ground contact, radius in metres and rotation in radians. The kinds are `LC_BLOOD_SPRAY`, `LC_BLOOD_DROPS` and `LC_BLOOD_POOL`. Immediately after a successful `lc_prop` for a stationary floor, call `lc_ground_marks(scene, round->tick, &state->marks)` on every draw. Only that prop receives the upward-facing projections.

The latest 128 stamps travel with the replay. They last up to 24 seconds, fading over the final four. Missing optional artwork disables the visuals and leaves the simulation intact.

### Timed effects and dialogue

Use `lc_sound` for immediate effects in `step`. For dialogue or delayed effects, emit `lc_cue(&scene->audio, "name", kind, delaySeconds)` once on the relevant tick. Declare `sound.name` as usual. A missing timed cue plays silently. The host accepts up to six cues per scene and holds up to 16 pending cues, with delays from zero to ten seconds. The delay runs on unpaused ticks. It can outlive a winning step, so a round can still end immediately. Skipping the opening, resetting the round or unloading the game cancels outstanding cues. Playback never resubmits recorded cues.

| Kind | Playback |
| --- | --- |
| `LC_EFFECT` | Mix with other effects. |
| `LC_VOICE` | Play a line if the speaker is free. |
| `LC_ANNOUNCEMENT` | Interrupt the current line. Use for signals and other essential calls. |

For decisions made in `step`, keep an `LcCues` in game state. Reset its `count` at the start of the step, add the cues, then copy it into `scene->audio` during draw. Dawnstone Keep uses a separate seed for voice takes to keep sound choices independent of gameplay. Its opening emits its own cues during negative time, so the disposable setup step stays silent.

### Rigid animated props

Use `lc_animated_prop` when the parts of a model move independently. Export the geometry in a common rest frame. Each `LcPartKey` stores a translation and a unit quaternion in XYZW order. Pass one evenly spaced track per part, a normalized phase, and the same world origin, facing and scale for each part. The helper interpolates the shortest rotation path, rejects invalid rotations and returns false on a full prop list. The host records the sampled transforms. The guard in `games/dawnstone_keep/export.py` and `courtyard.h` is a worked example. Character clips continue to use the shared humanoid rig.

Set `scene->minimalHud` to offer the race status panel on P instead of showing it continuously. A saved player binding takes priority. Practice keeps the panel visible. A short `scene->itemLabel` displays the right-click item reminder during play.

### Opening sequence

Set `scene->introSeconds` in the practice draw to opt into a skippable opening of up to ten seconds. The host prepares the scene with a disposable step at time zero. During the opening, draw reads a negative clock advancing to zero. The real round starts from fresh state with the original seed after countdown. Games without an opening retain the regular countdown.

The fields appended to `LcScene` keep earlier SDK 1 offsets intact. Native games built against this header need a host with the matching or larger scene size. Keep the `LC_GAME` entry guard.

## Assets

Use stable, case-sensitive IDs. A leaf name has up to 31 ASCII letters, digits or underscores. Face IDs start with a lowercase letter and accept lowercase letters, digits, underscores and hyphens. Declare necessary items in `requires.assets` and extras in `optionalAssets`. Declare only features used by the game. Current features are `humanoid.hands`, `race_movement`, `sprint` and `trails`. Their rules and collision policy remain game code.

| Manifest ID | File or lookup |
| --- | --- |
| `characters.humanoid` | The host's `assets/characters/humanoid.glb` with both articulated hands |
| `faces.focused` | Shared expression on both fits of the humanoid head |
| `animations.idle` | Shared `assets/animations/idle.clip` |
| `local.button_press` | Game's `assets/animations/button_press.clip` |
| `sharedProps.weapons` | Host `assets/weapons.glb`, when supplied |
| `props.ion` | Game's `assets/ion.glb` |
| `effects.blood` | Shared `assets/effects/blood.png` for ground stains and cuts |
| `sound.impact` | Game's `assets/audio/impact.wav` followed by the shared audio directory |

Use `requires.parts` for indispensable GLB node names, for example `["base","cap"]`. Up to 32 names can resolve across the game's declared prop libraries. Both packaging and activation check the actual library. A missing required part warns in development and fails that game in release. The optional `.glb.parts` browser index contains names and bounds for Studio. Delete it after manually replacing a library or rebuild the package. Loose files and old packages still open through the normal decoder.

Use the leaf name for actor clips. Up to 48 clip names must be distinct. Call `lc_prop` with a GLB node name. Up to eight declared part libraries are searched in order. A full scene refuses additional boxes or props. An unavailable part or actor clip is skipped with a bounded, once-per-name diagnostic. The checker decodes required WAV files even on systems without a mixer. Local sounds take precedence over shared sounds. The current limits are 768 boxes, 128 props and 48 explicitly declared effects. Controller defaults have separate capacity. Both immediate and delayed requests resolve the same local override or shared sound. `assets/cover.r8` is an optional 192×108 single-channel screenshot. The game folder may also supply `assets/audio/music.ogg` and `assets/audio/action.wav`. Packaging copies declared local files and those conventional extras. Include game-specific sound credits in `assets/audio/CREDITS.md` to package them.

## Shared controls and presentation

The host runs `step`, consumes round sounds, advances time, clears input edges and hits, then draws a fresh scene. Record `lc_event_tick(r)` when an event occurs in simulation. In `draw`, check `lc_event_now(r, stamp)` before adding a burst. Repeated draws describe the same frame. Only a completed simulation step submits audio. Highlights store the scene and any solved fall poses so seeking never calls the game to reapply a hit.

Use `lc_item(s, label, actions, ready)` for the item prompt. The host resolves a bound key and suppresses the instruction while unavailable. Pass the actual action to `lc_ability`. Use `lc_meter` for progress, `lc_vitality` for a labeled status bar and `lc_reticle(s, x, y)` for a normalized position measured from the top left. Older modules that set only the reticle flag retain their existing aim point.

The optional top-level `input` object separates pointer look from actions. For example, Playground uses `{"look":"drag","primary":"throw","shift":"sprint"}`. Right drag controls the view, left click requests a shove, and Shift tackles. Use `look` values `off`, `free` for accumulated aim, `drag` for accumulated right drag, or `delta` for motion cleared after each step. Right drag reserves the secondary button.

Map `primary`, `secondary`, `middle`, `shift` and `block` to `action`, `throw`, `recall`, `boost`, `guard`, `sprint` or `none`. Unspecified shortcuts in an explicit map are disabled. Keyboard actions remain available. Without an input object, the host uses legacy mouse-aim and sprint defaults. Use binding tokens such as `{action}`, `{primary}`, `{secondary}`, `{sprint}` and `{block}` in the controls text to display active bindings.

Use `lc_crossed` for the tick containing an event, `lc_cooldown` to reserve a cue interval, `lc_take` for non-repeating choices with a zero-initialized history, and `lc_shuffle` for a seeded permutation. Keep presentation randomness on a separate stream. `LcXZ` uses world X and Z. `lc_sweep` takes a relative starting displacement and relative travel, returning the nearest distance and optionally a fraction along the tick. `lc_reflect` expects a unit normal. Use `lc_grid`, `lc_band`, `lc_ring` and `lc_smooth` for common presentation.

Opt into the following features by setting scene fields in `draw`. Each frame starts at zero. New SDK builds check the host scene size before accepting a package.

* Set `nameplates` to label visible actors with player names and colors. Licornus handles projection and overlap.
* Set `orthoHeight` to the vertical extent in world units for an orthographic camera. Keep zero for perspective. Set `blackStage` to use the indoor stage lighting setup.
* Use `lc_radial_prop` for a centered circular prop whose diameter scales with the lobby size while its height stays fixed. Supply `clickCenter` and a positive `clickRadius` to restrict primary clicks in live play to a horizontal disk. Practice and keyboard play remain unrestricted.
* Call `lc_charges` with the current charge count, maximum and next-charge fraction for a segmented display. Use `lc_meter` for shared progress.

## Facial expressions

Use `lc_actor` as usual. The shared head uses `normal` by default. For a reaction, add `"faces.focused"` to `optionalAssets` and call `lc_face(scene, slot, "focused")` after placing the actor on each frame that should show the expression. The host records this selection with the scene. The game decides when the reaction happens. It never loads a texture or updates a material.

Browse the available IDs in **Model Studio → Faces** or `app/assets/characters/faces`. File stems are case-sensitive. For example, `closed-smile.png` maps to `faces.closed-smile` and the call `lc_face(scene, slot, "closed-smile")`. `_stubble.png` is a wardrobe mask. Declare only the expressions you use, up to 29 per game. Undeclared and missing optional expressions resolve to the neutral face. Missing required faces prevent a release from shipping or the affected installed game from starting.

### Player logos

When the local player equips an emblem, the wardrobe projects it onto the chest automatically. Call `lc_prop_logo` after a group of co-located parts to put it on the rear of a vehicle instead. The first argument after the scene is the index of the first part in this group. The center and full size and depth are measured in prop-local units. Use positive extents. The local rear points along −Z.

```c
unsigned first = scene->props;
lc_prop(scene, "body", x, y, z, yaw, 1, paint);
lc_prop(scene, "trim", x, y, z, yaw, 1, metal);
lc_prop_logo(scene, first, (LcVec){0, .72f, -1.23f}, .35f, .42f);
```

Call it once per scene for the local player's vehicle. The host handles tile selection, dyes, size, projection and replay. See `games/neon_rash/game.c` for a complete example. Existing SDK 1 modules retain their field offsets, including the older world-space anchor. Newly built modules require a host with sufficient scene capacity.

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

## Shared services

Use `LcRound.held` for continuous input and `pressed` or `released` for transitions. A tap can set both during one tick. Multiple bindings for one action produce one press and one final release. Device keys, rebind conflicts, focus, pointer capture and offline pause belong in the host. A game must never pause the engine or maintain its own device map.

Submit props by declared name and finish. The host groups compatible instances and isolates personalized projections. Reuse the shared wardrobe. Model Studio, the host and the games share independent clips through the same rig. Clips keep their own files even when you export a merged GLB.

The exported checker and the catalog use the same metadata parser. To diagnose a package, run `sdk/check installed/example/game.json --manifest example linux-x64` with matching paths. Omit the platform for a source manifest. Declare each asset once across required and optional lists. Local and shared clips cannot have the same short name. Validation of clip data is separate from metadata checks.

## Review before merging

1. Include deterministic rule tests in `tests.c` beside `game.c`. Define a local `LC_ENTRY` and include `"game.c"` as the other examples do. Exercise practice, normal play, a draw or timeout, bot decisions, the award and an unusual edge case.
2. Check the header and sibling implementations for repetition. When a second game needs a behavior, move it into Licornus, update both callers, add shared coverage and document the small new operation. Keep art and rules specific to a single game inside its folder.
3. Validate the package with the target app. Remove the game, rebuild and make sure other games and old saves work. Run `python3 tests/conformance.py --render` against a native release. This suite derives the lineup from manifests and exercises installed runtime compatibility. Use offscreen tests. The repository's `tests/discovery.py` demonstrates this workflow in disposable copies.
