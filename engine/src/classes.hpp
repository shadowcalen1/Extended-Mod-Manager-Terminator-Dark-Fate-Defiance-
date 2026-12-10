// classes.hpp - classes of files for the advanced mode (0.3, 📄5.3m §1): which class a path is in, the load types each
// class can take, and the presets
#pragma once
#include <set>
#include <string>
#include <vector>
#include "util.hpp"

namespace tdfmm {

struct ClassDef {
  const char *id;      // as in tdfmm.json "classes"
  const char *name;    // as the menu shows it
  std::vector<const char *> patterns;   // globs on the layer-relative path (first class whose pattern matches wins)
  std::vector<Mode> modes;              // what the class can take; the first is its default
};

const std::vector<ClassDef> &class_defs();
const ClassDef &class_of(const std::string &key);   // "extras" or "others" when no pattern matches
const ClassDef *class_by_id(const std::string &id);
bool class_allows(const ClassDef &c, Mode m);
// icons, music, extras: whole files that aren't merged, where Off already keeps the mod's new files (nothing else can
// stand in for them) and hides only its replacements, which is what Add only means; the menu calls it Add only
// (user, 6 Dec), and Add only asked of them gives Off
bool off_is_add_only(const ClassDef &c);
// a preset's load type for a class; false: the preset leaves the class to the mod's load type
bool preset_mode(const std::string &preset, const std::string &cls, Mode &out);
bool known_preset(const std::string &preset);

}  // namespace tdfmm
