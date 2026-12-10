# Making a GitHub release

1. **Version.** Set the same version in `core/core.cpp` (`CORE_VERSION`), `loader/loader.c` (`LOADER_VERSION`) and
   `installer/setup.c` (`SETUP_VERSION`). A beta keeps the plain number there (`0.2.0`) and adds the suffix only to
   the release (`0.2.0-beta1`).
2. **Build and test:** `sh build_all.sh`. All offline tests must pass.
3. **Check in the game** (Steam; GOG if you have it). Copy the built files over an installed manager, or make the
   release first (step 4) and install from its folder:
   - setup: Install, the game starts, the core asks for approval once;
   - MODS: the manager first and enabled, its description shows a status; the load-type drop-down works and each
     enabled mod's row shows its type; changing a type asks to restart on BACK, and No undoes the change;
   - two mods that change the same file both apply (the merge report in
     `Documents\My Games\Terminator Dark Fate\logs\tdfmm_merge_report.txt`);
   - setup: Collect logs, Uninstall (the game runs without the manager), Install again.
4. **Pack:** `python3 installer/make_release.py . ../tdfmm_release_<version> <version>`. It refuses if the versions
   in step 1 disagree.
5. **Publish:** commit, tag and upload:

   ```sh
   git tag v<version> && git push origin v<version>
   gh release create v<version> --prerelease --title "<version>" --notes-file notes.md \
     ../tdfmm_release_<version>/tdfmm_manager-<version>.zip \
     ../tdfmm_release_<version>/tdfmm_for_mod_authors-<version>.zip \
     ../tdfmm_release_<version>/tdfmm_setup-<version>.zip \
     ../tdfmm_release_<version>/SHA256SUMS.txt
   ```

   (Or on github.com: Releases → Draft a new release, pick the tag, attach the four files; `tdfmm_setup-<version>.zip` is for players of the Steam Workshop
   release, docs/STEAM.md.) Drop `--prerelease`
   for a stable release. GitHub adds the "Source code" zips itself.

## Release notes

Keep them short; players read the top only.

```markdown
**Players:** download `tdfmm_manager-<version>.zip` and extract it into the game's `mods` folder, so that you get
`mods\tdfmm_manager\mod.json` (Windows' "Extract All" suggests a new folder: change it to `mods` itself), then run
`mods\tdfmm_manager\install\tdfmm_setup.exe` → Install / update. Full guide: README.txt in the folder.
**Updating:** extract over the old folder and run the setup again.

Changes: ...

Your antivirus or Windows SmartScreen may warn about the setup or `dbghelp.dll`: the loader works by sitting beside
the game's exe, a pattern some scanners flag. The files are built from this repository's source and are
reproducible: `SHA256SUMS.txt` lists their checksums.
```
