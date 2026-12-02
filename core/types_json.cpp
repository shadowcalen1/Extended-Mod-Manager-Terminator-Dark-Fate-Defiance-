// types_json.cpp - the files behind the load-type drop-down, for ui.c (C), through the engine's JSON reader and writer
// (audit 1 Dec: ui.c had its own JSON scanner and edited tdfmm.json in place by string surgery). Plain C++ with no
// Windows calls, so core/tests/test_types_json.cpp runs it anywhere.
//   <user>\mods\tdfmm.json:  { "<mod folder>": { "mode": "merge" | "append" | "replace", ... }, ... }
//   a mod's mod.json:        { ..., "tdfmm": { "mode": ... } }   (the author's default)
#include <cstring>
#include "../engine/src/json.hpp"
#include "../engine/src/util.hpp"
#include "types_json.h"

using namespace tdfmm;

static const char *KEYS[] = {"merge", "append", "replace"};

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
  for (int i = 0; i < 3; i++) if (s && !strcmp(s, KEYS[i])) return i;
  return -1;
}
extern "C" const char *tj_mode_key(int m) { return m >= 0 && m < 3 ? KEYS[m] : "merge"; }

static int mode_of(const Json *block) {
  if (!block || block->type != Json::Obj) return -1;
  const Json *m = block->get("mode");
  return m && m->type == Json::Str ? tj_mode_index(m->s.c_str()) : -1;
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
  for (auto &kv : j.o) if (kv.first == folder) entry = &kv.second;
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
