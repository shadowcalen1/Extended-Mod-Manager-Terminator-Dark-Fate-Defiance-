// types_json.cpp - the files behind the load-type drop-down, for ui.c (C), through the engine's JSON reader and writer
// (audit 1 Dec: ui.c had its own JSON scanner and edited tdfmm.json in place by string surgery). Plain C++ with no
// Windows calls, so core/tests/test_types_json.cpp runs it anywhere.
//   <user>\mods\tdfmm.json:  { "<mod folder>": { "mode": "merge" | "append" | "replace", ... }, ... }
//   a mod's mod.json:        { ..., "tdfmm": { "mode": ... } }   (the author's default)
#include <cstdio>
#include <cstring>
#include "../engine/src/json.hpp"
#include "../engine/src/util.hpp"
#include "../engine/src/classes.hpp"
#include "../engine/src/slotmap.hpp"
#include "types_json.h"

using namespace tdfmm;

static const char *KEYS[] = {"merge", "append", "replace", "off", "add_new", "combine"};

static fs::path wpath(const wchar_t *p) {
#if defined(_WIN32)
  return fs::path(std::wstring(p));
#else
  std::string s;   // tests: ASCII paths only
  for (; *p; p++) s += (char)*p;
  return fs::path(s);
#endif
}

extern "C" int tj_mode_index(const char *s) {
  for (int i = 0; i < TJ_MODES; i++) if (s && !strcmp(s, KEYS[i])) return i;
  return -1;
}
extern "C" const char *tj_mode_key(int m) { return m >= 0 && m < TJ_MODES ? KEYS[m] : "merge"; }

static int mode_of(const Json *block) {
  if (!block || block->type != Json::Obj) return -1;
  const Json *m = block->get("mode");
  int i = m && m->type == Json::Str ? tj_mode_index(m->s.c_str()) : -1;
  return i <= 2 ? i : -1;   // a mod's own load type is one of the three
}

extern "C" int tj_load(const wchar_t *path, void (*fn)(void *ctx, const char *folder, int mode), void *ctx) {
  std::string t, err;
  if (!read_file(wpath(path), t)) return -1;
  Json j;
  if (!json_parse(t, j, err) || j.type != Json::Obj) return -2;
  int n = 0;
  for (auto &kv : j.o) {
    int m = mode_of(&kv.second);
    if (m >= 0) fn(ctx, kv.first.c_str(), m), n++;
  }
  return n;
}

extern "C" int tj_save(const wchar_t *path, const char *folder, int mode) {
  fs::path p = wpath(path);
  std::string t, err;
  Json j;
  int r = 1;
  if (read_file(p, t) && !(json_parse(t, j, err) && j.type == Json::Obj)) {   // not an object we can edit: kept aside
    std::error_code ec;
    fs::path bad = p;
    bad += ".bad";
    fs::rename(p, bad, ec);
    j = Json(), r = 2;
  }
  if (j.type != Json::Obj) j = Json(), j.type = Json::Obj;
  Json *entry = nullptr;
  const Json *found = j.get_ci(folder);   // the same folder spelled in another case is the same entry
  for (auto &kv : j.o) if (&kv.second == found) entry = &kv.second;
  if (!entry) j.o.emplace_back(folder, Json()), entry = &j.o.back().second;
  if (entry->type != Json::Obj) *entry = Json(), entry->type = Json::Obj;   // not an object: replaced
  Json v;
  v.type = Json::Str, v.s = tj_mode_key(mode);
  bool set = false;
  for (auto &kv : entry->o) if (kv.first == "mode") kv.second = v, set = true;
  if (!set) entry->o.insert(entry->o.begin(), {"mode", v});   // anything else in the entry (e.g. "files") is kept
  return write_file(p, json_write(j) + "\n") ? r : 0;
}

extern "C" int tj_author_mode(const wchar_t *game_dir, const char *folder) {
  fs::path game = wpath(game_dir);
  for (const fs::path &d : {game / "mods" / u8p(folder), workshop_dir(game) / u8p(folder)}) {
    std::string t, err;
    Json j;
    if (!read_file(d / "mod.json", t)) continue;
    if (!json_parse(t, j, err) || j.type != Json::Obj) return -1;
    return mode_of(j.get("tdfmm"));
  }
  return -1;
}

