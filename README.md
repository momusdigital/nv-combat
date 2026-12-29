# NV Combat 0.1.0: PRE-BETA

> ## ⚠️ This is unfinished
> A 0.x release from before a beta. It has faults we know of, we haven't started the game with it on Windows, and people have played it for less than an hour in all.
> If you install it, you are testing it. Keep a save from before, and don't use it on a playthrough you care about.

Fallout 4's combat in Fallout: New Vegas, as an xNVSE plugin: how guns handle, how you move, how people react to hits, how they fight, and how deathclaws fight.

- [README_PLAYERS.md](README_PLAYERS.md): requirements, install steps, keys, settings
- [KNOWN_ISSUES.md](KNOWN_ISSUES.md): what is wrong, and what nobody has tried
- [TESTING.md](TESTING.md): how it was checked, and what wasn't
- [CONTRIBUTING.md](CONTRIBUTING.md): how to report a problem or change the code

> **AI-made.** The plugin, the Animation Builder, the tests and these pages were written by AI coding agents (Claude by Anthropic), directed and play-tested by Momus Digital.

## Download

Two files, both under [Releases](https://github.com/momusdigital/nv-combat/releases): the plugin, and the Animation Builder. The plugin is also on [Nexus Mods](https://www.nexusmods.com/newvegas/mods/101395).

**You need your own Fallout 4.** No game file, animation, model, texture, sound or script of either game is in the downloads or in this repository. The Animation Builder reads your
copies of both games and makes the animations on your PC. What the source does hold is numbers and structure read from Fallout 4 (settings, weapon values, the shape of its combat decisions).

## What is in here

| Folder | What it is |
|---|---|
| `plugin/` | the xNVSE plugin: one C++ unit, `nvcombat.cpp`, with its parts in headers. `core/` holds Fallout 4's own rules (aim model, movement, combat decisions) as plain code |
| `anim/` | the Animation Builder: Python scripts that turn Fallout 4's clips into New Vegas's. `build_all.py` runs all steps |
| `data/` | which clip folders each class of weapon uses |

Comments give the game functions a part works with, by address: FalloutNV.exe 1.4.0.525 and Fallout4.exe 1.10.163. `APPROX(name)` marks a place that isn't exactly Fallout 4's.
Some comments name test scripts and notes that aren't in this repository.

## Building from source

**The plugin** needs only the mingw-w64 cross-compiler (Linux: `apt install g++-mingw-w64-i686`; macOS: `brew install mingw-w64`):

    plugin/build.sh

Code under `NC_TESTBUS` is for automated tests and needs a harness that isn't here.

**The animations** need Python 3.12, NumPy, PyFFI (the copy in the [Blender niftools add-on](https://github.com/niftools/blender_niftools_addon)) and
[HavokLib](https://github.com/PredatorCZ/HavokLib)'s `havok_toolset`:

    python anim/build_all.py --f4-data "Fallout 4/Data" --nv-data "Fallout New Vegas/Data" --out OUT --havok HAVOK_TOOLSET_FOLDER --pythonpath FOLDER_WITH_PYFFI

`anim/freeze_win.sh` is how the released `NVCombatAnimBuilder.exe` was packed: PyInstaller on Windows Python 3.12.8 with NumPy 1.26.4, under Wine. It is a plain folder build, so any
PyInstaller unpacker shows what it runs. The scripts open no network connection, write nothing to the registry and ask for no administrator rights.

## Licence

MIT, see [LICENSE](LICENSE). HavokLib is GPL 3; the builder runs it as a separate, unmodified program. Fallout 4 and Fallout: New Vegas belong to Bethesda Softworks; this project isn't connected to them.
