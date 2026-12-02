// util.hpp - small helpers shared by the engine (TDFD Extended Mod Manager, merge engine v1)
#pragma once
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>
#include "tdfd_ids.h"

namespace fs = std::filesystem;

namespace tdfmm {

// Steam's Workshop folder for this game, from the game folder (<library>\steamapps\common\<game>); GOG: doesn't exist
inline fs::path workshop_dir(const fs::path &game) { return game.parent_path().parent_path() / "workshop" / "content" / TDFD_STEAM_APPID; }

// a mod's load type (📄5.3f); spelled "merge", "append", "replace" in tdfmm.json and mod.json
enum class Mode { Merge, Append, Replace };
inline const char *mode_name(Mode m) { return m == Mode::Append ? "append" : m == Mode::Replace ? "replace" : "merge"; }
inline bool parse_mode(const std::string &s, Mode &out) {   // false for anything else (the caller keeps its default)
  if (s == "merge") return out = Mode::Merge, true;
  if (s == "append") return out = Mode::Append, true;
  if (s == "replace") return out = Mode::Replace, true;
  return false;
}

inline fs::path u8p(const std::string &s) {
#if defined(_WIN32)
  return fs::u8path(s);
#else
  return fs::path(s);
#endif
}
inline std::string p8(const fs::path &p) {
#if defined(_WIN32)
  auto u = p.u8string();
  return std::string(u.begin(), u.end());
#else
  return p.string();
#endif
}

// p relative to base, from the names alone. fs::relative canonicalizes both paths, which opens or stats every folder
// on the way for every file: a rebuild with five mods made 250,000 such calls (2 Dec). Both must be spelled from the
// same root, as they are here (a folder walk's entries under the folder it started from).
fs::path rel_to(const fs::path &p, const fs::path &base);
bool read_file(const fs::path &p, std::string &out);
bool write_file(const fs::path &p, const std::string &data);  // creates parent folders

inline std::string lower(std::string s) {
  for (auto &c : s) if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
  return s;
}
inline bool starts_with(const std::string &s, const std::string &p) { return s.size() >= p.size() && s.compare(0, p.size(), p) == 0; }
inline bool ends_with(const std::string &s, const std::string &p) { return s.size() >= p.size() && s.compare(s.size() - p.size(), p.size(), p) == 0; }
inline std::string ext_of(const std::string &path) {
  auto sl = path.find_last_of('/');
  auto d = path.find_last_of('.');
  if (d == std::string::npos || (sl != std::string::npos && d < sl)) return "";
  return lower(path.substr(d + 1));
}
// the extensions a merge can read (scripts, tables, text); no other file can change the merged folder, so only these
// are stamped in the manifest (Casual Overhaul alone has 20,000 files, mostly textures and sounds; 2 Dec)
inline bool mergeable_ext(const std::string &e) {
  return e == "swt" || e == "xml" || e == "lua" || e == "txt" || e == "json" || e == "ini" || e == "cfg" || e == "csv";
}
// game path key: lower case, forward slashes, no leading slash
inline std::string norm_path(std::string s) {
  for (auto &c : s) if (c == '\\') c = '/';
  while (!s.empty() && s[0] == '/') s.erase(0, 1);
  return lower(s);
}
bool valid_utf8(const std::string &s);
std::string shorten(const std::string &s, size_t n = 60);  // one line, for the report
bool glob_match(const std::string &pat, const std::string &path);  // * within a name, ** across '/'

struct File64 {  // stdio with 64-bit offsets (paks are up to 15 GB)
  FILE *f = nullptr;
  bool open(const fs::path &p);
  bool read_at(uint64_t off, void *buf, size_t n);
  uint64_t size();
  File64() = default;
  File64(const File64 &) = delete;   // owns the FILE: never copied
  File64 &operator=(const File64 &) = delete;
  ~File64();
};

}  // namespace tdfmm
