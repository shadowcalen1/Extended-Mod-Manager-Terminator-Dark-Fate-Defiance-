#include "classes.hpp"

#include <cstring>

namespace tdfmm {

static const std::set<std::string> &game_exts() {   // the file types in the game's own archives (survey, 3 Dec)
  static const std::set<std::string> s = {"wav", "dds", "model", "lbox", "nei", "material", "psyfx", "tga", "xml", "anim",
      "txt", "swp", "swt", "fnt", "sws", "png", "path", "bak", "land", "physx", "grass", "limits", "lighting", "set",
      "clusters", "ogg", "bmp", "ani", "config", "shader", "psd", "lua", "hlsl", "json", "preset", "mld", "compute",
      "bin", "gfa", "xmdl", "pre", "hdr", "toml", "fbx", "ttf", "sfk", "psb", "ini", "cfg", "csv", ""};
  return s;
}

#define SP "scripts/species/"
const std::vector<ClassDef> &class_defs() {
  static const std::vector<Mode> TABLES = {Mode::Merge, Mode::Append, Mode::Replace, Mode::Off};
  static const std::vector<ClassDef> v = {
      // first match wins: the narrow classes before the wide ones
      {"factions", "Factions", {SP "forces*", SP "global_map_factions*", "scripts/json/global_map_config.json"},
       {Mode::Merge, Mode::Replace, Mode::Off}},
      {"levels", "Squad levels", {SP "exp_levels*"}, TABLES},
      {"text", "Text", {"locale/**"}, TABLES},
      {"campaign", "Campaign",
       {"spawns/*.swt", "spawns/*.sws", "scripts/lua/**", "scripts/json/**", "scripts/global_map*", SP "global_map*",
        SP "encyclopedia*", "textures/global_map/**", "materials/global_map/**", "models/global_map/**",
        "textures/ui/pictures/global_map/**", "sounds/dialogs/**", "predefinedsaves/**"},
       {Mode::Replace, Mode::Off, Mode::Combine}},
      {"shops", "Shops", {SP "shop*", SP "reinforcements*", "scripts/invs*", SP "invs*", SP "*presets*"},
       {Mode::Merge, Mode::AddNew, Mode::Replace, Mode::Off}},
      {"weapons", "Weapons",
       {SP "guns*", SP "ammunition*", SP "gun_mounts*", SP "weapon_slots*", SP "*gun_upgrades*", SP "inventory_items*",
        "models/weapons/**", "textures/weapon*/**", "materials/weapons/**", "materials/ammo/**", "sounds/gun/**",
        "sounds/tank_gun/**", "sounds/blast/**", "sounds/xplodes/**", "scripts/lboxes/models/weapons/**", "scripts/effects*/**",
        "textures/effects/**"},
       TABLES},
      {"icons", "Icons", {"textures/ui/pictures/**"}, {Mode::Replace, Mode::Off}},
      {"units", "Units",
       {SP "**", "models/vehicles*/**", "models/infantry*/**", "models/preview/**", "textures/vehicle*/**",
        "textures/infantry*/**", "textures/people/**", "materials/vehicles*/**", "materials/infantry*/**",
        "materials/pants/**", "animations/**", "scripts/lboxes/**", "sounds/voices/**", "scripts/voices/**",
        "preview_config/**", "sounds/tech/**", "sounds/vehicles/**"},
       TABLES},
      {"music", "Music", {"sounds/themes/**", "scripts/themes.xml", "sounds/music/**"}, {Mode::Replace, Mode::Off}},
      {"interface", "Interface",
       {"scripts/ui/**", "textures/ui*/**", "textures/mainmenu/**", "textures/cursors/**", "fonts/**", "materials/main_menu/**"},
       {Mode::Merge, Mode::Replace, Mode::Off}},
      {"maps", "Maps",
       {"spawns/**", "textures/minimaps/**", "textures/tiles/**", "models/buildings/**", "models/props/**", "models/plants/**",
        "models/other/**", "textures/buildings/**", "textures/props/**", "textures/plants/**", "textures/roads/**",
        "textures/cliffs/**", "textures/decals*/**", "textures/water/**", "textures/environment/**", "textures/snow/**",
        "textures/grass/**", "textures/stones/**", "textures/liquides/**", "textures/luts/**", "textures/spots/**",
        "materials/roads/**", "materials/props/**", "materials/decals/**", "materials/buildings/**", "materials/cliffs/**",
        "materials/plants/**", "sounds/level/**", "sounds/back/**", "brushes/**"},
       {Mode::Replace, Mode::Off, Mode::Combine}},
      {"extras", "Extras", {}, {Mode::Replace, Mode::Off}},
      {"others", "Others", {}, {Mode::Replace}},
  };
  return v;
}
#undef SP

const ClassDef &class_of(const std::string &key) {
  auto &v = class_defs();
  std::string e = ext_of(key);
  if (!game_exts().count(e)) return v.back();   // a type the game doesn't have: Others
  for (auto &c : v)
    for (auto *p : c.patterns)
      if (glob_match(p, key)) return c;
  return v[v.size() - 2];   // Extras
}

const ClassDef *class_by_id(const std::string &id) {
  for (auto &c : class_defs()) if (id == c.id) return &c;
  return nullptr;
}

bool class_allows(const ClassDef &c, Mode m) {
  for (auto x : c.modes) if (x == m) return true;
  return false;
}

bool off_is_add_only(const ClassDef &c) {
  return !strcmp(c.id, "icons") || !strcmp(c.id, "music") || !strcmp(c.id, "extras");
}

bool known_preset(const std::string &p) { return p == "mod_default" || p == "new_content_only" || p == "replace_all" || p == "combine"; }

bool preset_mode(const std::string &preset, const std::string &cls, Mode &out) {
  if (preset == "replace_all") return out = Mode::Replace, true;
  if (preset == "combine") {   // experimental: campaign scripts and maps combined, everything else as the mod says
    if (cls == "campaign" || cls == "maps") return out = Mode::Combine, true;
    return false;
  }
  if (preset == "new_content_only") {   // new units and weapons, added to shops; everything else stays (user, 3 Dec)
    if (cls == "units" || cls == "weapons" || cls == "levels" || cls == "text") return out = Mode::Append, true;
    if (cls == "shops") return out = Mode::AddNew, true;
    if (cls == "others") return false;
    return out = Mode::Off, true;
  }
  return false;   // mod_default: each class from the mod's load type
}

}  // namespace tdfmm