extern "C" int tj_mod_name(const wchar_t *game_dir, const char *folder, char *out, size_t n) {   // mod.json "name"
  fs::path game = wpath(game_dir);
  if (n) out[0] = 0;
  for (const fs::path &d : {game / "mods" / u8p(folder), workshop_dir(game) / u8p(folder)}) {
    std::string t, err;
    Json j;
    if (!read_file(d / "mod.json", t)) continue;
    if (!json_parse(t, j, err) || j.type != Json::Obj) return 0;
    std::string nm = j.str("name");
    if (nm.empty() || !n) return 0;
    snprintf(out, n, "%s", nm.c_str());
    return 1;
  }
  return 0;
}

extern "C" int tj_folders(const wchar_t *mods_json, char *out, size_t n) {
  std::string t, err;
  Json j;
  size_t k = 0;
  int c = 0;
  if (n < 2) return 0;
  out[0] = out[1] = 0;
  if (!read_file(wpath(mods_json), t) || !json_parse(t, j, err) || j.type != Json::Arr) return 0;
  for (auto &e : j.a) {
    if (e.type != Json::Obj) continue;
    std::string f = e.str("folder");
    if (f.empty() || k + f.size() + 2 > n) continue;
    memcpy(out + k, f.c_str(), f.size() + 1), k += f.size() + 1, c++;
  }
  out[k] = 0;
  return c;
}

// ---- the advanced mode (📄5.3m)
static const char *SHOWN[TJ_CLASSES] = {"campaign", "maps", "units", "weapons", "levels", "shops",
                                        "factions", "icons", "music", "text", "interface", "extras"};
static const char *PRESETS[] = {"mod_default", "new_content_only", "replace_all", "combine"};
#define NPRESETS 4
static int mode_index(Mode m) { return m == Mode::Merge ? 0 : m == Mode::Append ? 1 : m == Mode::Replace ? 2 : m == Mode::Off ? 3 : m == Mode::AddNew ? 4 : 5; }
static Mode index_mode(int i) { Mode m = Mode::Merge; parse_mode(tj_mode_key(i), m); return m; }

extern "C" const char *tj_class_id(int i) { return i >= 0 && i < TJ_CLASSES ? SHOWN[i] : ""; }
extern "C" const char *tj_class_name(int i) { auto *c = class_by_id(tj_class_id(i)); return c ? c->name : ""; }
extern "C" int tj_class_modes(int i, int *out, int n) {
  auto *c = class_by_id(tj_class_id(i));
  if (!c) return 0;
  int k = 0;
  for (Mode m : c->modes) if (k < n) out[k++] = mode_index(m);
  return k;
}
extern "C" int tj_suggest_slots(const wchar_t *game_dir, const char *folder, char *msg, int n) {
  auto say = [&](const std::string &t) { snprintf(msg, (size_t)n, "%s", t.c_str()); };
  fs::path game = wpath(game_dir), dir;
  std::error_code ec;
  for (const fs::path &c : {game / "mods" / u8p(folder), workshop_dir(game) / u8p(folder)})
    if (fs::is_directory(c, ec)) { dir = c; break; }
  if (dir.empty()) { say("Slot links: the mod's folder wasn't found."); return -1; }
  Game g;
  std::string err;
  if (!g.open(game, "en", err)) { say("Slot links: the game's files couldn't be read (" + err + ")."); return -1; }
  std::vector<SlotSuggestion> s, added;
  if (!suggest_slot_map(g, dir, s, err)) { say("Slot links: " + err + "."); return -1; }
  if (!add_slot_suggestions(dir, s, added, err)) { say("Slot links: " + err + "."); return -1; }
  std::string t;
  for (auto &x : added) t += (t.empty() ? "" : ", ") + x.from + " = " + x.to;
  if (added.empty()) say(s.empty() ? "Slot links: nothing found to link." : "Slot links: nothing new; the file has them already.");
  else say("Added to EMM Files\\slot_types.txt: " + t + ". Check them there; they apply after the game restarts.");
  return (int)added.size();
}
extern "C" int tj_class_off_adds(int i) { auto *c = class_by_id(tj_class_id(i)); return c && off_is_add_only(*c); }
extern "C" const char *tj_preset_key(int p) { return p >= 0 && p < NPRESETS ? PRESETS[p] : ""; }
extern "C" int tj_effective(int cls, int preset, int base_mode) {   // as Mod::mode_for, without the files and classes
  auto *c = class_by_id(tj_class_id(cls));
  if (!c) return base_mode;
  Mode m = index_mode(base_mode);
  if (preset >= 0) preset_mode(PRESETS[preset], c->id, m);
  if (class_allows(*c, m)) return mode_index(m);
  if (m == Mode::AddNew && class_allows(*c, Mode::Append)) return 1;
  if (m == Mode::Off) return 3;
  if (adds_only(m) && off_is_add_only(*c)) return 3;
  return mode_index(c->modes.front());
}

