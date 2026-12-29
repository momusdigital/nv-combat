# NV Combat 0.1.0: PRE-BETA

**This is unfinished.** It is a 0.x release from before a beta, put out so people can try it and tell us what is wrong. It has faults we know of
(KNOWN ISSUES) and surely more that we don't.

- **We haven't started the game with it on Windows.** We play and test on Linux, with Proton. The Animation Builder has finished on one real Windows PC.
- **People have played it for less than an hour in all.** The rest was tested by scripts.
- **Keep a save from before you install it**, and don't use it on a playthrough you care about.

Fallout 4's combat in Fallout: New Vegas: how guns handle, how you move, how people react to hits, how they fight, and how deathclaws fight.
It is an xNVSE plugin. There is no ESP, and nothing in your load order changes.

## You need

- Fallout: New Vegas 1.4.0.525
- xNVSE 6.3 or newer (tested with 6.4.9): https://github.com/xNVSE/NVSE/releases
- kNVSE Animation Plugin: https://www.nexusmods.com/newvegas/mods/71336
- JIP LN NVSE: https://www.nexusmods.com/newvegas/mods/58277
- **Your own Fallout 4**, on the same PC. The animations are made from your copy; none of them are in the download.
  Both the version Steam gives you today (December 2026) and the old 1.10.163 work, so there is no need to downgrade. GOG, Epic and Microsoft Store copies are untried.
- 5 GB of free space while they are made; they take up 2.5 GB
- Recommended: lStewieAl's Tweaks (https://www.nexusmods.com/newvegas/mods/66347) with `bAllowFiringWhileLanding = 1` in
  `nvse_stewie_tweaks.ini`, or New Vegas stops a held burst when you land from a jump

## Install: two parts

**1. The plugin.** Install `NV Combat 0.1.0 pre-beta.zip` with Mod Organizer 2 or Vortex, or copy its `NVSE` folder into New Vegas's `Data`.

**2. The animations.** Most of the mod needs them.

1. Download `NV.Combat.Animation.Builder.0.1.0.zip` from https://github.com/momusdigital/nv-combat/releases. Unpack all of it into a folder of its own, not
   inside Program Files. Don't start it from inside the zip.
2. Run `NVCombatAnimBuilder.exe`. Windows may warn that it doesn't know the program; an antivirus may stop it, and then you have to allow the folder. It finds
   both games by itself. Leave the window open until it says "done": half an hour to an hour on most PCs.
3. It makes a folder `NV Combat Animations` beside itself, with `meshes` and `NVSE` in it. Only use it if the window said "done".
   - Mod Organizer 2: copy the folder into your `mods` folder, press F5, and tick it.
   - Vortex: open the folder, zip `meshes` and `NVSE` together, and drop the zip on the Mods page.
   - By hand: copy `meshes` and `NVSE` into New Vegas's `Data`.

If it can't find a game, open a command prompt in its folder and say where the games are:

    NVCombatAnimBuilder.exe --f4-data "D:\Games\Fallout 4\Data" --nv-data "D:\Games\Fallout New Vegas\Data"

It changes nothing in either game's folder and sends nothing anywhere.

**In the game** a line in the corner says "NV Combat 0.1.0 pre-beta" a few seconds after your first load. If kNVSE, JIP LN
or the animations are missing, it says so; without kNVSE or the animations the new enemy behaviour and deathclaws stay off. No line at all means that the plugin didn't load:
check xNVSE.

## What changes

**Your guns:** Fallout 4's cone of fire, recoil, sights, crosshair and scope sway, for every gun of the game and its DLC. Guns
from other mods keep New Vegas's. Bullets hit at once. Scopes keep the gun's own zoom.

**You:** sprinting, a higher jump, Fallout 4's way of speeding up and stopping, its first-person poses and motion, its third-person camera and body, limps,
staggers, stimpaks and Stealth Boys used by hand, and its melee swings. The pace is New Vegas's, not Fallout 4's faster one (`fPace` changes that).

**People:** they flinch, stagger, limp, fall when both legs break and fight on from the ground, and die with Fallout 4's animations. They fight by
Fallout 4's rules: they take cover, lean out, fire blind, flank, dodge, run from grenades and throw their own. Melee fighters chain swings, circle and parry.

**Deathclaws:** Fallout 4's movement, attacks, dodges, roars and deaths, on New Vegas's deathclaw.

Gun damage and armour stay New Vegas's. Your melee blows are slower and hit harder, and the bash does Fallout 4's damage.

## Keys

| | |
|---|---|
| Run (Shift), while moving forward | sprint; press again to stop. It uses AP |
| Left Alt, tapped | bash with the gun; with the gun away, draw it |
| Left Alt, held | ready a grenade or mine; let go to throw it. With none, a bash |
| Left Alt, in a scope | hold your breath (uses AP) |
| a hotkeyed stimpak or Stealth Boy | used by hand |

Left Alt is Block in New Vegas; the right mouse button still aims and blocks. Another key: `[Melee] iKey` and `[Scope] iSteadyKey` in the INI.

## Settings

`Data\NVSE\Plugins\NVCombat.ini` has a switch for nearly every part, with a comment on each. Change it, save, and start the game again. The two biggest:
`[AI] bF4Behaviour=0` gives people New Vegas's own behaviour back, `[Deathclaw] bF4Deathclaws=0` its deathclaws.

## Other mods

Expect clashes with mods that change the same things: recoil, spread or sway plugins, weapon inertia (set `[Camera] bWeaponSway=0`), sprint or bullet time
mods, movement overhauls, animation packs for people or the player, combat AI overhauls, crosshair replacers (`[Crosshair] bEnabled=0`). Very few have been tried.
Tale of Two Wastelands is untested.

## Uninstall

Remove both parts. The mod is written to leave nothing in your saves, but load one from before it if you can.

## Reporting a problem

On Nexus or at https://github.com/momusdigital/nv-combat/issues. Say what happened and what you expected, and add `NVCombat.log` from New Vegas's folder. If the
Animation Builder failed: `NV Combat Animations.log`, which it leaves beside itself. Look through a log first: it can hold folder names, and with them your Windows user name.

## Licence and credits

The plugin and the Animation Builder's scripts are open source (MIT). The builder uses HavokLib's Havok Toolset by Lukas Cone (GPL 3, a separate program, unmodified),
Python, NumPy and PyFFI; their licences are in its folder. Made by Momus Digital with AI coding agents (Claude by Anthropic).
Fallout belongs to Bethesda Softworks; this project isn't connected to them.
