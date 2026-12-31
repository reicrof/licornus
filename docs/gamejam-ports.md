# GameJam port notes

The reference is the supplied GameJam2026 checkout at ef3523b73. Ports target the local Licornus host with one human and bots, up to 12 seats. The 20-player Unity lobbies and network transport are outside this host configuration. Keep Fieldwork unchanged. Use this log for engine gaps, validation limits and work parked in named stashes. One Plane is excluded by request.

See [the playtest follow-up](playtest-plans.md) for subsequent changes to these games, the measurements and the remaining validation work.

## Scope and limits

The branch has 19 game commits. Quick Tap and the separately installed Neon Rash update existing entries. The other 17 are new. All selected games reached a playable release build. No blocked game needed a stash. The later playtest fixes use the [Fieldwork integration worktree](fieldwork-integration.md#reproducing-this-build) for list scrolling and surface overlays.

* The game picker includes the 18 bundled titles plus the existing Dawnstone Keep and Tag. Add Neon Rash from the matching package. The source build instructions and a control summary are in the [README](../README.md).
* The supplied Unity scripts, prefabs, recordings and reference stills are the comparison baseline. The release checks run on Linux with worker physics and offscreen Vulkan. Windows is cross-built and its archive layout checked on Linux. Native Windows input, graphics and audio still need a Windows playtest.
* The most visible differences are common humanoid outfits and poses, some camera framing, approximate material and particle effects, and local bot decisions. Each section records the important differences. Continuous simulation can diverge between compilers. Replay uses the host's recorded state.
* Treat the build as a private prototype. The provided project includes mature illustrations, third-party models, music, voices and effects. Keep the original notices and review rights before publishing.

## Release verification

The final Linux release passed the full offscreen suite, including both roster runs across all 21 entries, live rewind and replay, the three Party selection modes, profile persistence, Model Studio, recovery, native refresh and the 400-manifest scale test. Every round in the two roster runs produced replay frames. The separate SDK conformance, clean discovery and archive checks passed. Both app archives omit installed games by design.

For the independent-package check, start with a clean build tree containing no game folders. Build the release host, then run its exported `sdk/package` on each of the 19 game folders with `--app` pointing at that host and `--out` pointing at its empty `app/installed` directory. All 19 activated and finished rounds with `LC_BOTS=1` and `LC_BOTS=11`, bounded to each title's supported roster. The exported Linux SDK also cross-compiled all 19 individual Windows DLLs. These temporary checks leave the normal distribution layout unchanged.

## Comparing composed frames

With a release build, run the following from this worktree and replace the game ID and tick. The optional LC_REVIEW_ACTION variable presses Action every 12 ticks.

```sh
mkdir -p build/shots
FW_TEST_OFFSCREEN=1 SDL_AUDIO_DRIVER=dummy LC_REVIEW_GAME=quick_tap LC_BOTS=11 \
  LC_REVIEW_TICK=25 LC_CAPTURE_DIR="$PWD/build/shots" LICORNUS_PROFILE="$PWD/build/test.sav" \
  build/linux-x64-release/app/licornus --smoke
```

For a recap, add `LC_REVIEW_FAST=1 LC_REVIEW_RESULT=1` and set the tick past the end of the round. Use fast forward only for rules that do not depend on frame-by-frame physics. The RGBA filename includes the frame number, width and height. Compare with the corresponding PNG in GameJam2026/Assets/MinigameMedia/Screenshots. The frames exercise the real game camera, renderer, HUD and wardrobe. The Unity references are supplied source, assets and captures. Direct simultaneous Unity playtests have not been performed.

## Quick Tap

Reused the host's offscreen test path, timed events, wardrobe, camera, input and roster. The 75 ms strike, split trapdoor geometry, ordered falls and cry-dependent reveal belong to this stage. The humanoid press source remains editable at its original length. Gameplay maps its contact key onto 35 ms. The door dimensions and movement come from TrapdoorPit, the cap travel and effects from StageAssets. The reveal follows QuickTapEnding's actual last landing or recorded cry, including shorter two-player rounds. Regenerate the duration table if the twelve voice files change.

Checked charge exhaustion, timeout, winner locking, tap and scream timing, the last door at 12 players, the crown and the composed 12-player view. The pitch reaction uses the shared actor pose. Unity's legacy loose limb pivots and exact audio panning differ. The host uses a fresh seed each round and has no previous-target field for repeat suppression.

Review found that simultaneous contacts could recolor the cap in seat order. The accepted sequence now breaks the tie, covered by a two-seat test. Frame capture lives in the common host test runner. No game API or engine change was required.

## Ball Race

Reconstructed the 4 × 3 practice board and the live three-column sectors from BallRacePracticeActor and BallRaceMaze. Each match searches odd sizes from 7 to 15 rows for a clean 42-second route. The 60-second tiebreaker uses remaining corridor length with millimeter rounding. Balls pass through one another. The damage timer, moving scrapes, third-hit break, 1.25-second respawn, five-second repairs, 7-unit speed limit, acceleration, braking and impact push use the Unity values.

The course shares its 0.7-unit chords between drawing and fixed-step collision. Licornus handles radial instance expansion, labels, compact board presentation and skipping unused avatar loads. The imported project supplies the thumbnail, tutorial still, five PCM cues and Pixelated Peaks. Rebuild the sphere and media with games/ball_race/export.py and the source project path.

The generator uses the Licornus random stream, so a seed does not reproduce .NET's exact layout. The C solver uses segment contacts and a bounded velocity step in place of PhysX. Glass cracks rotate with actual travel over the sphere. The maze uses antialiased strokes expanded from one sector. The zap uses standard particles. Measured all roster sizes from 2 through 12 in rule tests, including timeout, restart, repair, practice and navigation. Checked full rounds with 1 and 11 bots and compared overhead captures to BallRace.png.

Review caught a boundary supplied visually by the next sector that also needs collision from the near side. A regression now checks both seams at every supported roster size. Raising the host instance capacity through the existing SDK resolved a 12-seat overflow. The procedural maze and tiebreaker remain game rules. The generic media importer, label anchors and cyclic scenery are host tools. No Fieldwork files changed.

## A Date With Her

Use `python3 games/dating_sim/export.py /path/to/GameJam2026` to regenerate the 12 questions, 96 choices, original adult illustrations, reactions, finish cues, and six music slots. This game retains the source game's mature content. Verify rights before distribution. The supplied screenshot omits all UI except the portrait. The other elements follow DatingSimBoard and its prefab.

The question board follows the Unity portrait, notebook and choice layout. Its interest list splits into two columns beyond six players. The original registry gives the date 90 seconds. A shared hidden preference mask, private two-question theme pairs, shuffled decks, notebook, streaks, two-second lockout and elimination feed into the swim. Hold Space while moving for a stamina-dependent boost. The four moving gates collide horizontally and vertically, racers separate softly, interest controls horizontal speed, and the finish follows the prefab's per-portrait coordinates over 2.25 seconds. The bots learn from their own notebook. A round with no survivors counts as a draw. Licornus displays Best Streak as its one round badge. Unity's extra recap columns, live music pitch ramp and UI Toolkit tissue shader are absent.

Tests cover 127 deals, pointer and keyboard selection, streaks, lockout, moving gates, boost, finish delay, and one- and eleven-bot matches. Use LC_REVIEW_FAST=1 with the capture recipe above for late board screens. That switch advances rules without intermediate renders or physics and is unsuitable for shots that depend on a ragdoll.

Review of the 12-seat capture revealed overlapping names at crowded gates. The shared label reservation routine now handles this for both world-space and board games. Drawing, input hit tests, music selection and sprite packing stay in Licornus. The question bank, portrait transitions and swim solver stay local.

## Beer Miles

Reimport with `python3 games/beer_miles/export.py /path/to/GameJam2026` using Blender, Pillow and FFmpeg. The source includes the Back Bay FBX, 134 spectator locations and atlas, Sugamo pint OBJ, race soundtrack and gulp, fountain, splash and wet-step recordings. Six independent motions fit the glass to the common avatar, including a carrying walk blended by speed. The start adds a spectator barrier and animated crowd behind the runners. The 3 s flyover, 0.55 s per lane, 2 s orbit, 55-degree lens, chase offsets, drink priority and 90 s deadline follow BeerMilesBoard and the registry. Use LC_REVIEW_INTRO=1 with LC_REVIEW_TICK=227 and LC_BOTS=2 for the lane sweep.

The simulation integrates acceleration and stopping distance, drinking after braking, digestion, both nausea penalties, reduced top speed, sight and hearing, wet soles and 32 footprints per lane. The original 500 meters occupy 40 world units. Farthest wins at timeout even with beer left. Drinking Master is the round badge.

Compared start, chase and drinking captures. The provided still is closer than the 2.8-unit front offset in ShowIntro. Kept the source camera path. The crowd uses four animated groups of cutouts from the original sprite sheet. Rigid parts require opaque geometry, so the glass uses the original handle and base with exposed liquid and foam. Nausea uses the avatar's hurt expression. Splashes use short jets and floor meshes. The green skin tint, transparent glass, per-spectator shader frames, animated shirt stains and spatial mixer would need more rendering or audio support. No engine changes made.

Ran individual tests for acceleration, speed cap, eight-second drink, 37-second sprint, braking, burps, sight and sound ranges, wet tracks and 28 complete 12-seat simulations. Played full headless host rounds with 1 and 11 bots.

Post-commit review moved the angled segment shared with Dawnstone into Licornus and verified the original laser pitch. The host samples each mounted actor once and rejects missing joints, severed regions and singular transforms before batching. The scene importer now sorts objects and quantizes normal noise, while the GLB writer embeds each texture once. The spectator prop dropped from 6.0 to 2.3 MiB. Rechecked Beer Miles and Dawnstone at both roster extremes.

## PachiPachi

A 3–12 seat table, 4-seat practice with retry and a scripted 13-second introduction. Selection includes yourself. Hold both responses to the same deadline, ignore repeated away moves, reject simultaneous inputs, and pass the turn to the receiver after a one-second pose hold. Time windows lose a tenth of a second per turn down to two seconds. The two-player neighbor has both roles. After 120 seconds the unique surviving high score wins, otherwise the round draws. Bots use the original editor harness's 400–800 ms delays and coin-flip reactions. Demonstration partners in practice always respond correctly.

Rebuild with `python3 games/pachi_pachi/export.py /path/to/GameJam2026`. The supplied assets include all eight voices and three cues per voice with PachiBoard's measured gains. The original music comes from the user-supplied project. Check recording rights before release. The four seated poses use the Licornus rig. Prompts and the table adapt to the current seat count. Licornus reports Top Hands as the round badge. Door, scream, smoke and fire use PachiTable's timings with the shared Quick Tap pit. The 3D pointer, crowd-free backdrop and seated hand poses use Licornus presentation.

Verified neighbor logic, button order, self-passes, points, simultaneous input, timeout ties, practice reset and perfect play with 3 through 12 seats. Compared the eight-seat circle and captured the instruction sequence separately. Ran the minimum and maximum host rosters, plus Quick Tap and the runtime conformance suite with rendering.

Review found a retry late in practice could inherit the original session's 120-second deadline. Each retry now starts a fresh clock. The shared nameplate renderer can show per-player point totals and preserves Unicode names. The neighbor and timer logic remains local to PachiPachi. Corrected the demonstration seating to show away and toward on the proper sides.

## DoubleDBounce

Reimport with `python3 games/double_d_bounce/export.py /path/to/GameJam2026`. The original two-dimensional artwork uses flat primitives, including the round player markers, and has no character rig. The exporter builds the cubic trampoline, heart, face, marker, bubble and background as named parts. Four morph targets keep the landing edge fixed while impact and lateral displacement change the lower contour. The supplied project contains the image, music, bounce, ring and gasp recordings. Verify rights before distribution.

The generator matches the source seed mixer, paired width and height, 24-slot ring and extra heart waves. The 60 Hz rule step uses the original 160 ms jump buffer, 120 ms compression interval, acceleration, bounded crowd shove, spring load, bubble drift and launch adjustment. README and ready text describe a three-second rescue delay and a helper. BounceSimulation, BouncePractice and the RescueIsImmediateAndRequiresLivingEligibleContact test implement immediate rescues and solo practice with a two-second reset. The port follows those executable references. Jumps use quiet and boosted samples in place of continuously ramping playback gain.

One point per full second alive, five per heart and 15 for no deaths. Lovable recognizes every top heart collector. All high scorers share round credit. Verified the four measured launch heights to within 0.005 units, negative and positive pairs, pickups, contact rescue, score bonuses, shared wins, twelve crowded runs, full roster extremes and offscreen captures.

Review moved velocity limiting into lc_limit for Ball Race and the spring simulation and checked short, clipped and negative bounds centrally. The vote screen keeps its compact win tally. Points and winner labels appear on results. Compared board exposure at tick 173 after tuning the background for the host's lighting.

## Lord of the Forest

Rebuild with `python3 games/lord_of_the_forest/export.py /path/to/GameJam2026` using ufbx 0.0.13 and ffmpeg. The exporter evaluates the legacy FBX clips on each Living Birds mesh and converts the rest, peck, two wing positions and death pose into a rigid part with four shapes. The canopy and rock meshes use Skyden's original palette. The acorn profiles follow ForestSeedArt. Game audio uses the five assigned recordings, seven calls and supplied background track.

Fixed-tick rules use the tuning asset for movement, diagonal speed, cover, attack cone, seed selection, meal interruption, flight latch, slams and tie breaking. The practice bots stay near the centre for repeated peck and slam drills. The live bots are specific to the local port. In Unity only people play the full match. Five feats contribute to the shared Forest honours badge. The host displays health as round points. Individual feat tooltips and Unity's detailed breakdown are outside the current result screen.

Matched the supplied starting frame with a 45-degree vertical lens and a slightly larger bird under the host renderer. The source prefab specifies 55 degrees. Occluding crowns cut away instead of using Unity's gradual transparency. Exact per-instance alpha on textured parts, continuous FBX deformation and 3D audio panning are deferred. The two quality tiers use the same species texture here. Rule tests include the last possible eating tick, trading lethal pecks, actual health, cover, recharge, flight controls, exact push distance and 2–12 seats. Captured opening and combat frames offscreen.

The larger animation library exposed a Model Studio smoke test that clicked merge rows without scrolling to them. The test now uses the Studio scroll action for both fixture clips. Verified the controller, both earlier consumers of the new movement binding helper and the complete Studio smoke test.

Review replaced a duplicate mouse-relative motion transform with lc_character_input and checked diagonals at 90 degrees. Flight, cylindrical clearance and feeding remain local. Dawn's blockers are wall openings with material and damage states, so substituting the forest's cylinder test there would be incorrect. Added early flight recharge feedback and made the Studio test scroll only when needed.

The sanitizer run and Zig rule checks passed. In the 11-seat bot test GCC with the system math library completed in 795 ticks and Zig in 610. These continuous simulations support host-side replay. Cross-toolchain lockstep is unverified.

## Ultimatron - Disc Arena

The active Unity mode is a 90 second points match. One disc per runner, five second charge, bank shots, changing deflection credit, blocked recalls, expanding shields on flips, double jumps, buffered cartwheels, swept clashes with half credit, ten second revivals and two seconds of protection. Spectate with the next binding or try repeated shots on stationary practice targets. Bots play the local seats. The original network match uses human rivals.

The arena importer reads the serialized court and meshes, including all 24 platforms. A sampled envelope of Arena Pulse drives the floor and dome colours. Rebuild with `python3 games/disc_arena/export.py /path/to/GameJam2026`. See docs/assets.md for the shared suit and discs. The recordings listed in assets/audio/CREDITS.md include proprietary prototype material that must be replaced or cleared before distribution.

The port uses the common avatar with seven local clips. The arena uses an emissive shield shell, bloom, lights and bursts. The ceiling sweep follows the rounded mesh all the way into the octagonal corners. Collisions use expanded platform boxes and upright targets, so corner hits can differ. Cues replace seamless charge loops. No optional emote shortcuts. The finale rotates between tied winners. Tested charge, cover, reflection, explosive kills, return lockout, double jumps, queued rolls, ties and respawn under address and undefined behaviour sanitizers. Captured the countdown, live arena and victory offscreen.

Review fixed the shield release delay, streak badge after death, near-wall throw clearance, overlapping practice spawns and duplicate underlay on equipment failure. The two Ion games share gear data and power functions. The court, deflection scoring and runner moves stay in Disc Arena. Pregame snapshots preserve the mainline API 6 offsets even with the new live score and soundtrack fields. Verified both header layouts, the earlier cinematic callers, native controller tests and an offscreen installed Neon Rash capture.

## VoidWars

The 180-second battle uses the saved VoidWarsBoard tuning for ring dimensions, inertia, fire rates, thresholds, the three shops, upgrades, meteor fuses, comeback, gold rush and final surge. Ship protection ends when firing. Deflector waves transfer ownership, heavy lasers track the firing ship with fixed aim and gravity bombs persist after ship loss. Tab cycles surviving ships after elimination. A destroyed base can be rebuilt even after regeneration shuts down. Last pilot wins. Timeout and simultaneous final deaths rank bases destroyed, damage and then base health, with a seeded draw for exact ties. The results column shows bases destroyed.

Practice uses the same rules with $100 near the docks, stationary rivals and no terminal outcome. Use `LC_REVIEW_PRACTICE=1` with the offscreen capture recipe to see the instruction and practice screen. Rebuild with `python3 tools/void_wars/export.py /path/to/GameJam2026`. The importer resolves the prefab GUIDs for all 21 portraits, 72 radio recordings, 14 board sounds and the original track. The local game maps roster colours to the nearest pilot palette. Bot strategy, seeded layouts, comms priority and subtitles are local. Short cues replace continuously modulated loops, distance gates replace spatial audio, and UI line layers approximate the original bloom, trails and shader star field. The menu uses the host's illustrated binding guide in place of Unity's hover cards.

Checked independent cooldowns, pickup refresh, beam entry and one-hit masks, turret targeting, respawn, immunity, spending, deflections, gravity after death, gold fragmentation, fuses, timed events, elimination and timeout order. Ran two, seven and twelve-seat simulations with both Zig and address/undefined behaviour sanitizers. Captured radio, base damage, spectating, practice and gold warning offscreen.

Review moved the repeated planar rotation into Licornus and verified the Ball Race course orientation. Added the canvas.plot manifest feature and bounded invalid, offscreen and full stroke batches. Fixed an extra tick of pilot projectile travel, preserving turret deadlines through a deflection. LC_REVIEW_AUDIO=1 verified the host mixer loaded all 86 cues. Health, shopping and offensive abilities remain specific to the sector rules.

## Outrace the Sun

Ports the Race mode of the supplied Outrace family. The 4,266 m narrowing highway uses its distance-to-world curve, muscle car, 43 checkpoints, 76 orbs and 38 hazards. The five enabled powers have separate charges and timers. Aim and release the mouse for the triple missile volley or hook. Hooks can catch moving cars, steal a charge or swing around the triangular rock faces. The host compares finish times or remaining progress at 90 s, draws winning ties and records the four original result columns. Practice starts solo with a clean road. Space toggles hazards and orbs.

Rebuild with `python3 games/outrace_the_sun/export.py /path/to/GameJam2026` with ufbx 0.0.13, Pillow and ffmpeg. The exporter converts the supplied Awbmecreations car and paint palette, generates the same road spine for driving and rendering, and samples the mountain, neon and solar shaders into static geometry and a gradient. Audio uses the supplied track and tone parameters with a continuously pitched engine loop and nearby cues. Bot driving, line antialiasing, the placement of HUD cards and camera smoothing are local approximations.

Validated pickup sweeps, rock edges, weapon ranges, field protection, contact order, hooking, checkpoint progress, finish times and timeout. A clean run takes 71.85 seconds. Ran one, two, seven and twelve-seat cases with sanitizers and loaded all 17 cues offscreen.

Review put pointer unprojection, swept geometry and optional ranked result columns in Licornus. Track coordinates, jumps and hook ownership remain in the game. Removed unused camera and input state, stopped the motor cue masking a simultaneous effect, prevented a new shot overwriting a volley on its impact tick, and cleared aiming and weapon hints on finish. Checked the full twelve-row results screen including badges, standings and wins.

## Nerf War

A 60-second first-person foam arena. The 32 m court, cover, start pads, toy weapons, beacon and dart shapes follow NerfWarPresentation. Rivals use shared dressed humanoids with game-local grip motions and the original moving capsule hit tests. The controls use captured mouse look and WASD. Esc releases the pointer. Practice keeps rivals still. Scoring counts one hit per rival per attack. Ties use the exact impact time and then the seeded starting slot.

The supplied prefab sets movement to 6 m/s, the blaster to 30 m/s with 3 m/s² drop, both reload and switch to 0.45 s, and the pickup delay to half a second. Every dart stays in the supply. Storage covers the maximum possible 20 ground darts, twelve loaded darts and all seven timed power-ups bursting into 24 darts each. The two-barrel cone, grenade fuse, low-weighted spiral, bounce reduction, return, pickup restrictions and rare firing sound follow the original rules.

Rebuild with `python3 games/nerf_war/export.py /path/to/GameJam2026`. The original three loops have their configured overlaps baked at import. Blaster sounds and explosions use the supplied files, a two-metre near distance and 30-metre range. The host mixes positional voices in stereo. Lighting, audio gain, bot movement and aim are local. Offscreen tests leave system mouse capture disabled.

Tested sliding, swept wall and cover contacts, moving capsule contact, reload gating, one hit per burst, bouncing, the 90-tick fuse, returned ammunition, pickup contention and tiebreaks. Verified conservation on every tick with 2, 7 and 12 players and submitted 200 ground and 200 flying darts in separate test scenes. Checked first-person framing, firing, HUD, 12-seat play and replay offscreen.

Review shared capsule casts, an independent character motor, prop rotations, rigid copies, camera-relative audio, sunlight, mouse capture and the grouped prop exporter. The cover routing, ammunition ownership and per-blast credit mask stay in the game. The blaster now follows the animated wrist during both reload and weapon switching. Captured play shows an Esc hint. Rechecked the Outrace camera after moving its prop rotations. A grazing collision diverged with fused multiply-add in the Zig build. Disabling contraction for this game gave matching final standings in the Zig and GCC sanitizer runs. Replaying the second half from a saved state reproduced all positions, scores, winners, seed and remaining dart count.

## Mushroom Siege

The original hidden game is available in this branch. The shuffled lobby gets one to three heroes and a team of defenders. The first hero at the flag wins for their whole team. Otherwise the defenders win after three minutes. Practice gives the local player the overworld hero. Hold Shift to run, tap Space for a short jump or hold for height. On defense, drag an enemy onto the field or click a card then click a tile. Scroll over the tray to see all 13. Use A/D, wheel or right drag over the world to pan, or drag on the minimap. Q abandons a controlled enemy without a refund.

Run `python3 games/mushroom_siege/export.py "$jam" "$unity/Editor/Data/MonoBleedingEdge"` to regenerate. The converter runs the supplied SiegeArt against a pixel sink, renders the four SiegeSound effects and preserves both stage files. The source project credits the World 1-1 and 1-2 layouts to [Mario AI Framework](https://github.com/amidos2006/Mario-AI-Framework/tree/master/levels/original) by Ahmed Khalifa and contributors. Keep this derivative prototype private. The playfield uses the original artwork and authored tiles. Licornus renders the HUD and scales sprites through its filtered artwork atlas. The card tray scrolls by card. Local bots use the same jumps, placement rules and abilities as players. Defenders hold stretches of the map, heroes predict takeoff timing with the real movement code.

Checked the six combinations of route and hero, placement restrictions and coin costs, delayed hazards, minimap input, combat, power-ups, respawn, shared outcomes and restoring a busy match. Compared practice and deployment frames offscreen. The rules, tiles and bots stay local. The bounded sprite layer and speed-limited scalar step are shared.

## Roulette

Use 1/2 or click to draft, hold H to consult the card reference, drag cards into the center frame, right-click to cancel. Space pulls and P banks. F8 toggles the local cylinder debug display without changing the bot knowledge masks. Practice gives the first decision to the player. Normal seats are shuffled. The five-minute limit starts after the draft. Surviving pots bank, ties use safe pulls and a separate random order. The latest scripts take precedence over the first part of the old README. This includes Reverse in the opening pool, 60% Taunt on earned draws, decision refills, private fake-round memory, dynamic capacities, and Force Pull across turn boundaries.

Regenerate with `python3 games/roulette/export.py "$jam"` and `blender -b --factory-startup -t 2 -noaudio --python-exit-code 1 -P games/roulette/cabin.py -- "$jam"`. Includes the supplied mesh, card faces, disks, wooden tabletop, pines, 27 effect and voice files and two local tension tracks. Private prototype only. The seated takes use the Licornus humanoid. The arm targets, weapon scale and close lens were adjusted to this character. The snow field, lamp light, blood, handoff and victory shots use available scene effects. Fieldwork has no changes. Some visual differences remain in the flat card tray, font, simulated lens splatter and lighting. Force Pull and Reverse have no dedicated image in the source checkout. Reverse uses the source Skip artwork with the reversal overlay. Force Pull uses the paper and ink treatment. Card help uses a hold action and the How to Play panel instead of adding a custom ready-screen lifecycle.

Compared the window approach, draft, different cylinder sizes and private hands to the supplied reference. Rule tests cover 2–12 seats, weighted offers, every card, deadlines, living and eliminated ranks, Force Pull ordering, late commitment, drag bounds and restoring a match. Shared centered labels, curve sampling and seated pose authoring live in Licornus. Cylinder secrets, odds, scores, hand logic, shot timing and the pass animation remain private to Roulette. Review corrected the final toast camera, returned the gun to the tabletop, and preserved visibility while dragging. Regenerating PachiPachi after extracting the seated pose produced byte-identical clips.

## Frontline Arcade

Defend the circle for 90 seconds. Move with WASD or arrows, aim and fire with the mouse, use right-click or F for the bayonet, R for partial reload, Space to roll and G for grenades. One to ten participants share the defense and compete on points, eliminations and best combo. Practice isolates the local soldier and brings forward the first equipment drop. Offscreen checks covered the seven-second ceremony, crate descent, assaults, final table and practice. Tests cover ammunition, invulnerability, multi-kills, caps, upgrades, rank, projection and restoring a firefight.

Use `python3 games/frontline_arcade/export.py "$jam" "$unity/Editor/Data/MonoBleedingEdge"` for the supplied score, tutorial and 35 FrontlineSynth variants. Rebuild the TT_WW1 weapons, animated flag and field kit with `blender -b --factory-startup -t 2 -noaudio --python-exit-code 1 -P games/frontline_arcade/kit.py -- "$jam"`. Regenerate the six motion clips with the standard animation exporter. The flag uses the original artwork and four wave targets. The soldiers wear the Licornus wardrobe and colored steel helmets. The field, equipment, particle effects and HUD reproduce the reference procedurally. Differences include the human rig, motion, simplified cloth and debris, and locally controlled rivals.

The timed waves, mortar warnings, combat, ceremony, point rules and equipment belong here. Crowd poses, prop grouping and aim projection are shared. Nerf War uses the prop helper for darts and Outrace the Sun uses the ground-ray helper for missile targeting.

## Ultimatron – Neon Rash

Keep this as an installed game. Copy `packages/neon_rash` to `app/installed/` and refresh the game picker. This updates the existing Licornus package from the Unity disc-mode runtime. No dependency on the older standalone Fieldwork game. Steer with A/D, hold Shift to boost, tap Space for a quarter-tank lift or hold it to climb. The mouse orbits independently. Hold left to charge, release to launch, hold right with a clear return path, middle or the guard key to shield. Space changes the spectator target after a wreck.

The riding pose now uses the supplied handlebar and foot positions. Rebuild with `python3 games/neon_rash/export.py "$jam"` and the standard motion exporter. Source assets include the Ion bike, closed ramps, cyan trim, Neon Pursuit, motor, thruster and disc recordings. The dome follows the active 64-sided court profile. The HUD, local bots, full-screen rider cuts and wire shields are adaptations. The Unity introduction composites simultaneous player portraits. Licornus cycles through live close-ups on its single viewport. The shield and wheel collision shapes are analytic approximations. True translucent emissive walls, variable-pitch continuous motors and simultaneous portrait rendering remain engine follow-ups. The game keeps bounded trail history, with oldest segments recycled in very long overtime.

Checked installed control bindings, launch, blocked recall, four-way shielding, low wheel hits, hub clearance, disc blasts, hard collisions, glances, fuel sharing, ramp launches, expiration, two and twelve riders, camera orbit and deterministic restore. Review corrected the solo practice restart, rotated the introduction camera for each rider and clipped opaque trail sections that covered the watched bike. The bike controls, charge guide, score, guard shape, wheels and light walls belong here. Disc Arena and Neon Rash use the same flight, return, charge, battery, color and wrist helpers. Black stages explicitly disable distance haze. Ion equipment uses graphite for the stock metal slots and retains custom dyes.

## Tank Rumble

Imported molloy's expanded scene with all tree and plant positions at full detail, authored ground patches, six breakable walls, vehicle hierarchies, burned wrecks, card art, five pickup icons, D-Morale and 17 sounds. Run `python3 games/tank_rumble/export.py /path/to/GameJam2026` with PyYAML, ufbx 0.0.13 and FFmpeg. Repeated vegetation and rocks use shared meshes and the generated `grove.h` placement table. The remaining transformed geometry lives in `woods0.glb`. The broad phase is generated from all 522 solid obstacles and six walls, independently of the art.

The Jeep, Striker and Rhino use the prefab dimensions, acceleration, turret limits, projectile speeds, damage in tenths and chase camera. Select again during a three-second respawn. Ten points win, with a three-minute timeout, deaths and a seeded draw breaking ties. Bots steer around the authored cover and lead moving targets. Shared looping audio drives the local motor and three closest rivals within 45 m at class-specific pitches. The host's daylight, particles, HUD font, spatial mix and grass shading differ from Unity. Practice uses the playable arena with the scoring deadline disabled.

Compared 640 accelerated raycasts with exhaustive testing and checked spawns, class cards, recoil timing, turret control, shields, healing, mines, missiles, wall damage, splash, engine selection, deterministic continuation, and 2/4/6/8-seat rounds. Checked the picker, live HUD, loading all 17 cues, replays and arena offscreen. Post-commit review moved live score updates onto the shared scoreboard and made the three-kill badge work on a later life too. The tank steering, weapon rules and destructible broad phase stay local. Angle math, scene controls, audio loops and the scene reader are shared.

## Midas Touch

Source is the supplied `feature_a` checkout at 5e43d69e9, including the layout and validation captures in `Logs/MidasTouchValidation`. The game's registry had a placeholder. The menu uses the actual overhead capture of the 31 objects. Run `python3 games/midas_touch/export.py /path/to/GameJam2026/feature_a` with PyYAML and FFmpeg. The importer reads the authored scene primitives and materials, bakes the garden sky with the provided sun and builds the six treasure models. A second metallic skin intersects each ordinary surface at the animated fill height. This approximates the Unity shader with the existing shape key renderer, so the grain, bloom and reflection probe differ. The crown and flapping wings distinguish roles on the player's Licornus humanoid.

Two evenly dealt teams play for 120 seconds. Gilding takes three to five seconds with retained progress. Unconverted loads can be moved first. Each delivery scores once for the controlling team, including unclaimed gold sitting inside a base. Only Midas needs to cross by bridge. The capture interface, original pickup, gold and delivery effects, and local bot decisions run entirely through Licornus. Supported local rosters have 6–12 participants. Network disconnects, role succession on disconnect and 20-seat lobbies are outside the local host.

Tested all seven roster sizes, bridge and terrain restrictions, each tier, partial and simultaneous touches, exact conversion at delivery, minority steering, ties, the 1% carry penalty, team wins and draws, crowded names, the halfway gold mesh, checkpoint continuation and end-to-end audio loading and replay. An additional 112 simulations with varied input completed with 12 to 31 deliveries each. Review kept the treasure rules and worker assignments in this game. The role cap now follows actual team sizes. Shuffling into balanced teams, camera-centered skies, opacity changes and comparison inputs belong to Licornus.

## This is not a rip off (HotRope)

Reference is the `rope` checkout at 55f1ed834. Its validation history records a camera change after its screenshots. The port uses the latest 30° pitch, 40° side view, 2.75-unit curved arms and 45-second ramp. The original screenshot remains the menu art. Run `python3 games/hot_rope/export.py /path/to/GameJam2026/rope` with PyYAML, ufbx 0.0.13 and FFmpeg. The original paving, Synty pillar mesh, Generic_Rock texture and six audio cues accompany the shared humanoid and local tucked jump.

The 0.55-second, 1.2-unit jump must clear both ends of the swept foot interval. A 250 ms decision delay permits a later jump to start before the previous verdict. Equal elimination passes share placement, including shared final wins. The registry's 90-second marker doesn't end play. Opponents follow the original local preview's staggered streaks. The editor's skill ladder with a perfect last opponent is selectable in practice only, so scored solo rounds remain winnable. Use R to restart practice.

The 97 sampled rope positions drive a continuous string of overlapping emissive segments. Four moving point lights, two casting shadows, illuminate the court. The glow, flame sprite and spark falloff use the host renderer, so they differ from URP's line renderer and particle gradients. Checked full-speed contact for 500 passes, all nine roster sizes, elimination ties, airborne and held input, 120 seconds of perfect-bot practice, camera bounds over a full revolution, six audio cues, scored rounds and replay. Inspected offscreen fire and jump frames without skipping simulation steps, as well as a missed jump. Review kept analytic contact and the bot ladder local, guarded practice settings by seat and kept practice badges out of scored play. Point lights, bloom, emissive segments, seeded particles and orthographic projection are shared. Midas Touch also uses its authored bloom settings.

## VoidWars Teams

Uses the GameJam2026 void-wars checkout at 145da5c31. The Unity board adds one mode setting to the free-for-all prefab. The optional Licornus header module in include/licornus/void_wars supplies both games with the sector, radio, weapons, shops, bots and drawing code. The Teams entry owns its briefing and calls that simulation with two to N shuffled teams. Its default is two with friendly fire off. Entering a new round resets the choices. A team starts with one base at 30 HP per member, no coins and three HP per ship. Practice starts near the shops with $100.

Coin income, the $10 death penalty, base regeneration, defense and repair belong to a team. A weapon purchase equips only the buyer. Fire from allies passes through protected ships, bases and deflector waves. The friendly fire option includes your own base. It never gives enemy damage or kill credit. Gravity still moves protected ships and can damage its owner. Rebuilding the base cannot revive an eliminated member. All members share victory, including those eliminated earlier. The last team standing wins. Timeout or simultaneous destruction compares enemy bases destroyed, damage, base HP and finally a seeded draw.

The team labels, radar, shared balance, scaled shield ring and warning feedback use the same HUD as the free-for-all. The clock sits just left of the host's Pause control. Both modes share the original sound bank and portraits through assets/collections/void_wars. Regenerate both games with `python3 tools/void_wars/export.py /path/to/GameJam2026 --teams /path/to/GameJam2026/void-wars`. The main checkout supplies the shared prefab and free-for-all screenshot. The Teams checkout supplies the separate Teams screenshot. Without `--teams` the exporter leaves its menu files alone. A clean import with both source trees reproduced all 113 generated files byte for byte. The same rendering, dialogue and local bot differences apply. The host has a local authority and a fixed roster, so network disconnection handling is outside this port.

Verified all 66 team and roster combinations, configuration guards, shared income and spending, respawn cancellation, reconstruction, friendly collision rules, blast push, damage attribution, standings and simultaneous finishes. Ran matches with two through twelve seats, including a full 180-second timeout, and sanitizer runs for both variants. The two-, seven- and twelve-seat free-for-all rule scenarios retained their pre-refactor winners, tick counts and peak stroke counts under the same compiler. Inspected the live HUD, practice, shared results and all 86 audio loads offscreen.

Review found a same-tick edge case. Gravity resolves before shop orders, so a teammate could rebuild just after a final ship death and leave the pilot without a respawn or an elimination. The hit now records elimination immediately and a later base loss preserves the original time. The regression covers both events. Independently packaged each mode into a host with zero bundled games and played a full round in each. With a required portrait removed, discovery reported the precise missing path. Media banks and atlas indexing belong to the SDK. Team policy stays in the mode, with sector physics confined to the optional family module. Both games request the module through the single public game.h include. Compared their optimized machine code before and after consolidating the include path. It was identical.