extern "C" int tj_mod_class_counts(const wchar_t *game_dir, const char *folder, int *counts) {
  fs::path game = wpath(game_dir);
  for (int i = 0; i <= TJ_CLASSES; i++) counts[i] = 0;
  fs::path d;
  for (const fs::path &c : {game / "mods" / u8p(folder), workshop_dir(game) / u8p(folder)}) {
    std::error_code ec;
    if (fs::is_directory(c, ec)) { d = c; break; }
  }
  if (d.empty()) return -1;
  std::error_code ec;
  for (auto it = fs::recursive_directory_iterator(d, ec); it != fs::recursive_directory_iterator(); it.increment(ec)) {
    if (!it->is_regular_file(ec)) continue;
    std::string rel = lower(rel_to(it->path(), d).generic_u8string());
    // the path inside the layer: under basis/, dlc/<D>/basis/, or a localization basis_<lang>/ folder
    size_t at = std::string::npos;
    if (rel.rfind("basis/", 0) == 0) at = 6;
    else if (rel.rfind("dlc/", 0) == 0 || rel.rfind("localization/", 0) == 0) {
      size_t b = rel.find("/basis/");
      size_t l = rel.find("/basis_");
      if (b != std::string::npos) at = b + 7;
      else if (l != std::string::npos) { size_t s = rel.find('/', l + 1); if (s != std::string::npos) at = s + 1; }
    }
    if (at == std::string::npos) continue;
    std::string key = rel.substr(at);
    const char *id = class_of(key).id;
    for (int i = 0; i < TJ_CLASSES; i++) if (!strcmp(id, SHOWN[i])) counts[i]++;
    if (!strcmp(id, "others")) counts[TJ_CLASSES]++;   // file types the game doesn't have: always loaded
  }
  return 0;
}

static const char *RUN_KEYS[TJ_RUN] = {"base", "resistance", "legion", "canada"};
static const char *RUN_NAMES[TJ_RUN] = {"Campaign", "Uprising", "Legion", "Canada"};
extern "C" const char *tj_run_key(int i) { return i >= 0 && i < TJ_RUN ? RUN_KEYS[i] : ""; }
extern "C" const char *tj_run_name(int i) { return i >= 0 && i < TJ_RUN ? RUN_NAMES[i] : ""; }
static int run_bit(std::string s) {   // the engine's spellings too (Mod::runs_in)
  for (auto &c : s) if (c >= 'A' && c <= 'Z') c = char(c + 32);
  if (s == "campaign") s = "base";
  if (s == "uprising") s = "resistance";
  for (int i = 0; i < TJ_RUN; i++) if (s == RUN_KEYS[i]) return 1 << i;
  return 0;
}
extern "C" int tj_load_adv(const wchar_t *path, void (*fn)(void *ctx, const char *folder, int preset, const int *classes, int allow_remove, int off, const tj_custom *c), void *ctx) {
  std::string t, err;
  if (!read_file(wpath(path), t)) return -1;
  Json j;
  if (!json_parse(t, j, err) || j.type != Json::Obj) return -2;
  int n = 0;
  for (auto &kv : j.o) {
    const Json &e = kv.second;
    if (e.type != Json::Obj) continue;
    int preset = -1, cls[TJ_CLASSES], rm = -1;
    for (int i = 0; i < TJ_CLASSES; i++) cls[i] = -1;
    if (auto *p = e.get("preset"); p && p->type == Json::Str)
      for (int i = 0; i < NPRESETS; i++) if (p->s == PRESETS[i]) preset = i;
    if (auto *c = e.get("classes"); c && c->type == Json::Obj)
      for (int i = 0; i < TJ_CLASSES; i++)
        if (auto *v = c->get(SHOWN[i]); v && v->type == Json::Str) cls[i] = tj_mode_index(v->s.c_str());
    if (auto *r = e.get("allow_remove"); r && r->type == Json::Bool) rm = r->b ? 1 : 0;
    int off = 0;
    if (auto *o = e.get("off_in"); o && o->type == Json::Arr)
      for (auto &x : o->a) if (x.type == Json::Str) off |= run_bit(x.s);
    tj_custom cu;
    cu.has = 0, cu.preset = -1, cu.mode = -1;
    for (int i = 0; i < TJ_CLASSES; i++) cu.classes[i] = -1;
    if (auto *c = e.get("custom"); c && c->type == Json::Obj) {
      if (auto *p = c->get("preset"); p && p->type == Json::Str)
        for (int i = 0; i < NPRESETS; i++) if (p->s == PRESETS[i]) cu.preset = i;
      if (auto *m = c->get("mode"); m && m->type == Json::Str) cu.mode = tj_mode_index(m->s.c_str());
      if (auto *cl = c->get("classes"); cl && cl->type == Json::Obj)
        for (int i = 0; i < TJ_CLASSES; i++)
          if (auto *v = cl->get(SHOWN[i]); v && v->type == Json::Str) cu.classes[i] = tj_mode_index(v->s.c_str()), cu.has |= cu.classes[i] >= 0;
    }
    bool any = preset >= 0 || rm >= 0 || off || cu.has;
    for (int i = 0; i < TJ_CLASSES; i++) any |= cls[i] >= 0;
    if (any) fn(ctx, kv.first.c_str(), preset, cls, rm, off, &cu), n++;
  }
  return n;
}

