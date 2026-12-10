# TDFD Extended Mod Manager

Lets several mods for *Terminator: Dark Fate – Defiance* work together, and lets mods run their own code safely.

Without it, when two mods change the same file (a unit table, the string table, a script), the game uses only the
copy from the mod higher in the list, and the other mod's changes are lost. Two map mods, for example, hide each
other's map names. The manager merges those files instead, so every mod's changes apply, and tells you where two mods
change the same value.

It works with the game's own MODS menu: you enable, disable and order mods there as usual.

## Install

1. Extract the zip into the game's `mods` folder (for Steam, usually
   `C:\Program Files (x86)\Steam\steamapps\common\Terminator Dark Fate - Defiance\mods`), so that you get
   `mods\tdfmm_manager\mod.json`. Windows' "Extract All" suggests a new folder named after the zip: change it to the
   `mods` folder itself, or the manager ends up one folder too deep, where the game can't see it (the setup tells you
   if that happened).
2. Run `mods\tdfmm_manager\install\tdfmm_setup.exe` and click **Install / update**. It copies the loader
   (`dbghelp.dll`) into the game's `bin` folder and turns the manager on in your mods list. Windows may ask for
   administrator rights if the game is under `Program Files`.
3. Start the game. It asks once to approve the manager's core (`tdfmm_core.dll`): click **Yes**.

The manager keeps itself at the top of the MODS list. That's needed: its merged files must sit above every other mod.

## Use

- **Load type**, per mod: select a mod in MODS and pick in the drop-down under ENABLE/DISABLE. Each enabled mod's row
  shows its type where it used to say ENABLED.
  - **Replace** (default): the mod's files are used whole, exactly as without the manager.
  - **Merge**: the mod's changes to tables, scripts and text are merged with everyone else's, so two mods that change
    the same file can both apply.
  - **Add only**: the mod only adds new things (new units, new strings); its changes to existing ones are ignored.
  - **Add new content**: only the mod's new units, weapons and text, and its new squads, vehicles and items are put
    into the existing shops; everything else from it is left out.
  - **Custom**: shown when you've set the mod up in ADVANCED; picks your own setup again.
  Every mod starts as Replace (unless its author chose another type), so the game behaves as usual until you turn
  merging on for a mod. If something breaks after that, the mods you changed are where to look.
- **ADVANCED** in MODS opens a menu for the selected mod: a load type per part of the mod (units,
  weapons, shops, campaign, maps, text, icons, factions and more), presets to start from, the game modes it runs in
  (main game, Uprising, Legion, Canada), and whether its full copies of files may remove what they leave out. APPLY
  saves, RESET TO MOD DEFAULTS goes back to the author's setup, BACK leaves without saving.
- **Combine** (experimental, campaign and maps): the mod's mission spawns and placed units are mixed into the mod below
  it, an equal share from each, the same units only once.
- **SUGGEST SLOT LINKS** (experimental, in ADVANCED): lets the mod's infantry weapons fit other mods' squads when the
  two name their slot types differently. It adds suggestions to the mod's `EMM Files\slot_types.txt`; check and edit
  them there. They apply after a restart.
- Changing an enabled mod's type asks to restart when you press BACK: the merge runs at the game's start.
- **Status**: select *TDFD Extended Mod Manager* in MODS. Its description shows what the last start merged, any
  conflicts, and where the full report is.

## When something goes wrong

- **Full report:** `Documents\My Games\Terminator Dark Fate\logs\tdfmm_merge_report.txt` (what was merged, which mod
  won each conflict). Its *Reference check* lists what the game will look for and not find (a squad's slot, a shop
  entry, a vehicle's module or gun mount, a gun's ammunition). **Log:** `tdfmm_loader.log` in the same folder.
- **Bug reports:** run `tdfmm_setup.exe` and click **Collect logs for a bug report**. It puts one zip on your desktop
  with the logs, your mods list and settings; attach that to the issue.
- **Safe mode:** hold **Shift** while the game starts: no mod code runs this session, the manager's own included (the files it merged at the last start still apply).
- **A mod's code crashed the game while loading:** it's blocked at the next start, with a message. To allow it again,
  remove its line from `Documents\My Games\Terminator Dark Fate\mods\tdfmm_blocked.txt`.
- **Crashes with mod code running** aren't sent to the game's developers (they asked for that); a window shows which
  module crashed and where the crash files are.

## Update

Extract the new zip into `mods` the same way, replacing the old files, then run `tdfmm_setup.exe` → **Install /
update** again. The game asks once to approve the new core.

## Uninstall

Run `tdfmm_setup.exe` and click **Uninstall**. It removes the loader from `bin` and turns the manager off in your mods
list; your mods load as without it. Then delete the `mods\tdfmm_manager` folder if you like.

## Notes

- Works on the Steam version (current and the Workshop beta). It should work on GOG (untested: no Workshop there).
- After a game update the load-type drop-down may switch itself off until the manager is updated (the status says
  so); merging keeps working.
- Textures, models and maps can't be merged: for those the mod higher in the list wins, as without the manager.
- Licence: AGPL-3.0 or later, with an exception for mods (LICENSE-EXCEPTION.md). Source and releases: the project's GitHub page.
