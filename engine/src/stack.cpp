#include "classes.hpp"
#include "stack.hpp"
#include "table.hpp"
#include <algorithm>
#include <set>

namespace tdfmm {

static std::vector<fs::path> list_paks(const fs::path &folder, const std::string &first) {
  std::vector<fs::path> v;
  std::error_code ec;
  if (!fs::is_directory(folder, ec)) return v;
  std::vector<std::string> names;
  for (auto &e : fs::directory_iterator(folder, ec))
    if (e.is_regular_file() && lower(p8(e.path().extension())) == ".pak") names.push_back(p8(e.path().filename()));
  std::sort(names.begin(), names.end(), [](const std::string &a, const std::string &b) { return lower(a) < lower(b); });
  auto it = std::find_if(names.begin(), names.end(), [&](const std::string &n) { return lower(n) == first; });
  if (it != names.end()) std::rotate(names.begin(), it, it + 1);
  for (auto &n : names) v.push_back(folder / u8p(n));
  return v;
}

bool Game::add_pak(std::vector<Source> &v, const fs::path &p, bool loc, std::string &err) {
  auto pk = std::make_unique<Pak>();
  std::string e;
  if (!pk->open(p, e)) { err = p8(p) + ": " + e; return false; }
  Source s;
  s.label = p8(rel_to(p, dir_));
  for (auto &c : s.label) if (c == '\\') c = '/';
  s.pak = pk.get();
  s.loc = loc;
  paks_.push_back(std::move(pk));
  v.push_back(std::move(s));
  return true;
}

void Game::add_dir(std::vector<Source> &v, const fs::path &p, bool loc) {
  std::error_code ec;
  if (!fs::is_directory(p, ec)) return;
  Source s;
  s.label = p8(rel_to(p, dir_)) + "/";
  for (auto &c : s.label) if (c == '\\') c = '/';
  s.dir = p;
  s.loc = loc;
  for (auto it = fs::recursive_directory_iterator(p, ec); it != fs::recursive_directory_iterator(); it.increment(ec))
    if (it->is_regular_file()) s.files[norm_path(p8(rel_to(it->path(), p)))] = it->path();
  v.push_back(std::move(s));
}

void Game::add_pak_folder(std::vector<Source> &v, const fs::path &folder, const std::string &first, bool loc, std::string &err) {
  for (auto &p : list_paks(folder, first)) {
    std::string e;
    if (!add_pak(v, p, loc, e) && err.empty()) err = e;
  }
}

bool Game::open(const fs::path &game_dir, const std::string &lang, std::string &err) {
  dir_ = game_dir;
  lang_ = lang;
  std::error_code ec;
  if (!fs::exists(game_dir / "basis.pak", ec)) { err = "no basis.pak in " + p8(game_dir); return false; }
  // base mode (game.log 29 Nov): basis.pak, patch_*.pak, basis\, localization\<lang>\basis_<lang>.pak, its patches
  add_pak_folder(base_, game_dir, "basis.pak", false, err);
  add_dir(base_, game_dir / "basis", false);
  add_pak_folder(base_, game_dir / "localization" / u8p(lang), "basis_" + lang + ".pak", true, err);
  // DLC mode adds (📄2f): dlc\<D>\basis.pak, its patches, dlc\<D>\basis\, dlc\<D>\localization\<lang>\*.pak
  for (auto &e : fs::directory_iterator(game_dir / "dlc", ec)) {
    if (!e.is_directory()) continue;
    std::string d = p8(e.path().filename());
    auto &v = dlc_[d];
    add_pak_folder(v, e.path(), "basis.pak", false, err);
    add_dir(v, e.path() / "basis", false);
    add_pak_folder(v, e.path() / "localization" / u8p(lang), "basis_" + lang + ".pak", true, err);
    dlc_names_.push_back(d);
  }
  std::sort(dlc_names_.begin(), dlc_names_.end());
  return err.empty();
}

std::vector<Copy> Game::copies(const std::string &key, const std::string &dlc) const {
  std::vector<Copy> out;
  auto scan = [&](const std::vector<Source> &v) {
    for (auto &s : v) {
      if (s.pak ? s.pak->entries().count(key) != 0 : s.files.count(key) != 0) out.push_back({&s, key});
    }
  };
  scan(base_);
  if (!dlc.empty()) {
    auto it = dlc_.find(dlc);
    if (it != dlc_.end()) scan(it->second);
  }
  return out;
}

bool Game::read(const Copy &c, std::string &out, std::string &err) const {
  if (c.src->pak) return c.src->pak->read(c.src->pak->entries().at(c.key), out, err);
  if (!read_file(c.src->files.at(c.key), out)) { err = "can't read " + p8(c.src->files.at(c.key)); return false; }
  return true;
}

std::vector<std::string> Game::source_labels() const {
  std::vector<std::string> v;
  for (auto &s : base_) v.push_back(s.label);
  for (auto &d : dlc_)
    for (auto &s : d.second) v.push_back(s.label);
  return v;
}

std::vector<std::string> Game::all_keys(const std::string &dlc) const {
  std::set<std::string> k;
  auto scan = [&](const std::vector<Source> &v) {
    for (auto &s : v) {
      if (s.pak) for (auto &e : s.pak->entries()) k.insert(e.first);
      else for (auto &f : s.files) k.insert(f.first);
    }
  };
  scan(base_);
  if (!dlc.empty() && dlc_.count(dlc)) scan(dlc_.at(dlc));
  return std::vector<std::string>(k.begin(), k.end());
}

const char *EMM_DIR = "EMM Files";
const char *SLOT_MAP_FILE = "slot_types.txt";

std::map<std::string, std::string> parse_slot_map(const std::string &text, std::vector<int> *bad) {
  std::map<std::string, std::string> m;
  size_t a = 0;
  int n = 0;
  while (a <= text.size()) {
    size_t b = text.find('\n', a);
    if (b == std::string::npos) b = text.size();
    std::string l = text.substr(a, b - a);
    a = b + 1, n++;
    if (auto h = l.find('#'); h != std::string::npos) l.resize(h);
    for (char &c : l) if (c == '=' || c == '\t' || c == '\r' || c == ',' || c == ';') c = ' ';
    std::vector<std::string> w;
    size_t i = 0;
    while (i < l.size()) {
      while (i < l.size() && l[i] == ' ') i++;
      size_t j = i;
      while (j < l.size() && l[j] != ' ') j++;
      if (j > i) w.push_back(l.substr(i, j - i));
      i = j;
    }
    if (w.empty()) { if (b == text.size()) break; continue; }
    if (w.size() != 2) { if (bad) bad->push_back(n); }
    else if (w[0] != w[1]) m[w[0]] = w[1];
    if (b == text.size()) break;
  }
  return m;
}

bool read_mod_file(const ModFile &f, std::string &out, int *mapped) {
  if (mapped) *mapped = 0;
  if (!read_file(f.file, out)) return false;
  if (!f.slot_map) return true;
  XBook b;
  std::string e;
  if (!b.parse(out, e)) return true;   // not a table: as it is (the merge reports that)
  int n = map_slot_types(b, *f.slot_map);
  if (mapped) *mapped = n;
  if (n > 0) out = b.write();
  return true;
}

// the player's tdfmm.json entry first, then the author's mod.json block; in each: a matching per-file glob, then the
// path's class ("classes"), then the preset, then the mod's mode; else the default (Replace: user, 2 Dec). A value that
// isn't a load type is skipped. A per-file glob is taken as written; anything else is held to what the class can take
// (📄5.3m §2: campaign scripts and map files aren't merged; user, 3 Dec), else the class's default.
Mode Mod::mode_for(const std::string &key) const {
  const ClassDef &c = class_of(key);
  auto fit = [&](Mode m) {
    if (!class_rules || class_allows(c, m)) return m;
    if (m == Mode::AddNew && class_allows(c, Mode::Append)) return Mode::Append;   // Add new items is the shops' Add only
    if (m == Mode::Off) return m;                                                   // Off is always possible
    if (adds_only(m) && off_is_add_only(c)) return Mode::Off;                       // the same thing for these files
    return c.modes.front();
  };
  Mode m = default_mode;
  for (const Json *blk : {&user, &tdfmm}) {
    if (blk->type != Json::Obj) continue;
    if (auto *f = blk->get("files"); f && f->type == Json::Obj)
      for (auto &kv : f->o)
        if (kv.second.type == Json::Str && glob_match(kv.first, key) && parse_mode(kv.second.s, m)) return m;
    if (auto *cl = blk->get("classes"); cl && cl->type == Json::Obj)
      if (auto *v = cl->get(c.id); v && v->type == Json::Str && parse_mode(v->s, m)) return fit(m);
    if (auto *p = blk->get("preset"); p && p->type == Json::Str && preset_mode(p->s, c.id, m)) return fit(m);
    if (auto *v = blk->get("mode"); v && v->type == Json::Str && parse_mode(v->s, m)) return fit(m);
  }
  return fit(default_mode);
}

Mode Mod::base_mode() const {
  Mode m = default_mode;
  for (const Json *blk : {&user, &tdfmm})
    if (blk->type == Json::Obj)
      if (auto *v = blk->get("mode"); v && v->type == Json::Str && parse_mode(v->s, m)) return m;
  return default_mode;
}

bool Mod::allow_remove() const {
  for (const Json *blk : {&user, &tdfmm})
    if (blk->type == Json::Obj)
      if (auto *v = blk->get("allow_remove"); v && v->type == Json::Bool) return v->b;
  return true;
}

bool Mod::runs_in(const std::string &dlc) const {
  std::string want = dlc.empty() ? "base" : lower(dlc);
  for (const Json *blk : {&user, &tdfmm}) {
    if (blk->type != Json::Obj) continue;
    auto *v = blk->get("off_in");
    if (!v || v->type != Json::Arr) continue;
    for (auto &e : v->a) {
      if (e.type != Json::Str) continue;
      std::string n = lower(e.s);
      if (n == "campaign") n = "base";        // the names the menu shows
      if (n == "uprising") n = "resistance";
      if (n == want) return false;
    }
    return true;   // the player's list, when there is one, is the whole answer
  }
  return true;
}

static void index_layer(const fs::path &root, bool loc, std::map<std::string, ModFile> &out) {
  std::error_code ec;
  if (!fs::is_directory(root, ec)) return;
  for (auto it = fs::recursive_directory_iterator(root, ec); it != fs::recursive_directory_iterator(); it.increment(ec))
    if (it->is_regular_file()) {
      std::string rel = p8(rel_to(it->path(), root));
      for (auto &ch : rel) if (ch == '\\') ch = '/';
      // size and time from the walk itself (on Windows the folder listing carries them, so no file is opened)
      std::string st;
      if (mergeable_ext(ext_of(rel))) {   // only these go in the manifest
        std::error_code e1, e2;
        auto sz = it->file_size(e1);
        auto t = it->last_write_time(e2);
        if (!e1 && !e2) st = std::to_string(sz) + " " + std::to_string((long long)t.time_since_epoch().count());
      }
      out[norm_path(rel)] = {it->path(), rel, loc, st, nullptr};
    }
}

bool load_mods(const fs::path &game_dir, const fs::path &workshop_dir, const fs::path &mods_json, const std::string &lang,
               std::vector<Mod> &out, std::vector<std::string> &notes, std::string &err) {
  std::string text;
  if (!read_file(mods_json, text)) { err = "can't read " + p8(mods_json); return false; }
  Json list;
  if (!json_parse(text, list, err)) { err = p8(mods_json) + ": " + err; return false; }
  if (list.type != Json::Arr) { err = p8(mods_json) + ": not a list"; return false; }
  Json user;
  std::string ut, e2;
  if (read_file(mods_json.parent_path() / "tdfmm.json", ut) && !json_parse(ut, user, e2)) notes.push_back("tdfmm.json: " + e2 + " (ignored)");
  std::error_code ec;
  for (auto &it : list.a) {
    if (it.type != Json::Obj || !it.boolean("enabled")) continue;
    Mod m;
    m.folder = it.str("folder");
    if (m.folder.empty()) continue;
    m.dir = game_dir / "mods" / u8p(m.folder);
    if (!fs::is_directory(m.dir, ec)) {
      m.dir = workshop_dir / u8p(m.folder);
      m.workshop = true;
      if (!fs::is_directory(m.dir, ec)) { notes.push_back("mod '" + m.folder + "' is enabled but not found (skipped)"); continue; }
    }
    if (fs::exists(m.dir / "tdfmm_manager.txt", ec) || fs::exists(m.dir / "tdfmm_composite.txt", ec)) continue;
    std::string mj;
    Json j;
    if (read_file(m.dir / "mod.json", mj)) {
      std::string je;
      if (json_parse(mj, j, je)) {
        m.name = j.str("name");
        if (auto *t = j.get("tdfmm")) m.tdfmm = *t;
      } else notes.push_back("mod '" + m.folder + "': mod.json: " + je);
    }
    if (auto *u = user.get_ci(m.folder)) m.user = *u;   // folder names ignore case, as on Windows
    index_layer(m.dir / "basis", false, m.base);
    index_layer(m.dir / "localization" / u8p(lang) / u8p("basis_" + lang), true, m.base);  // mounted above basis\ (game.log)
    for (auto &d : fs::directory_iterator(m.dir / "dlc", ec))
      if (d.is_directory()) {  // dlc(mod), then dlc_localization(mod) above it (the game's mods\README.txt)
        auto &layer = m.dlc[lower(p8(d.path().filename()))];
        index_layer(d.path() / "basis", false, layer);
        index_layer(d.path() / "localization" / u8p(lang) / u8p("basis_" + lang), true, layer);
      }
    // the slot-type map (📄5.3n): set on the mod's slot tables in every layer; its stamp joins theirs, so an edit rebuilds
    std::string sm;
    fs::path smp = m.dir / u8p(EMM_DIR) / u8p(SLOT_MAP_FILE);
    if (read_file(smp, sm)) {
      auto map = std::make_shared<const std::map<std::string, std::string>>(parse_slot_map(sm, &m.slot_map_bad));
      for (int ln : m.slot_map_bad)
        notes.push_back("mod '" + m.folder + "': " + EMM_DIR + "/" + SLOT_MAP_FILE + ": line " + std::to_string(ln) + " isn't two slot types (ignored)");
      if (!map->empty()) {
        m.slot_map = map;
        std::error_code e3;
        std::string st = std::to_string(sm.size()) + "/" + std::to_string(std::hash<std::string>()(sm));
        auto mark = [&](std::map<std::string, ModFile> &layer) {
          for (const char *k : {"scripts/species/inventory_items.xml", "scripts/species/weapon_slots.xml"}) {
            auto it = layer.find(k);
            if (it == layer.end()) continue;
            it->second.slot_map = map;
            it->second.stamp += " slotmap " + st;
          }
        };
        mark(m.base);
        for (auto &d : m.dlc) mark(d.second);
      }
    }
    out.push_back(std::move(m));
  }
  return true;
}

}  // namespace tdfmm
