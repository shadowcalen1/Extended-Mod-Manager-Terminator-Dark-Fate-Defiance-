// engine.hpp - builds the composite mod: every composed path folded over the enabled mods (📄5.3f)
#pragma once
#include <functional>
#include "stack.hpp"

namespace tdfmm {

// a change the core makes to a file after the merge (📄5.3j: the MODS menu's layouts get the load-type drop-downs):
// applied to what the game would load (the composite's result, else the top mod's copy, else vanilla), written to
// the composite under basis\<rel>. `id` goes into the manifest, so adding, removing or changing an edit rebuilds.
struct Edit {
  std::string rel;  // e.g. "scripts/ui/ModsManager/ModsManagerWindow.txt"
  std::string id;   // e.g. "load-type drop-downs 1"
  std::function<bool(std::string &text, std::string &note)> fn;  // false: leave the file alone (note says why)
};

struct Options {
  fs::path game, user, out, workshop, mods_json;
  std::string lang = "en";
  std::vector<Edit> edits;
  // the composite goes into an existing mod's own folder (the manager's, 📄5.3j, user 1 Dec: one entry in the list):
  // its own files are kept (mod.json, marker, bin\, its icon); only the files the last build listed in
  // tdfmm_generated.txt are removed before a rebuild, and no mod.json, icon or composite marker is written
  bool in_mod_folder = false;
  // a mod's load type when neither the player (tdfmm.json) nor its author (mod.json) set one: Replace, so the game
  // behaves as without the manager until the player turns merging on for a mod (user, 2 Dec)
  Mode default_mode = Mode::Replace;
  bool class_rules = true;   // hold each class to the load types it can take (📄5.3m); off only for the engine's tests of the merges themselves
};

struct FileResult {   // one merged path, by file name (a file's DLC layers fold together)
  std::string name;   // e.g. "strres.xml"
  bool written = false;   // false: the merge gave what the game loads anyway
  int mods_changed = 0, conflicts = 0;
};
struct BuildResult {
  int composed = 0, conflicts = 0, fallbacks = 0, edited = 0, mods = 0;  // mods: enabled mods taking part
  std::string report, manifest;
  std::vector<FileResult> files;
  std::vector<std::string> warnings;   // for the status, in the player's words (e.g. the factions check)
  int hidden = 0;                      // files not merged that the composite covers (a class Off or Add only)
  int missing_refs = 0;                // the reference check: squads, slots, shops naming something that isn't loaded
};

// the manifest alone (cheap: no file is read), to tell whether a rebuild is needed
bool build_manifest(const Options &o, std::string &manifest, std::string &err);
bool build_composite(const Options &o, BuildResult &res, std::string &err);

// for the core (📄5.3g): the game's language from the current profile ("en" if unknown)
std::string game_language(const fs::path &user_dir);
// put {"enabled": true, "folder": MERGED_FOLDER} first in mods.json (the merged files in a folder of their own, as the
// Steam release will need, docs/STEAM.md); `changed` says whether the file was rewritten
bool ensure_merged_first(const fs::path &mods_json, bool &changed, std::string &err);
// the same for any folder (the manager's, when the composite lives in it); entries for `retire` (the old separate
// merged-files folder) are switched off, so its old files stop overriding
bool ensure_first(const fs::path &mods_json, const std::string &folder, const std::string &retire, bool &changed, std::string &err);
// a mod's mod.json description with a status after its own text (📄5.3k: the manager shows its last merge in the
// MODS menu, which reads mod.json each time it opens); the part from STATUS_MARK on is replaced each time
extern const char *STATUS_MARK;  // "\n\nStatus: "
bool set_description_status(const fs::path &mod_json, const std::string &status, std::string &err);
// the status shown in the manager's description after a build: what was merged, conflicts, where the report is
std::string build_status(const BuildResult &r, const std::string &report_path);
// its parts: the written files and how many mods changed each ("strres.xml (4 mods), guns.xml (2 mods)"), and the
// files with conflicts ("a.xml, b.txt"); at most `max`, then ", and N more"
std::string merged_summary(const BuildResult &r, int max);
std::string conflict_summary(const BuildResult &r, int max);
// a short summary of the composite as last built (its manifest), or "" if there is none
bool read_text(const fs::path &p, std::string &out);

extern const char *ENGINE_VERSION;
extern const char *MERGED_FOLDER;  // "tdfmm_merged": the default folder for merged files outside the manager's own

}  // namespace tdfmm
