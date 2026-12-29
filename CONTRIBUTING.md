# Contributing to NV Combat

This is a pre-beta, so a report from a real game is worth as much as a fix. Criticism of how it feels is welcome too.

## Reporting a problem

Open an issue with what happened, what you expected, and:

- **for the game:** `NVCombat.log` from New Vegas's folder, the weapon, who you were fighting, and your other xNVSE plugins;
- **for the Animation Builder:** `NV Combat Animations.log`, your Windows version, and where the games are from. "It worked on Windows" helps as well: we have seen it on one PC;
- **for a crash:** also your crash logger's log.

Look through a log before you post it: it can hold folder names, and with them your Windows user name.

## Changing the code

- `plugin/build.sh` builds the plugin (mingw-w64 i686).
- Engine calls are by address for FalloutNV.exe 1.4.0.525. Say in a comment what each new address is.
- Where the behaviour is Fallout 4's, say which function or record it comes from. Where it isn't exactly Fallout 4's, mark it `APPROX(name)`.
- Never add files taken from either game.
- Say in the pull request how you checked the change in the game.

AI help is fine: say so, and test it in the game yourself. By contributing you agree that your work is released under the MIT licence.
