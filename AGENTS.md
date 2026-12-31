# Working on Licornus

Read `README.md` and `docs/authoring.md` first. Use Quick Tap as the small example and Neon Rash for a native package.

- Start with one folder under `games/`. Keep the manifest, one C entry unit, local includes, assets, optional exporter and rule tests together. The discovery code and menus never list game IDs by hand.
- Use only `<licornus/game.h>` and the C standard library in games. Keep all Fieldwork and SDL calls in the host. Game state must be explicitly owned, zero-initializable and independent of frame storage. Keep simulation, bot choices and presentation separate.
- Before implementing behavior, check the host and other game folders. On the second use, move the common operation into Licornus, convert both callers, test it once centrally and document it. Keep rules and one-off presentation in the game. Review public API growth after each game.
- Use the shared humanoid with hands and the wardrobe service. Add independent tracks under the game's `assets/animations`. Export track names and parents from animation data. Never copy the character model, add skeleton signatures or maintain bone lists.
- Declare required and optional assets. Handle a missing resource without crashing. Keep the structural animation comparison in `src/animation.c`. Invoke it at build time for known assets and on activation for installed packages. Keep inexpensive binding and playback guards.
- Use `zig build -Doptimize=ReleaseFast` and `zig build test -Doptimize=ReleaseFast` for the reference suite. Run `zig build test-discovery -Drender` for folder and SDK changes. Use platform-specific SDK paths per the README. Check release archives after packaging. Keep representative integration fixtures current if the set of shipped games changes.
- Keep tests and captures off the desktop. Always set `FW_TEST_OFFSCREEN=1` for standalone automated runs. Use worker physics. Report offscreen startup failures without retrying on the desktop. Never open a visible game unless the user asks.
- Leave sibling repositories untouched. Any necessary engine changes belong in a separate Fieldwork Git worktree. Follow its `AGENTS.md` and use the quiet runner from that checkout for focused engine tests. Avoid arcade and network tests unless explicitly applicable.
