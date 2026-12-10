// slotmap.cpp - suggesting a mod's slot-type map (📄5.3n): each infantry item the mod adds is traced to the game item
// it was most likely copied from (the most cells in common, and the same gun under its mount), and the mod's own slot
// types are paired with that item's. The player then checks and edits the file; the merge applies it (stack.cpp).
#include "slotmap.hpp"
#include <algorithm>
#include <set>
#include "table.hpp"
#include "util.hpp"
#include "xml.hpp"

namespace tdfmm {

namespace {

const char *ITEMS = "scripts/species/inventory_items.xml";
const char *SLOTS = "scripts/species/weapon_slots.xml";
const char *MOUNTS = "scripts/species/gun_mounts.xml";

// a table's rows by key (the last row with a key wins, as in the game), cells by trimmed column name
using Rows = std::map<std::string, std::map<std::string, std::string>>;
void add_rows(const std::string &text, Rows &out) {
  XBook b;
  std::string e;
  if (!b.parse(text, e)) return;
  for (auto &sh : b.sheets)
    for (size_t j = 1; j < sh.rows.size(); j++) {
      const XRow &r = sh.rows[j];
      if (r.key.empty() || r.key[0] == '#') continue;
      auto &row = out[r.key];
      row.clear();
      for (auto &c : r.cells) {
        auto it = sh.colname.find(c.col);
        if (it != sh.colname.end() && !trim(it->second).empty()) row[trim(it->second)] = c.value;
      }
    }
}
std::vector<std::string> names(const std::string &v) {
  std::vector<std::string> o;
  size_t a = 0;
  while (true) {
    size_t k = v.find(',', a);
    std::string t = trim(v.substr(a, k == std::string::npos ? std::string::npos : k - a));
    if (!t.empty()) o.push_back(t);
    if (k == std::string::npos) break;
    a = k + 1;
  }
  return o;
}
// cells that say what an item is, not who made it or what it costs
bool telling(const std::string &col) {
  static const std::set<std::string> skip = {"sysname", "sort_index", "cost", "cp_cost", "research_cost", "slot_type", "squad_gunmount",
                                             "car_gun_upgrades", "tank_gun_upgrades", "heli_gun_upgrades", "car_armor_upgrades",
                                             "car_engine_upgrades", "tank_armor_upgrades", "tank_engine_upgrades", "icon", "over_icon"};
  return !col.empty() && col[0] != '#' && !skip.count(col);
}
bool infantry(const std::map<std::string, std::string> &r) {   // vehicle weapons wait for the in-game test (📄5.3n)
  auto has = [&](const char *c) { auto it = r.find(c); return it != r.end() && !trim(it->second).empty(); };
  return has("squad_gunmount") && !has("car_gun_upgrades") && !has("tank_gun_upgrades") && !has("heli_gun_upgrades");
}
std::string gun_of(const std::map<std::string, std::string> &item, const Rows &mounts, const Rows *also = nullptr) {
  auto it = item.find("squad_gunmount");
  if (it == item.end()) return "";
  auto n = names(it->second);
  if (n.empty()) return "";
  auto m = mounts.find(n[0]);
  if (m == mounts.end() && also) { m = also->find(n[0]); if (m == also->end()) return ""; }
  else if (m == mounts.end()) return "";
  auto g = m->second.find("gun");
  return g == m->second.end() ? "" : trim(g->second);
}

}  // namespace

bool suggest_slot_map(const Game &g, const fs::path &mod_dir, std::vector<SlotSuggestion> &out, std::string &err) {
  out.clear();
  // the game's items, slots and mounts: the winning copy in the base mode and in each DLC
  Rows v_items, v_mounts;
  std::set<std::string> v_types;
  auto game_table = [&](const std::string &key, const std::string &dlc, Rows &rows) {
    auto cp = g.copies(key, dlc);
    std::string t, e;
    if (!cp.empty() && g.read(cp.back(), t, e)) add_rows(t, rows);
  };
  std::vector<std::string> modes = {""};
  for (auto &d : g.dlcs()) modes.push_back(d);
  for (auto &d : modes) {
    Rows s;
    game_table(ITEMS, d, v_items), game_table(MOUNTS, d, v_mounts), game_table(SLOTS, d, s);
    for (auto &r : s) { auto it = r.second.find("slot_type"); if (it != r.second.end()) for (auto &n : names(it->second)) v_types.insert(n); }
  }
  for (auto &r : v_items) { auto it = r.second.find("slot_type"); if (it != r.second.end()) for (auto &n : names(it->second)) v_types.insert(n); }
  if (v_items.empty()) { err = "the game's inventory_items table wasn't found"; return false; }
  // the mod's: basis\ and every dlc\<D>\basis\ (any case)
  Rows m_items, m_mounts;
  std::vector<fs::path> layers = {mod_dir / "basis"};
  std::error_code ec;
  for (auto &d : fs::directory_iterator(mod_dir / "dlc", ec))
    if (d.is_directory()) layers.push_back(d.path() / "basis");
  for (auto &l : layers) {
    std::string t;
    if (read_file(l / u8p(ITEMS), t)) add_rows(t, m_items);
    if (read_file(l / u8p(MOUNTS), t)) add_rows(t, m_mounts);
  }
  if (m_items.empty()) { err = "the mod has no inventory_items table"; return false; }
  // the game's infantry items, with what tells each apart
  struct VItem { const std::string *key; std::set<std::pair<std::string, std::string>> sig; std::string gun; std::vector<std::string> types; };
  std::vector<VItem> vs;
  for (auto &r : v_items) {
    if (!infantry(r.second)) continue;
    VItem v{&r.first, {}, gun_of(r.second, v_mounts), {}};
    for (auto &c : r.second) if (telling(c.first) && !trim(c.second).empty()) v.sig.insert(c);
    auto it = r.second.find("slot_type");
    if (it != r.second.end()) v.types = names(it->second);
    vs.push_back(std::move(v));
  }
  // pair each of the mod's own slot types with the game's, through its new items
  std::map<std::string, std::map<std::string, int>> pairs;   // mod type -> game type -> items
  std::map<std::string, std::vector<std::string>> examples;
  for (auto &r : m_items) {
    if (v_items.count(r.first) || !infantry(r.second)) continue;   // new items only
    auto st = r.second.find("slot_type");
    if (st == r.second.end()) continue;
    std::vector<std::string> own;
    for (auto &n : names(st->second)) if (!v_types.count(n)) own.push_back(n);
    if (own.empty()) continue;
    std::set<std::pair<std::string, std::string>> sig;
    for (auto &c : r.second) if (telling(c.first) && !trim(c.second).empty()) sig.insert(c);
    std::string gun = gun_of(r.second, m_mounts, &v_mounts);   // its own mount, else the game's
    const VItem *best = nullptr;
    int best_score = 0;
    for (auto &v : vs) {
      int sc = 0;
      for (auto &x : sig) sc += v.sig.count(x);
      if (!gun.empty() && gun == v.gun) sc += 5;
      if (sc > best_score) best_score = sc, best = &v;
    }
    if (!best || best_score < 4) continue;
    for (auto &t : own)
      for (auto &u : best->types) {
        if (u == "universal_slot") continue;   // every slot's catch-all, not a match
        pairs[t][u]++;
        if (examples[t].size() < 3) examples[t].push_back(r.first + " ~ " + *best->key);
      }
  }
  for (auto &p : pairs) {
    int total = 0, top = 0;
    std::string pick;
    for (auto &q : p.second) { total += q.second; if (q.second > top) top = q.second, pick = q.first; }
    if (top >= 2 && top * 10 >= total * 6) out.push_back({p.first, pick, top, total, examples[p.first]});
  }
  return true;
}

bool add_slot_suggestions(const fs::path &mod_dir, const std::vector<SlotSuggestion> &s, std::vector<SlotSuggestion> &added, std::string &err) {
  added.clear();
  fs::path dir = mod_dir / u8p(EMM_DIR), file = dir / u8p(SLOT_MAP_FILE);
  std::string text;
  read_file(file, text);
  auto have = parse_slot_map(text);
  for (auto &x : s) if (!have.count(x.from)) added.push_back(x);
  if (added.empty()) return true;
  std::error_code ec;
  fs::create_directories(dir, ec);
  if (!text.empty() && text.back() != '\n') text += "\n";
  for (auto &x : added) text += x.from + " = " + x.to + "\n";
  if (!write_file(file, text)) { err = "can't write " + p8(file); return false; }
  return true;
}

}  // namespace tdfmm
