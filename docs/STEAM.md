# The Steam Workshop release

The GitHub release and a Steam Workshop release are built from the same source. Only the packaging differs, and
nothing about the Workshop release belongs only to the current maintainer except the few things listed under
"Personal". Anyone can publish their own Workshop version from this repository.

**Status:** manager 0.3.1. Published once as a private test item; that test found two faults, both fixed in 0.3.1
(with a local copy and the Workshop copy both enabled, the loader used the local one and refused the other; with the
local one disabled, it stayed dormant). The full Workshop flow (setup from the item, merged files in
`tdfmm_merged`) is still to be tested.

## How it differs

| | GitHub release | Workshop release |
|---|---|---|
| Manager files | the player copies `tdfmm_manager\` into `mods` | Steam downloads the item to `steamapps\workshop\content\1839950\<item id>\` and keeps it updated |
| Setup | inside the mod folder (`install\`) | the same file in the item's `install\`, and as a small separate download (`tdfmm_setup-<version>.zip`), since the loader in `bin` must be installed once outside Steam |
| `mods.json` entry | folder name `tdfmm_manager` | the Workshop item id |
| Merged files | written into the manager's own folder | `mods\tdfmm_merged\`, a local mod the core makes and keeps first in the list |
| Loader files | copied by the setup as they are | copied only with a good signature from the maintainer's key, and never older over newer |

## How it works

1. **Merged files.** When the manager's folder isn't in the game's `mods` folder, the core writes the merged files and
   the status into `mods\tdfmm_merged\` (its own `mod.json`, marked `"tdfmm": {"composite": true}`) and keeps that
   entry first and enabled; the Workshop item stays enabled below it (its entry is what starts the core). The game
   only finds mod folders when it starts, so the setup makes `tdfmm_merged` (empty) when it installs for a Workshop
   item.
2. **Which copy runs.** The loader uses the first *enabled* folder holding `tdfmm_manager.txt` (local or Workshop)
   and skips any other enabled copy, so a player who has both still gets one manager.
3. **Finding the item.** The setup finds the game (from its own place, Steam's libraries or GOG), then the item: the
   folder in `<library>\steamapps\workshop\content\1839950\` that holds `tdfmm_manager.txt` (the marker the loader
   uses too). So no item id is built in, and a fork's item is found the same way. Run from inside the item's
   `install\`, it uses that item.
4. **Loader updates.** The loader carries its version (`TDFMM_LOADER_VERSION x.y.z`). At game start it compares it with
   the copy in the manager's `install\` and, if that is newer, says once per version to run the setup again (it never
   replaces itself). The setup copies a Workshop copy's `dbghelp.dll` and `tdfmm_crash.exe` only if each has a
   `.sig` made with the key whose public half is built into the setup (`installer/signing_public_key.txt`), and
   refuses to put an older loader over a newer one. Ed25519 by Monocypher (`installer/monocypher/`, BSD-2/CC0).
5. **Packing.** `installer/make_release.py --workshop <repo> <out> <version> [--key <secret key file>]` writes the
   item folder, `tdfmm_setup-<version>.zip` and `SHA256SUMS.txt`. With `--key` it signs `install\dbghelp.dll` and
   `install\tdfmm_crash.exe` and checks the signatures against `signing_public_key.txt`; without it, sign them by
   dropping both files on `tdfmm_sign.exe` (it uses the key in `Documents\TDFMM signing key`).

## Publishing (maintainer)

1. Once: double-click `tdfmm_sign.exe` (or `tdfmm_sign keygen <secret key file> <public key file>`). Keep
   the secret file outside the repository and backed up; a new key means every player must run a new setup. Put the
   public key (64 hex digits) in `installer/signing_public_key.txt` and rebuild (`build_all.sh`).
2. Each release: set the versions (docs/RELEASING.md), `build_all.sh`, then `make_release.py --workshop`, and sign
   the two loader files (Packing, above).
3. Copy `<out>/tdfmm_manager/` into the game's `mods` folder under a name of its own (e.g. `tdfmm_manager_workshop`; the
   publisher only uploads from there, and wants the preview image, `preview.png`, inside the folder), keep that entry
   disabled in MODS, and publish it with the game's `mod_publisher.exe` (first time: it adds a `workshop` block with the
   new item id to that copy's `mod.json`; keep that copy for later updates, never commit the block). Attach
   `tdfmm_setup-<version>.zip` to the GitHub release for first-time Workshop players.

## Personal: never in the repository

- **The signing key** for loader updates. Each maintainer makes their own key pair; only the public key goes into
  the source. Keep the private key outside the repository folder (`.gitignore` also refuses `*.key`, `*.pem`,
  `*.sec`, `*.minisign`).
- **The Workshop item id and upload settings** (the `workshop` block `mod_publisher.exe` writes). Keep them in
  `steam/local/` (ignored by git) or outside the repository.
- Your Steam account, obviously.

## Publishing your own Workshop version (a fork)

1. Make your own signing key pair and put your public key in the setup's source.
2. Build (`build_all.sh`) and pack the Workshop folder.
3. Publish it with the game's own `mod_publisher.exe`. It adds a `workshop` block to `mod.json` with the item id.
   **Never copy someone else's `workshop` block into your `mod.json`:** the publisher would upload over their item
   (it only warns). Start from this repository's `manager_mod\mod.json`, which has none.
4. Publish the setup download. No item id needs setting: the setup finds any item holding `tdfmm_manager.txt`.

Workshop items can't be transferred between Steam accounts, so a new maintainer publishes a new item and points
players to it.
