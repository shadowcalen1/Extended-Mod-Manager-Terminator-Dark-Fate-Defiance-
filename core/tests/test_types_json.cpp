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
  printf("types_json: all checks passed\n");
  return 0;
}
