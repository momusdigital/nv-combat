# How NV Combat 0.1.0 was tested, and what wasn't

Short version: scripts have tested most of it in the real game on Linux. A person has played it for less than an hour. The Animation Builder has run on one Windows PC; the game with the mod hasn't been started there.

## What was tested

- **Fallout 4's rules, without a game.** Much of the ported code (movement, combat decisions) runs beside Fallout 4's own functions on the same inputs, and the results are compared.
- **In the real game, by scripts.** They start New Vegas under Proton, set up a situation (a chase, a fight round cover, a staircase of falls, saves and loads in the middle of it) and read the
  game's own state: positions, bones, animations, hits. That covers the player's movement, sights and recoil, people's reactions, cover and melee, and deathclaws.
- **Long runs.** Fights with people and deathclaws, 12 to 40 minutes at a time. The last ones had no crash and no fault of ours in the crash logger.
- **By hand.** A handful of short sessions, the last four at the NCR Correctional Facility and against one deathclaw at a time. Most faults on the known issues list, and most of the fixed ones, came from those.
- **This exact build, once, for about half an hour (27 December, under Proton).** Most of the above ran the same source with our test harness compiled in. The plugin you download and the animations the packed builder makes were then started together in the real game and driven with real keys: running, sprinting, sneaking, jumping, sights, bash, throw, a gunfight, a melee fight, a deathclaw, a man shot dead, a man crippled and saved and loaded. No crash and no fault in the log. It also starts without the animations, and says so in the corner.
- **The Animation Builder**, run whole from an empty folder under Wine, in a folder with spaces and foreign letters in its name. What it made was compared clip by clip with what the same scripts make on Linux.
- **The Animation Builder on real Windows** (28 December 2026): Windows 11 Home, Defender on, with a New Vegas whose archives had been through a decompressor. Fallout 4's files were copied there. It ran whole
  from Steam's version of that day and from 1.10.163, and both gave the same 12,848 files. Against the Linux result, the clips differ only by rounding. HavokLib's decoder sometimes crashes there while it closes, its files already
  written: the builder does that part again.

## What wasn't

- **The game with the mod on Windows.** Also, on Windows: games installed there by a store, Mod Organizer 2, Vortex, and Windows' own warning on a double-click.
- Fallout 4 from GOG, Epic or the Microsoft Store.
- A playthrough. Quests, companions over a long time, most DLC places.
- Tale of Two Wastelands, controllers, other languages, and nearly all other mods.

The test scripts need a harness that isn't public, so they aren't in this repository.
