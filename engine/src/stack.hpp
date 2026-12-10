// stack.hpp - the game's own file sources in mount order (📄5.3f "The stack"), and the mods
#pragma once
#include <map>
#include <memory>
#include "json.hpp"
#include "pak.hpp"

namespace tdfmm {

struct Source {
  std::string label;  // e.g. "localization/en/patch_004_dlc3.pak"
  Pak *pak = nullptr;
  fs::path dir;                            // when a folder
  std::map<std::string, fs::path> files;   // folder index: norm path -> file
  bool loc = false;                        // a localization source (language-specific)
};

struct Copy {
  const Source *src = nullptr;
  std::string key;
};

class Game {
 public:
  bool open(const fs::path &game_dir, const std::string &lang, std::string &err);
  // every copy of a path among a mode's game sources, oldest (lowest priority) first. dlc "" = base mode
  std::vector<Copy> copies(const std::string &key, const std::string &dlc = "") const;
  bool read(const Copy &c, std::string &out, std::string &err) const;
  const std::vector<std::string> &dlcs() const { return dlc_names_; }
  const fs::path &dir() const { return dir_; }
  const std::string &lang() const { return lang_; }
  std::vector<std::string> source_labels() const;
  std::vector<std::string> all_keys(const std::string &dlc = "") const;  // every path in a mode's sources

 private:
  bool add_pak(std::vector<Source> &v, const fs::path &p, bool loc, std::string &err);
  void add_dir(std::vector<Source> &v, const fs::path &p, bool loc);
  void add_pak_folder(std::vector<Source> &v, const fs::path &folder, const std::string &first, bool loc, std::string &err);
  fs::path dir_;
  std::string lang_;
  std::vector<std::unique_ptr<Pak>> paks_;
  std::vector<Source> base_;
  std::map<std::string, std::vector<Source>> dlc_;
  std::vector<std::string> dlc_names_;
};

// one file of a mod, in one of its layers
struct ModFile {
  fs::path file;
  std::string rel;   // path inside the layer, as written (case kept), '/' separators
  bool loc = false;  // from localization\<lang>\basis_<lang>\ (else basis\ or dlc\<D>\basis\)
  std::string stamp; // "<size> <time>" taken when the folder was walked, for the manifest; empty if it couldn't be read
  // the mod's slot-type map (📄5.3n), set on its slot tables (inventory_items, weapon_slots) when the mod has one
  std::shared_ptr<const std::map<std::string, std::string>> slot_map;
};

// the folder inside a mod for the manager's own files (user, 8 Dec: "EMM Files"; the game doesn't mount it), and the
// slot-type map in it: one "from = to" per line (or two columns split by a tab or spaces); '#' starts a comment
extern const char *EMM_DIR;
extern const char *SLOT_MAP_FILE;
// parse a slot-type map; lines that aren't two names are listed in `bad` (1-based line numbers)
std::map<std::string, std::string> parse_slot_map(const std::string &text, std::vector<int> *bad = nullptr);
// read a mod's file as the merge sees it: its slot types replaced when it has a slot-type map
bool read_mod_file(const ModFile &f, std::string &out, int *mapped = nullptr);

struct Mod {
  std::string folder;  // as in mods.json
  std::string name;    // mod.json "name"
  fs::path dir;
  bool workshop = false;
  Json tdfmm;          // mod.json "tdfmm" block
  Json user;           // tdfmm.json override for this folder
  Mode default_mode = Mode::Replace;   // with no player or author setting (Options::default_mode)
  bool class_rules = true;             // Options::class_rules
  std::map<std::string, ModFile> base;                       // basis\ and localization layers (loc wins on a clash)
  std::map<std::string, std::map<std::string, ModFile>> dlc;  // dlc\<D>\basis\ and dlc\<D>\localization\<lang>\basis_<lang>\, by lower-case DLC name
  std::shared_ptr<const std::map<std::string, std::string>> slot_map;   // EMM Files\slot_types.txt (📄5.3n), if any
  std::vector<int> slot_map_bad;                                        // its lines that couldn't be read
  Mode mode_for(const std::string &key) const;
  // the mod's load type before the per-class rules (its "mode", or the default)
  Mode base_mode() const;
  // "Allow mod to remove content" (📄5.3m §2): a full copy's removals apply; on unless the player or author says false
  bool allow_remove() const;
  // Run in (📄5.3m §3): the game modes the mod runs in. "off_in" (player first, then author) lists the modes it
  // doesn't: "base" (the main campaign and skirmish) or a DLC folder name (resistance = Uprising, legion, canada),
  // any case. A mode left out runs. dlc "" = base mode.
  bool runs_in(const std::string &dlc) const;
  // the load type of `key` in a mode's view: Off where the mod doesn't run
  Mode mode_in(const std::string &key, const std::string &dlc) const { return runs_in(dlc) ? mode_for(key) : Mode::Off; }
};

// enabled mods from mods.json, TOP FIRST (as listed); the composite and the manager's own entry are left out
bool load_mods(const fs::path &game_dir, const fs::path &workshop_dir, const fs::path &mods_json, const std::string &lang,
               std::vector<Mod> &out, std::vector<std::string> &notes, std::string &err);

}  // namespace tdfmm
