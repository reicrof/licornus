# Asset origins and conversion

This project uses the local GameJam2026 source library supplied for the port. Runtime files are already converted. The engine and the older Fieldwork port contain no required game source for these conversions. Keep original notices with the files. Confirm redistribution rights for the reference art, third-party logos and audio before publishing outside the project.

## Character

`tools/export.py` reads `Tools/ClassicEnhanced/Hands/ClassicHands.blend` and its pose definitions. It exports a GLB with a complete skin, materials and mesh, without embedded animations. One common 51-joint rig includes 15 finger joints per hand. Named independent clips include eleven hand poses and the idle, walk and run cycles. Each game owns its `export_clips.py` hook. Adding an independent clip to a new game does not require rerunning the shared exporter.

The wardrobe uses the project's Enhanced heads, hair and facial hair in `Assets/Resources`, the Casual, Clue, Golden Knight, helm and Space Suit meshes from the shared wardrobe, and the Saloon09 and BanditPlayerFit streams. The western hats are separate pieces. A `.part` stores vertex and index streams for this exported mesh layout. It contains no second rig. Licornus assembles an in-memory skin with palette swatches for each player. Very dense garments use two index ranges. The cap, closed helmet, material assignments and auxiliary cloth weighting adapt the original Unity presentation. Logos use a tinted projected stamp.

The logo sheet and picker labels come from `Assets/Resources/PlayerLogos` and `Assets/Scripts/Core/FacialHairCatalog.cs`. The twelve source marks remain part of this local project. Game covers are grayscale crops of actual offscreen gameplay.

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
