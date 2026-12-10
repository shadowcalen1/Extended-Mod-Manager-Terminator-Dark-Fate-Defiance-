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

### Classes, presets and removals (manager 0.3)

Every file belongs to one **class** (first match wins): `factions`, `levels` (squad level-ups), `text`, `campaign`,
`shops`, `weapons`, `icons`, `units`, `music`, `interface`, `maps`, `extras`, and `others` (file types the game
doesn't have, such as a plugin's own data). Set a class's load type with `classes`, or start from a `preset`:

```json
"tdfmm": { "mode": "merge", "preset": "new_content_only", "classes": { "icons": "off" }, "allow_remove": false }
```

- Load types: `merge`, `append` (*Add only*), `combine` (*experimental*, campaign and maps only: see below), `add_new` (shops only: *Add new items*, puts new squads, vehicles and
  items into existing shop lists), `replace`, `off` (the class isn't loaded; the game's copy, or the next mod's, is used).
- Not every class takes every type. Campaign, maps, icons, music and extras: `replace` or `off` (they can't be merged).
  For icons, music and extras, `off` keeps your new files (ones the game and the mods below don't have) and hides only
  your replacements, so the menu shows it as *Add only*, and `append` there means `off`.
  Factions and interface: `merge`, `replace`, `off`. Shops: `merge`, `add_new`, `replace`, `off`. Others: always
  `replace`. A type a class can't take falls back to the nearest one it can.
- Presets: `mod_default`, `new_content_only` (units, weapons, levels and text *Add only*, shops *Add new items*,
  everything else off), `replace_all` and `combine` (campaign and maps *Combine*).
- `combine` (experimental): your mission triggers' spawned units (`a_spawnUnitGroupToZone`, between each wait, jump,
  label and end) and maps' placed units (`.units.swp`) are mixed into the first mod below you that isn't set to
  Combine (with none, it acts as Replace; the game's own units are never mixed in): the same spawn in both once, then
  equal shares up to the average count. That mod's triggers, structure and names are kept; units its script names, one
  unit per group, and a tractor with its trailer stay. A placed squad (its squad record and the soldiers sharing its
  `squad_id`) is taken whole from one mod, never mixed. Several Combine mods above one mod all mix into it.
- Order: `files` patterns, then `classes`, then `preset`, then `mode`. The player's choice in the menu beats yours.
- `allow_remove` (default `true`): when `false`, rows, columns, triggers and variables missing from your copy of a
  file are kept instead of removed (see full-copy removals above).
- `off_in`: the game modes your mod doesn't run in, e.g. `"off_in": ["legion", "canada"]`. Modes: `base` (the main
  campaign and skirmish; `campaign` also works), `resistance` (Uprising; `uprising` also works), `legion`, `canada`.
  Leave it out to run everywhere. In a mode it's off in, your files count as Off. Files only your mod has still load
  (nothing else can stand in for them).
- Factions: the game holds at most 20 forces. If a merge would give more, the manager uses the top mod's faction
  files whole and says so.

### Slot-type links (experimental)

An item fits a slot only when its `slot_type` list names the slot's type, so weapons from mods that name their slot
types differently don't fit each other's squads. A mod can say how its own slot types map onto the game's in
`EMM Files\slot_types.txt` (a folder the game doesn't load), one pair per line:

```
inf_rpg = rpg
inf_grenade_launcher = hand_gl
```

Before the merge, those names are replaced in that mod's `slot_type` cells only (`inventory_items`, `weapon_slots`, all
its layers), as whole names; nothing else in the mod changes. `#` starts a comment. Players can fill the file with
*SUGGEST SLOT LINKS* in ADVANCED, which traces the mod's new infantry weapons to the game's and adds only lines the
file doesn't have, then edit it by hand. Vehicle weapons aren't suggested yet.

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

### A settings page (manager 0.3.1)

If your DLL has settings, it can give them a page in the game's settings window: **Settings → MODS** lists every mod
that registered one in a drop-down, and shows the picked mod's page. The manager only gives you the place: your DLL
draws the page, keeps its values where it likes and applies them. In `tdfmm_plugin_load`:

```c
HMODULE core = GetModuleHandleW(L"tdfmm_core.dll");
tdfmm_settings_register_fn reg = core ? (tdfmm_settings_register_fn)GetProcAddress(core, "tdfmm_settings_register") : 0;
static tdfmm_settings_page page = {sizeof(tdfmm_settings_page), "My mod", my_open, my_close, my_click, NULL};
if (reg) reg(&page);   /* no manager, or an older one: no page, nothing else changes */
```

`open(ctx, page, window)` is called when the player picks your mod: build your widgets under `page` (the area from
366,236 to 1554,890 of the window's 1920x1080 layout). `close(ctx)` is called when another mod or tab is picked or
the window closes: hide or remove what you built. To get clicks on a button of yours in `click(ctx, button)`, pass it
to `tdfmm_settings_listen` (also exported by the core) while your page is open. Everything runs on the game's main
thread. Types: `tdfmm.h`.

## Checking your mod

Enable it with the mods it should work with, start the game, and read
`Documents\My Games\Terminator Dark Fate\logs\tdfmm_merge_report.txt`: every merged file, what each mod changed, and
every conflict with the winner.

## Licences

Your mod is yours: the manager is AGPL-3.0, but its licence doesn't reach the mods and plugins it loads or merges,
nor the merged files (`LICENSE-EXCEPTION.md`). `tdfmm.h` is MIT, so a plugin of any licence can include it.
