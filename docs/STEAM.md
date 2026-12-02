# The Steam Workshop release

The GitHub release and a Steam Workshop release are built from the same source. Only the packaging differs, and
nothing about the Workshop release belongs only to the current maintainer except the few things listed under
"Personal". Anyone can publish their own Workshop version from this repository.

**Status:** not built yet. The GitHub release is the only one so far. This file says how it's meant to work and
what's still missing, so it can be finished by whoever does it.

## How it differs

| | GitHub release | Workshop release |
|---|---|---|
| Manager files | the player copies `tdfmm_manager\` into `mods` | Steam downloads the item to `steamapps\workshop\content\1839950\<item id>\` and keeps it updated |
| Setup | inside the mod folder (`install\`) | shipped separately (a small download from the GitHub release), since the loader in `bin` must be installed once outside Steam |
| `mods.json` entry | folder name `tdfmm_manager` | the Workshop item id |
| Merged files | written into the manager's own folder | must go to a local folder in `mods\` (below) |

## Still to do before a Workshop release

1. **Merged files can't live in the Workshop folder.** Steam replaces that folder on updates and may verify it, so
   the core must write its merged files into a local mod folder in `mods\` (for example `mods\tdfmm_merged\`) and
   keep that folder first in the list, with the Workshop item enabled below it. The engine already supports an
   output folder separate from the manager's own (`Options::out` without `in_mod_folder`).
2. **The setup must find the manager in the Workshop folder** (Steam library folders from `libraryfolders.vdf`, then
   `workshop\content\1839950\<item id>\`) and use the item id in `mods.json`. The item id should come from a build
   setting, not the source, so a fork sets its own.
3. **Loader updates.** The loader in `bin` doesn't update with the Workshop item. The plan: at start the loader
   compares its version with the copy in the Workshop item and, if that is newer, tells the player to run the setup
   again; the setup checks that the new loader is signed (Ed25519) before copying it, because the loader is what
   asks the player to approve mod code. The signing key is personal (below); the public key is built into the
   setup.
4. A `make_release.py` target that packs the Workshop item folder (the manager without `install\`) and the separate
   setup download.

## Personal: never in the repository

- **The signing key** for loader updates. Each maintainer makes their own key pair; only the public key goes into
  the source. Keep the private key outside the repository folder (`.gitignore` also refuses `*.key`, `*.pem`,
  `*.sec`, `*.minisign`).
- **The Workshop item id and upload settings.** Keep them in `steam/local/` (ignored by git) or outside the
  repository.
- Your Steam account, obviously.

## Publishing your own Workshop version (a fork)

1. Make your own signing key pair and put your public key in the setup's source.
2. Build (`build_all.sh`) and pack the Workshop folder.
3. Publish it with the game's own `mod_publisher.exe`. It adds a `workshop` block to `mod.json` with the item id.
   **Never copy someone else's `workshop` block into your `mod.json`:** the publisher would upload over their item
   (it only warns). Start from this repository's `manager_mod\mod.json`, which has none.
4. Set your item id in the setup's build setting and publish the setup download.

Workshop items can't be transferred between Steam accounts, so a new maintainer publishes a new item and points
players to it.
