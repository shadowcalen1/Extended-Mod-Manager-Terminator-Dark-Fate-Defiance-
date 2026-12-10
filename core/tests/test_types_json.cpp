// test_types_json.cpp: the load-type files behind the drop-down (types_json.cpp, audit 1 Dec): saving keeps the rest of
// tdfmm.json, a broken file is kept aside, the author's default is read from mod.json
#include <cassert>
#include <cstdio>
#include <cstring>
#include <string>
#include "../../engine/src/util.hpp"
#include "../types_json.h"
using namespace tdfmm;
static std::wstring W(const std::string &s) { return std::wstring(s.begin(), s.end()); }
static std::string rd(const fs::path &p) { std::string t; read_file(p, t); return t; }
static std::string got;
static void cb(void *, const char *f, int m) { got += std::string(f) + "=" + std::to_string(m) + ";"; }
int main() {
  fs::path d = fs::temp_directory_path() / "tdfmm_test_types_json";
  fs::remove_all(d);
  fs::create_directories(d / "game" / "mods" / "authored");
  auto tj = d / "tdfmm.json";
  // no file yet: -1; the first save makes one
  assert(tj_load(W(tj.string()).c_str(), cb, nullptr) == -1);
  assert(tj_save(W(tj.string()).c_str(), "a", 2) == 1);
  got.clear(); assert(tj_load(W(tj.string()).c_str(), cb, nullptr) == 1 && got == "a=2;");
  // the rest of the file is kept: another mod's entry, a per-file override, an unknown key
  write_file(tj, "{\n  \"a\": {\"files\": {\"x.xml\": \"replace\"}, \"mode\": \"merge\"},\n  \"b\": {\"mode\": \"append\"},\n  \"note\": 5\n}\n");
  assert(tj_save(W(tj.string()).c_str(), "a", 1) == 1);
  std::string t = rd(tj);
  assert(t.find("\"x.xml\": \"replace\"") != std::string::npos && t.find("\"note\": 5") != std::string::npos);
  got.clear(); tj_load(W(tj.string()).c_str(), cb, nullptr);
  assert(got == "a=1;b=1;");
  // an entry that isn't an object is replaced; a new folder is added
  write_file(tj, "{\"a\": \"merge\"}");
  assert(tj_save(W(tj.string()).c_str(), "a", 2) == 1 && tj_save(W(tj.string()).c_str(), "new mod", 0) == 1);
  got.clear(); tj_load(W(tj.string()).c_str(), cb, nullptr);
  assert(got == "a=2;new mod=0;");
  // a broken file: -2 when read; kept as .bad at the next save, which starts a new file
  write_file(tj, "{ not json");
  assert(tj_load(W(tj.string()).c_str(), cb, nullptr) == -2);
  assert(tj_save(W(tj.string()).c_str(), "c", 0) == 2);
  assert(rd(d / "tdfmm.json.bad") == "{ not json");
  got.clear(); tj_load(W(tj.string()).c_str(), cb, nullptr); assert(got == "c=0;");
  // the author's default
  write_file(d / "game" / "mods" / "authored" / "mod.json", "{\"name\": \"x\", \"tdfmm\": {\"mode\": \"append\"}}");
  assert(tj_author_mode(W((d / "game").string()).c_str(), "authored") == 1);
  assert(tj_author_mode(W((d / "game").string()).c_str(), "missing") == -1);
  // mods.json folders
  write_file(d / "mods.json", "[{\"enabled\": true, \"folder\": \"m1\"}, {\"enabled\": false, \"folder\": \"m2\"}]");
  char buf[64];
  assert(tj_folders(W((d / "mods.json").string()).c_str(), buf, sizeof buf) == 2 && !strcmp(buf, "m1") && !strcmp(buf + 3, "m2") && !buf[6]);
  fs::remove_all(d);
  // ---- the advanced mode: classes, presets, allow_remove saved beside the load type and read back
  {
    auto tj2 = d / "adv.json";
    std::string g = "{\n    \"Some Mod\": {\n        \"mode\": \"merge\",\n        \"files\": { \"a/*.xml\": \"replace\" }\n    }\n}\n";
    write_file(tj2, g);
    int cls[TJ_CLASSES];
    for (int i = 0; i < TJ_CLASSES; i++) cls[i] = -1;
    cls[7] = 3;   // icons off
    tj_custom cu;
    cu.has = 1, cu.preset = -1, cu.mode = 0;
    for (int i = 0; i < TJ_CLASSES; i++) cu.classes[i] = -1;
    cu.classes[0] = 2;   // campaign replace, kept for Custom
    assert(tj_save_adv(W(tj2.string()).c_str(), "some mod", 1, cls, 0, 4 | 8, &cu) == 1);   // another case: the same entry
    std::string t = rd(tj2);
    assert(t.find("\"preset\": \"new_content_only\"") != std::string::npos && t.find("\"icons\": \"off\"") != std::string::npos);
    assert(t.find("\"custom\"") != std::string::npos && t.find("\"campaign\": \"replace\"") != std::string::npos);
    assert(t.find("\"off_in\"") != std::string::npos && t.find("\"legion\"") != std::string::npos && t.find("\"canada\"") != std::string::npos);
    assert(t.find("\"allow_remove\": false") != std::string::npos && t.find("\"files\"") != std::string::npos && t.find("some mod") == std::string::npos);
    static std::string seen;
    auto f = [](void *, const char *folder, int preset, const int *c, int rm, int off, const tj_custom *k) {
      seen = std::string(folder) + ":" + std::to_string(preset) + ":" + std::to_string(c[7]) + ":" + std::to_string(rm) + ":" + std::to_string(off) +
             ":" + std::to_string(k->has) + std::to_string(k->mode) + std::to_string(k->classes[0]);
    };
    assert(tj_load_adv(W(tj2.string()).c_str(), f, nullptr) == 1 && seen == "Some Mod:1:3:0:12:102");
    assert(tj_save_adv(W(tj2.string()).c_str(), "Some Mod", -1, nullptr, -1, 0, nullptr) == 1);   // all unset: keys removed
    t = rd(tj2);
    assert(t.find("preset") == std::string::npos && t.find("classes") == std::string::npos && t.find("allow_remove") == std::string::npos && t.find("\"mode\": \"merge\"") != std::string::npos);
    // the classes and what they take
    assert(!strcmp(tj_class_id(0), "campaign") && !strcmp(tj_class_name(4), "Squad levels"));
    int m[TJ_MODES];
    assert(tj_class_modes(0, m, TJ_MODES) == 3 && m[0] == 2 && m[1] == 3 && m[2] == 5);   // campaign: Replace, Off
    assert(tj_class_modes(5, m, TJ_MODES) == 4 && m[1] == 4);                  // shops: Merge, Add new items, ...
    assert(tj_effective(0, -1, 0) == 2);   // campaign on a Merge mod: Replace
    assert(tj_effective(2, 1, 0) == 1);    // units, Add new content only: Add only
    assert(tj_effective(5, 1, 0) == 4);    // shops, Add new content only: Add new items
    assert(tj_effective(7, 1, 0) == 3);    // icons, Add new content only: Off
    assert(tj_effective(7, -1, 1) == 3);   // icons on an Add only mod: Off, shown as Add only (6 Dec)
    assert(tj_class_off_adds(7) && !tj_class_off_adds(0) && !tj_class_off_adds(2));
    // a mod's files by class
    fs::create_directories(d / "game" / "mods" / "classy" / "basis" / "textures" / "ui" / "pictures");
    fs::create_directories(d / "game" / "mods" / "classy" / "dlc" / "Resistance" / "basis" / "spawns");
    write_file(d / "game" / "mods" / "classy" / "basis" / "textures" / "ui" / "pictures" / "x.dds", "x");
    write_file(d / "game" / "mods" / "classy" / "dlc" / "Resistance" / "basis" / "spawns" / "m.swt", "x");
    write_file(d / "game" / "mods" / "classy" / "mod.json", "{}");
    write_file(d / "game" / "mods" / "classy" / "basis" / "plugin_data.xyz", "x");   // a type the game doesn't have
    int counts[TJ_CLASSES + 1];
    assert(tj_mod_class_counts(W((d / "game").string()).c_str(), "classy", counts) == 0 && counts[7] == 1 && counts[0] == 1 && counts[2] == 0);
    assert(counts[TJ_CLASSES] == 1);   // Others
  }
  printf("types_json: all checks passed\n");
  return 0;
}
