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
};

struct Mod {
  std::string folder;  // as in mods.json
  std::string name;    // mod.json "name"
  fs::path dir;
  bool workshop = false;
  Json tdfmm;          // mod.json "tdfmm" block
  Json user;           // tdfmm.json override for this folder
  Mode default_mode = Mode::Replace;   // with no player or author setting (Options::default_mode)
  std::map<std::string, ModFile> base;                       // basis\ and localization layers (loc wins on a clash)
  std::map<std::string, std::map<std::string, ModFile>> dlc;  // dlc\<D>\basis\ and dlc\<D>\localization\<lang>\basis_<lang>\, by lower-case DLC name
  Mode mode_for(const std::string &key) const;
};

// enabled mods from mods.json, TOP FIRST (as listed); the composite and the manager's own entry are left out
bool load_mods(const fs::path &game_dir, const fs::path &workshop_dir, const fs::path &mods_json, const std::string &lang,
               std::vector<Mod> &out, std::vector<std::string> &notes, std::string &err);

}  // namespace tdfmm
