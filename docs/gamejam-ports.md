# GameJam port notes

The reference is the supplied GameJam2026 checkout at ef3523b73. Ports target the local Licornus host with one human and bots, up to 12 seats. The 20-player Unity lobbies and network transport are outside this host configuration. Keep Fieldwork unchanged. Use this log for engine gaps, validation limits and work parked in named stashes. One Plane is excluded by request.

## Comparing composed frames

With a release build, run the following from this worktree and replace the game ID and tick. The optional LC_REVIEW_ACTION variable presses Action every 12 ticks.

```sh
mkdir -p build/shots
FW_TEST_OFFSCREEN=1 SDL_AUDIO_DRIVER=dummy LC_REVIEW_GAME=quick_tap LC_BOTS=11 \
  LC_REVIEW_TICK=25 LC_CAPTURE_DIR="$PWD/build/shots" LICORNUS_PROFILE="$PWD/build/test.sav" \
  build/linux-x64-release/app/licornus --smoke
```

The RGBA filename includes the frame number, width and height. Compare with the corresponding PNG in GameJam2026/Assets/MinigameMedia/Screenshots. The frames exercise the real game camera, renderer, HUD and wardrobe. The Unity references are supplied source, assets and captures. Direct simultaneous Unity playtests have not been performed.

## Quick Tap

Reused the host's offscreen test path, timed events, wardrobe, camera, input and roster. The 75 ms strike, split trapdoor geometry, ordered falls and cry-dependent reveal belong to this stage. The humanoid press source remains editable at its original length. Gameplay maps its contact key onto 35 ms. The door dimensions and movement come from TrapdoorPit, the cap travel and effects from StageAssets. The reveal follows QuickTapEnding's actual last landing or recorded cry, including shorter two-player rounds. Regenerate the duration table if the twelve voice files change.

Checked charge exhaustion, timeout, winner locking, tap and scream timing, the last door at 12 players, the crown and the composed 12-player view. The pitch reaction uses the shared actor pose. Unity's legacy loose limb pivots and exact audio panning differ. The host uses a fresh seed each round and has no previous-target field for repeat suppression.

Review found that simultaneous contacts could recolor the cap in seat order. The accepted sequence now breaks the tie, covered by a two-seat test. Frame capture lives in the common host test runner. No game API or engine change was required.

## Ball Race

Reconstructed the 4 × 3 practice board and the live three-column sectors from BallRacePracticeActor and BallRaceMaze. Each match searches odd sizes from 7 to 15 rows for a clean 42-second route. The 60-second tiebreaker uses remaining corridor length with millimeter rounding. Balls pass through one another. The damage timer, moving scrapes, third-hit break, 1.25-second respawn, five-second repairs, 7-unit speed limit, acceleration, braking and impact push use the Unity values.

The course shares its 0.7-unit chords between drawing and fixed-step collision. Licornus handles radial instance expansion, labels, compact board presentation and skipping unused avatar loads. The imported project supplies the thumbnail, tutorial still, five PCM cues and Pixelated Peaks. Rebuild the sphere and media with games/ball_race/export.py and the source project path.

The generator uses the Licornus random stream, so a seed does not reproduce .NET's exact layout. The C solver uses segment contacts and a bounded velocity step in place of PhysX. The glass cracks and zap use standard geometry and particles. Measured all roster sizes from 2 through 12 in rule tests, including timeout, restart, repair, practice and navigation. Checked full rounds with 1 and 11 bots and compared overhead captures to BallRace.png.

Review caught a boundary supplied visually by the next sector that also needs collision from the near side. A regression now checks both seams at every supported roster size. Raising the host instance capacity through the existing SDK resolved a 12-seat overflow. The procedural maze and tiebreaker remain game rules. The generic media importer, label anchors and cyclic scenery are host tools. No Fieldwork files changed.
