# Asset origins and conversion

This project uses the local GameJam2026 source library supplied for the port. Runtime files are already converted. The engine and the older Fieldwork port contain no required game source for these conversions. Keep original notices with the files. Confirm redistribution rights for the reference art, third-party logos and audio before publishing outside the project.

## Character

`tools/export.py` reads `Tools/ClassicEnhanced/Hands/ClassicHands.blend` and its pose definitions. It exports a GLB with a complete skin, materials and mesh, without embedded animations. One common 51-joint rig includes 15 finger joints per hand. Named independent clips include eleven hand poses and the idle, walk and run cycles. `tools/motion.py` authors coordinated body motion and solves legs against foot targets using the rig’s actual dimensions. Optional hip translation tracks carry weight shifts and compression. Each game owns its `export_clips.py` hook. Adding an independent clip to a new game does not require rerunning the shared exporter.

The wardrobe uses the project's Enhanced heads, hair and facial hair in `Assets/Resources`, the Casual, Clue, Golden Knight, helm and Space Suit meshes from the shared wardrobe, and the Saloon09 and BanditPlayerFit streams. The western hats are separate pieces. A `.part` stores vertex and index streams for this exported mesh layout. It contains no second rig. Licornus assembles an in-memory skin with palette swatches for each player. Very dense garments use two index ranges. The cap, closed helmet, material assignments and auxiliary cloth weighting adapt the original Unity presentation. Logos use a tinted projected stamp.

The logo sheet and picker labels come from `Assets/Resources/PlayerLogos` and `Assets/Scripts/Core/FacialHairCatalog.cs`. The twelve source marks remain part of this local project. Game covers are grayscale crops of actual offscreen gameplay.

### Regenerate character motion only

```sh
python3 tools/animations.py
python3 tests/animations.py
python3 build.py --release
python3 tests/export.py --sdk build/fw-integrated-linux/engine
```

This uses the exported rig and existing hand poses without rewriting meshes or wardrobe parts. Licornus owns idle, walk, walk_f, walk_m, run, tackle, shove and stumble. Quick Tap owns its press. Neon Rash owns ride and throw. Motion includes pelvis and chest counter-rotation, ankle/toe articulation, head stabilization and action-specific anticipation, bracing and recovery. Grounded cycles bake two-bone leg targets at authoring time. The eleven hand-library entries remain deliberately static.