extern "C" int tj_save_adv(const wchar_t *path, const char *folder, int preset, const int *classes, int allow_remove, int off, const tj_custom *cu) {
  fs::path p = wpath(path);
  std::string t, err;
  Json j;
  int r = 1;
  if (read_file(p, t) && !(json_parse(t, j, err) && j.type == Json::Obj)) {
    std::error_code ec;
    fs::path bad = p;
    bad += ".bad";
    fs::rename(p, bad, ec);
    j = Json(), r = 2;
  }
  if (j.type != Json::Obj) j = Json(), j.type = Json::Obj;
  Json *entry = nullptr;
  const Json *found = j.get_ci(folder);
  for (auto &kv : j.o) if (&kv.second == found) entry = &kv.second;
  if (!entry) j.o.emplace_back(folder, Json()), entry = &j.o.back().second;
  if (entry->type != Json::Obj) *entry = Json(), entry->type = Json::Obj;
  auto drop = [&](const char *k) {
    entry->o.erase(std::remove_if(entry->o.begin(), entry->o.end(), [&](const std::pair<std::string, Json> &x) { return x.first == k; }), entry->o.end());
  };
  drop("preset"), drop("classes"), drop("allow_remove"), drop("off_in"), drop("custom");
  if (preset >= 0) { Json v; v.type = Json::Str, v.s = PRESETS[preset]; entry->o.emplace_back("preset", v); }
  Json cl;
  cl.type = Json::Obj;
  for (int i = 0; i < TJ_CLASSES; i++)
    if (classes && classes[i] >= 0) { Json v; v.type = Json::Str, v.s = tj_mode_key(classes[i]); cl.o.emplace_back(SHOWN[i], v); }
  if (!cl.o.empty()) entry->o.emplace_back("classes", cl);
  if (allow_remove >= 0) { Json v; v.type = Json::Bool, v.b = allow_remove != 0; entry->o.emplace_back("allow_remove", v); }
  if (off) {
    Json a;
    a.type = Json::Arr;
    for (int i = 0; i < TJ_RUN; i++) if (off & (1 << i)) { Json v; v.type = Json::Str, v.s = RUN_KEYS[i]; a.a.push_back(v); }
    entry->o.emplace_back("off_in", a);
  }
  if (cu && cu->has) {   // the custom setup kept for Custom (the engine reads only the keys above)
    Json c, ccl;
    c.type = Json::Obj, ccl.type = Json::Obj;
    if (cu->mode >= 0) { Json v; v.type = Json::Str, v.s = tj_mode_key(cu->mode); c.o.emplace_back("mode", v); }
    if (cu->preset >= 0) { Json v; v.type = Json::Str, v.s = PRESETS[cu->preset]; c.o.emplace_back("preset", v); }
    for (int i = 0; i < TJ_CLASSES; i++)
      if (cu->classes[i] >= 0) { Json v; v.type = Json::Str, v.s = tj_mode_key(cu->classes[i]); ccl.o.emplace_back(SHOWN[i], v); }
    c.o.emplace_back("classes", ccl);
    entry->o.emplace_back("custom", c);
  }
  return write_file(p, json_write(j) + "\n") ? r : 0;
}
