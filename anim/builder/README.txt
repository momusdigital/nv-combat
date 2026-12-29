NV Combat Animation Builder 0.1.0 (PRE-BETA)
============================================

NV Combat uses Fallout 4's animations. They belong to Fallout 4, so they don't come with the mod: this program makes
them on your PC, from your own copy of Fallout 4.

It has finished on one real Windows PC so far, with today's Steam version of Fallout 4 and with the old 1.10.163, so
there is no need to downgrade. If it fails, please tell us, and add the file "NV Combat Animations.log" that it leaves
beside itself: https://github.com/momusdigital/nv-combat/issues

You need:
  - Fallout 4 and Fallout: New Vegas, both installed
  - 5 GB of free space

To use it:
  1. Unpack the whole zip into a folder of its own, not inside Program Files. Don't start it from inside the zip.
  2. Double-click NVCombatAnimBuilder.exe. Windows may warn that it doesn't know the program, and an antivirus may
     stop it: then allow this folder and run it again. It finds both games by itself.
     Leave the window open until it says "done": half an hour to an hour on most PCs.
  3. There is a new folder next to it: "NV Combat Animations". Install that as a mod in your mod manager, or copy
     what is in it into New Vegas's Data folder. If the window didn't say "done", don't install it: run this again.

If it can't find a game, run it from a command prompt and say where the game's Data folder is:
  NVCombatAnimBuilder.exe --f4-data "D:\Games\Fallout 4\Data" --nv-data "D:\Games\Fallout New Vegas\Data"
Other options: --out "folder" (where to put the files).

Nothing is sent anywhere, and nothing in your game folders is changed.

The "havok" folder holds HavokLib's Havok Toolset, which reads Fallout 4's animation files. It's free software
under the GNU GPL version 3 (see havok\LICENSE and havok\SOURCE.txt).