The sprint uses the user-supplied `naruto.mp4` copy of [NarutoRun 12Frame](https://www.youtube.com/watch?v=GyzVDkYz9p0) as a pose reference. The side and front views guide the forward-curved torso, slightly lowered head, nearly level trailing arms, high folded knee, long forward reach and rear extension. Smooth curves between the observed landmarks are baked to 46 keys over a half-second cycle; this preserves the alignment and feel without reproducing stepped playback. Foot contact and hip height are adapted to the shared rig’s shorter proportions. The clip is authored from visual landmarks, not automatic motion capture.

The walk uses heel/toe roll, a balanced arm pendulum and gentle pelvis/chest counter-rotation. Clavicles lead the swing with a small lift and retraction. Elbows open as the arms pass the hips, then recover after the forward swing; relaxed hands and wrists follow with a small delay. `Motion.swing_arm` shares the clavicle-following arm chain between walk and run, with separate timing and amplitudes for each. The run follows the supplied `run.mp4` reference: a half-second cycle with about 30 degrees of body lean, long split flight, high backwards elbow drive, closed fists and a folded heel recovery. Smooth curves through the observed thigh, knee, ankle and arm landmarks are baked to 46 keys. The shoulder blades lead the swing with retraction and lift; the arms retain the chest roll, open their elbows through the passing pose, then fold into the forward drive. Forearm rotation keeps the returning fists clear of the torso and the forward fists on their own sides. The shorter shared rig retains ground contact and the reference's posture and timing; this is visual pose matching, not automatic motion capture. `Motion.grounded_leg` keeps the rolled shoe on the floor. `Motion.reach` solves a two-bone contact from the real hierarchy and is shared by the button reach, planted shove and bike throw. The rider's supporting hand and feet remain fixed while the torso coils and follows through.

The separate `walk_m` and `walk_f` clips follow the supplied `walkm.mp4` (2.00–3.00 seconds) and `walkf.mp4` (3.20–7.20 seconds) side/front references. `tools/walk_clips.py` authors the observed stride and arm landmarks on the same rig. `walk_m` has a broader arm pendulum, stronger shoulder turn and wider foot placement; `walk_f` has quieter arms, a narrower step and more pelvis transfer. Its clavicles lead a relaxed arm pendulum; the elbows open through the passing pose, fold after the upper-arm reversal, and let the wrists follow with a small delay. Both use straighter support legs, heel-to-toe contact, folding recovery knees, torso counter-rotation and a stabilized head. The slowed female reference is retimed fourfold to a one-second stride. Each seamless cycle has 31 keys, remains an independent shared clip, and is discovered by Model Studio and the GLB exporter. The existing `walk` remains available. These are visually authored adaptations to the character's proportions, not captured motion data.

Quick Tap plays the full 0.4-second press and times the cap and spark response to contact. The shared shove plants its leading foot before the existing 0.2-second impact. Neon Rash uses the start of its 0.6-second throw to wind up during charging, then continues through release and recovery. These are presentation changes; charge, hit and projectile rules keep their existing timing. Regression checks cover shoe contact, weight transfer, support limbs, bike contacts and seamless endpoints.

## GameJam2026 faces

The source of truth for the 18 expressions is `Assets/Resources/AvatarExpressions.asset`. The importer resolves the original Unity atlas GUIDs through their `.png.meta` files, reads each region from the bottom left and keeps the expression ID. The default uses the normal cell of `ToadFaces.png`. The female fit uses the eyes and brows from `ToadCelebrationFaces.png`. Other expressions use their own catalog entries. `AvatarBrowMasks.png`, the two iris regions and `FacialHair.png` supply the dye masks and stubble.

### Reimport

The checked-in assets are sufficient to play. To refresh the catalog from a sibling GameJam2026 checkout, run the following from Licornus with a native Fieldwork SDK, Zig and Blender.

```sh
python3 tools/faces.py ../GameJam2026 --sdk ../Fieldwork/zig-out/engine
blender --factory-startup -b ../GameJam2026/Tools/ClassicEnhanced/Hands/ClassicHands.blend --python-exit-code 1 -P tools/export.py
python3 build.py --release
python3 tests/export.py --sdk ../Fieldwork/zig-out/engine
```

`tools/face_bake.c` adapts the projection and fit rules from `ToadFace.shader`, `FaceExpressions.cs` and `AvatarExpressionInk.hlsl`. It samples the original atlas at import time and removes painted nose ink where the sculpted nose sits. Each `assets/characters/faces/<id>.png` has two 320×320 color and opacity cells above two matching dye masks. Red and green store the linear iris and brow contributions. `_stubble.png` holds five beard masks and the mustache mask. The Blender step uses the generated `.cache/neutral.png` and maps both head meshes in the original 0.86-unit square. Only front-facing head triangles use that projection. The back stays on the skin swatch.

At load time `src/face.c` combines the layers in linear light with the profile colors. `src/wardrobe_mesh.c` references the same head geometry for each requested material under one skin. The host submits a single selected head for each pose. A replay carries the expression ID. There is no texture creation in the frame drawing path. Expressions change surface ink only. The animated jaw, beard movement and special hair changes in the Unity shaders are outside this system.

The canonical GLB embeds a neutral expression so it also works in external viewers. If you previously saved an animated export against a different base mesh, archive that copy and re-merge its clips against the updated base. Studio refuses to overwrite a nonmatching export.

## Audio and arena

| Output | Source in GameJam2026 |
| --- | --- |
| `audio/menu.ogg` | `Assets/Music/Arcade Menu Groove.mp3` converted to Vorbis |
| `audio/win.ogg` | Short victory cue edited from `Assets/Resources/Audio/Level Clear.mp3` |
| `audio/start.wav` | `Assets/Resources/Audio/SharpTimerCountdown.wav`. The original source notice is in `audio/SharpTimerCountdown-Sources.txt`. |
| `audio/tap.wav` | Short edit of `Assets/Resources/Audio/Countdown/Beep.flac` |
| Neon Rash bike and disc | `Assets/MiniGames/Ultimatron/Resources/IonBike.bytes` and `IonDisc.bytes` |
| Neon Rash music | `Assets/MiniGames/Ultimatron/NeonRash/Neon Pursuit.mp3` converted to Vorbis |
| Neon Rash catch, impact and launch | `Assets/MiniGames/Ultimatron/Audio` tracks 01-Puck-Snap, 02-Heavy-Ricochet and 03-Arc-Zing |

Fieldwork's exported UI assets and third-party notices ship with the app. Run the following only when deliberately regenerating the character library, logos or Neon Rash geometry. Blender 4 and FFmpeg are conversion tools, outside the ordinary build.

```sh
blender --factory-startup -b ../GameJam2026/Tools/ClassicEnhanced/Hands/ClassicHands.blend --python-exit-code 1 -P tools/export.py
python3 tools/catalog.py ../GameJam2026
python3 games/neon_rash/export.py ../GameJam2026
```
