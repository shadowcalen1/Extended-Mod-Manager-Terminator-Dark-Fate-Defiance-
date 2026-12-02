# TDFD Extended Mod Manager

Lets several mods for *Terminator: Dark Fate – Defiance* work together, and lets mods run their own code safely.

Without it, when two mods change the same file (a unit table, the string table, a script), the game uses only the
copy from the mod higher in the list. The manager merges those files instead, so every mod's changes apply, and
reports where two mods change the same value. It works inside the game's own MODS menu.

## Download

**Players:** get `tdfmm_manager-<version>.zip` from [Releases](../../releases) (not the "Source code" zips), extract
it into the game's `mods` folder and follow `mods\tdfmm_manager\README.txt`. The same text is in
[docs/README.md](docs/README.md).

**Mod authors:** `tdfmm_for_mod_authors-<version>.zip` has the guide ([docs/MODDING.md](docs/MODDING.md)), the
plugin header `tdfmm.h` and the notice kit.

Works on the Steam version; it should work on GOG (untested). A Steam Workshop release is planned; see
[docs/STEAM.md](docs/STEAM.md).

## What's in the repository

| Folder | What it is |
|---|---|
| `loader/` | `dbghelp.dll`, the small loader in the game's `bin` folder: forwards dbghelp to Windows, asks the player to approve each mod DLL, loads approved plugins, handles crashes while mod code runs. `tdfmm.h` is the plugin interface. |
| `core/` | `tdfmm_core.dll`, the manager itself, loaded as a plugin: runs the merge when the game mounts mods, keeps the manager first in the list, adds the load-type drop-down to the MODS menu. `resolve.c` finds what it needs in `game.dll` by structure, so it doesn't depend on one game build. |
| `engine/` | The merge engine (tables, `.swt` scripts, text, JSON), shared by the core, plus a command-line tool and its tests. |
| `installer/` | `tdfmm_setup.exe` (install, uninstall, collect logs) and `make_release.py`. |
| `manager_mod/` | The manager's own mod folder files (`mod.json`, icon). |
| `notice/` | The notice kit for mods that need the manager. |
| `docs/` | Player guide, author guide, releasing, Steam. |

Comments cite design notes as 📄IDs (e.g. 📄5.3j); those notes are the maintainer's and aren't in this repository.
The code and the docs here are meant to stand on their own.

## Building

Everything builds from Linux (or WSL) with zig as the Windows cross-compiler:

```sh
pip install ziglang==0.17.1
sh build_all.sh
```

This builds the loader, the core, the engine and the installer, and runs the offline tests (engine merge cases, the
MODS layout edit, the installer's `mods.json` edit). The builds are reproducible: the same source and zig version
give byte-identical files, so anyone can check a release against the source (`SHA256SUMS.txt` in each release).

Testing in the game needs the game; see `docs/RELEASING.md` for what to check before a release.

## Licence

GNU Affero General Public License v3.0 or later ([LICENSE](LICENSE)), with an additional permission
([LICENSE-EXCEPTION.md](LICENSE-EXCEPTION.md)): mods and DLL plugins that the manager loads or merges are not covered
and may use any licence, and neither are the merged files it generates. The plugin header `loader/tdfmm.h` is MIT.
`engine/third_party/miniz` is MIT (its own `LICENSE`).

Game files in `core/tests/` and `notice/basis/` are the game's own layout files (or edits of them), included for the
tests and the notice kit, as mods do; they belong to their owners.
