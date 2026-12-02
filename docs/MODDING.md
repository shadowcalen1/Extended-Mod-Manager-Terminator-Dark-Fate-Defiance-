# Making mods for the TDFD Extended Mod Manager

Most mods need nothing special: the manager merges ordinary data mods as they are. This page is for authors who want
their mod to merge well, set a default load type, or ship code (DLLs).

## How your files are merged

The manager walks the enabled mods from the bottom of the list to the top. For each file a mod ships, it works out
what the mod *changed* compared with the game's own copy, and applies only that. Where two mods change the same value,
the one higher in the list wins, and the report lists it.

| Your file | What is merged |
|---|---|
| Excel-XML tables: `scripts/species/*.xml`, `locale/*.xml` (`strres.xml`, `global_map_points.xml`, …) | row by row (the first column is the key), then cell by cell (by column header) |
| `.swt` trigger scripts | variables by name, triggers by their `<Name>` (whole trigger) |
| other text (`.lua`, `.txt`, `.json`, UI layouts) | line by line; if two mods change the same lines, the higher mod's whole file wins |
| anything else (`.dds`, models, `.land`, `.swp`, …) | not merged: the higher mod's copy wins, as without the manager |

What this means for you:

- **You can ship only what you change.** A table or script with just your new or changed rows (or triggers) works;
  what you leave out is left alone. Full copies of the game's files work too.
- **A full copy removes what it leaves out.** When your file has at least 80% of the game's rows (or triggers and
  variables), the manager takes it as a full copy, as every mod made for the game alone is: a game row, column,
  trigger or variable missing from it was removed by you, so it is removed in the merge too, as when the game loads
  your file alone. Only things every version of the game had count, so a copy made on an older version doesn't remove
  what a later patch added. *Add only* never removes anything.
- **Old copies are fine.** A value equal to any version the game ever shipped doesn't count as a change, so a full
  copy made on an older game version doesn't bring back old text.
- **To delete a row**, add a column named `$delete` and put any value in it for that row.
- **Avoid reformatting** text files you copy from the game (reindenting, line endings): every line you touch counts as a
  change and conflicts more easily with other mods.

## Default load type

Put a `"tdfmm"` block in your `mod.json`. Players can still change it in the MODS menu.

```json
{
    "name": "My mod",
    "description": "...",
    "icon": "basis/mod_icon.dds",
    "tdfmm": { "mode": "append" }
}
```

`mode` is `merge`, `append` (shown as *Add only*: only new rows, strings, triggers count) or `replace` (your files
used whole; the default when neither you nor the player chose one). Per file, by game path (`*` within a folder name, `**` across folders):

```json
"tdfmm": { "mode": "merge", "files": { "locale/strres.xml": "append", "scripts/species/**": "replace" } }
```

## Shipping code (DLL plugins)

- Put DLLs in your mod's `bin\` folder. The loader loads them at the game's start (before the main menu), only after the
  player approves each exact file once. A changed DLL asks again.
- **Your mod must include the notice kit** (`for_mod_authors\notice_kit`: copy its `basis` folder into your mod). It
  adds a banner to the main menu telling players without the manager that your mod needs it; with the manager running,
  the banner is hidden. The loader refuses DLLs from mods without it. Ship the kit unchanged; identical copies from
  several mods don't conflict. A new kit is published when a game update changes the main menu.
- **Interface (`tdfmm.h`, ABI 1):** export `int tdfmm_plugin_load(const tdfmm_host *host)` (return 0 on success). It
  runs on the game's main thread. The host gives you a log function (lines go to `tdfmm_loader.log`, tagged with your
  DLL), the game, mod and user-data folders, your DLL's path, and `game.dll`'s build stamp. Check `host->size` before
  using newer fields: `on_mount` (loader 0.2.0) runs a function of yours before every file mount.
- A DLL without that export is loaded as is (its `DllMain` starts it).
- If your DLL crashes the game while loading, it's blocked at the next start, and the player is told. Crashes while
  mod code runs aren't sent to the game's developers.
- DLLs with a DefianceLoader manifest (`<name>.plugin.json`) are left to DefianceLoader.

## Checking your mod

Enable it with the mods it should work with, start the game, and read
`Documents\My Games\Terminator Dark Fate\logs\tdfmm_merge_report.txt`: every merged file, what each mod changed, and
every conflict with the winner.

## Licences

Your mod is yours: the manager is AGPL-3.0, but its licence doesn't reach the mods and plugins it loads or merges,
nor the merged files (`LICENSE-EXCEPTION.md`). `tdfmm.h` is MIT, so a plugin of any licence can include it.
