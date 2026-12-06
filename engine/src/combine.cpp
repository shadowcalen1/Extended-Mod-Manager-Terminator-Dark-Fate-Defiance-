// combine.cpp - Combine (experimental): see combine.hpp
#include "combine.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <map>
#include <set>
#include <unordered_map>

namespace tdfmm {

namespace {

struct Act {
  size_t b = 0, e = 0;   // the action's text in the trigger's text
  std::string name;
  std::vector<std::string> params;
  bool disabled = false;
};

std::string between(const std::string &t, size_t from, size_t to, const char *open, const char *close, size_t &at) {
  size_t a = t.find(open, from);
  if (a == std::string::npos || a >= to) return at = std::string::npos, "";
  a += strlen(open);
  size_t b = t.find(close, a);
  if (b == std::string::npos || b > to) return at = std::string::npos, "";
  at = b + strlen(close);
  return t.substr(a, b - a);
}

std::vector<Act> actions(const std::string &t) {
  std::vector<Act> v;
  size_t p = 0;
  while ((p = t.find("<Action", p)) != std::string::npos) {
    size_t end = t.find("</Action>", p);
    if (end == std::string::npos) break;
    Act a;
    a.b = p, a.e = end + 9;
    size_t tag_end = t.find('>', p);
    std::string tag = t.substr(p, tag_end == std::string::npos ? 0 : tag_end - p);
    a.disabled = tag.find("disabled=\"1\"") != std::string::npos;
    size_t at;
    a.name = between(t, p, a.e, "<Name>", "</Name>", at);
    size_t q = p;
    while (true) {   // <Param>x</Param>, or an empty <Param/>
      size_t o = t.find("<Param", q);
      if (o == std::string::npos || o >= end) break;
      size_t gt = t.find('>', o);
      if (gt == std::string::npos || gt >= end) break;
      if (t[gt - 1] == '/') { a.params.push_back(""), q = gt + 1; continue; }
      size_t c = t.find("</Param>", gt);
      if (c == std::string::npos || c > end) break;
      a.params.push_back(t.substr(gt + 1, c - gt - 1));
      q = c + 8;
    }
    v.push_back(std::move(a));
    p = end + 9;
  }
  return v;
}

bool is_break(const std::string &n) {   // waits, jumps, labels, ends: what follows is another spawn
  return starts_with(n, "a_wait") || starts_with(n, "a_goto") || starts_with(n, "a_label") || starts_with(n, "a_end") ||
         starts_with(n, "a_stop");
}
bool is_spawn(const Act &a) { return !a.disabled && a.name == "a_spawnUnitGroupToZone"; }

// every word used in a script's parameters, counted (a unit or group named elsewhere is used more than once)
std::unordered_map<std::string, int> uses_of(const SDoc &d) {
  std::unordered_map<std::string, int> u;
  for (auto &it : d.items) {
    if (it.deleted) continue;
    const std::string &t = it.text;
    size_t p = 0;
    while ((p = t.find("<Param>", p)) != std::string::npos) {
      size_t c = t.find("</Param>", p);
      if (c == std::string::npos) break;
      std::string w;
      for (size_t i = p + 7; i <= c; i++) {
        char ch = i < c ? t[i] : ' ';
        if (ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n' || ch == ',' || ch == ';' || ch == '=' || ch == '(' ||
            ch == ')' || ch == '!' || ch == '<' || ch == '>' || ch == '"' || ch == '&' || ch == '\'') {
          if (!w.empty()) u[w]++, w.clear();
        } else w += ch;
      }
      p = c + 8;
    }
  }
  return u;
}

long max_guid(const SDoc &d) {
  long m = 0;
  for (auto &it : d.items) {
    size_t p = 0;
    while ((p = it.text.find("guid=\"", p)) != std::string::npos) {
      p += 6;
      long v = 0;
      while (p < it.text.size() && it.text[p] >= '0' && it.text[p] <= '9') v = v * 10 + (it.text[p++] - '0');
      m = std::max(m, v);
    }
  }
  return m;
}

std::string with_guid(const std::string &text, long g) {   // the action's own guid (its first) replaced
  size_t p = text.find("guid=\"");
  if (p == std::string::npos) return text;
  size_t q = text.find('"', p + 6);
  if (q == std::string::npos) return text;
  return text.substr(0, p + 6) + std::to_string(g) + text.substr(q);
}

struct Entry {
  int mod = 0;        // index in the participating mods: 0 the base, then the Combine mods from the top
  size_t act = 0;     // index in that mod's trigger
  std::string text, dup, name, group;
  bool dup_of_higher = false;
};

}  // namespace

SDoc combine_swt(const std::vector<const SDoc *> &docs, const std::vector<std::string> &who, std::vector<std::string> &lines,
                 CombineStats &st) {
  SDoc R = *docs.front();   // the mod combined into (user, 5 Dec): its triggers, their structure, the names it uses
  if (docs.size() < 2) return R;
  auto base_uses = uses_of(R);
  long guid = max_guid(R);
  for (auto *d : docs) guid = std::max(guid, max_guid(*d));
  int reported = 0;

  for (auto &item : R.items) {
    if (item.deleted || !starts_with(item.key, "Trigger:")) continue;
    // the mods that have this trigger: the base first, then the Combine mods from the top
    std::vector<int> P{0};
    std::vector<std::vector<Act>> acts{actions(item.text)};
    std::vector<const std::string *> texts{&item.text};
    int segs = 0;
    for (auto &a : acts[0]) segs += is_break(a.name);
    bool any_spawn = false;
    for (auto &a : acts[0]) any_spawn |= is_spawn(a);
    for (int i = (int)docs.size() - 1; i >= 1; i--) {
      int k = docs[i]->find(item.key);
      if (k < 0) continue;
      const std::string &t = docs[i]->items[k].text;
      if (t == item.text) continue;   // the same trigger: nothing to add
      auto a = actions(t);
      int s = 0;
      bool sp = false;
      for (auto &x : a) s += is_break(x.name), sp |= is_spawn(x);
      if (!sp && !any_spawn) continue;
      if (s != segs) {
        st.skipped++;
        if (reported++ < 40) lines.push_back("  combine: trigger '" + item.key.substr(8) + "': " + who[i] + "'s has another structure (waits, jumps); " + who[0] + "'s kept as it is");
        continue;
      }
      P.push_back(i), acts.push_back(std::move(a)), texts.push_back(&t);
      any_spawn |= sp;
    }
    if (P.size() < 2 || !any_spawn) continue;
    // per segment: each mod's spawned units
    size_t k = P.size();
    std::vector<std::vector<std::vector<Entry>>> L(k, std::vector<std::vector<Entry>>(segs + 1));
    for (size_t m = 0; m < k; m++) {
      int s = 0;
      for (size_t j = 0; j < acts[m].size(); j++) {
        const Act &a = acts[m][j];
        if (is_break(a.name)) { s++; continue; }
        if (!is_spawn(a)) continue;
        Entry e;
        e.mod = (int)m, e.act = j, e.text = texts[m]->substr(a.b, a.e - a.b);
        e.name = a.params.size() > 0 ? a.params[0] : "";
        e.group = a.params.size() > 1 ? a.params[1] : "";
        for (size_t q = 1; q < a.params.size(); q++) e.dup += a.params[q] + "\x1f";
        L[m][s].push_back(std::move(e));
      }
    }
    std::set<size_t> keep_base;                  // the base's spawn actions kept
    std::map<int, std::vector<Entry>> add_at;   // after the base's action index: the others' units
    std::vector<int> seg_end(segs + 1, -1), last_base_spawn(segs + 1, -1);
    {
      int s = 0;
      for (size_t j = 0; j < acts[0].size(); j++) {
        if (is_break(acts[0][j].name)) { seg_end[s] = (int)j; s++; continue; }
        if (is_spawn(acts[0][j])) last_base_spawn[s] = (int)j;
      }
    }
    bool changed = false;
    int t_added = 0, t_dropped = 0, t_dups = 0;
    std::map<int, int> from_mod;
    for (int s = 0; s <= segs; s++) {
      bool same = true;
      for (size_t m = 1; m < k && same; m++) {
        if (L[m][s].size() != L[0][s].size()) same = false;
        else for (size_t q = 0; q < L[0][s].size() && same; q++) same = L[m][s][q].dup == L[0][s][q].dup && L[m][s][q].name == L[0][s][q].name;
      }
      if (same) { for (auto &e : L[0][s]) keep_base.insert(e.act); continue; }
      // duplicates first: a spawn a higher mod has too is kept once
      size_t total = 0;
      std::set<std::string> seen;
      for (size_t m = 0; m < k; m++) {
        total += L[m][s].size();
        for (auto &e : L[m][s]) {
          if (seen.count(e.dup)) e.dup_of_higher = true, t_dups++;
          else seen.insert(e.dup);
        }
      }
      size_t T = (total + k / 2) / k;   // the mods' average
      std::vector<const Entry *> kept;
      std::set<std::string> names;
      auto take = [&](const Entry &e) {
        if (e.dup_of_higher) return false;
        for (auto *x : kept) if (x == &e) return false;
        if (!e.name.empty() && names.count(e.name)) return false;   // that name is spawned already
        kept.push_back(&e);
        if (!e.name.empty()) names.insert(e.name);
        return true;
      };
      // units the base's script names elsewhere (its own spawn is one use), then each of its groups keeps one
      for (size_t m = 0; m < k; m++)
        for (auto &e : L[m][s])
          if (!e.name.empty()) {
            auto it = base_uses.find(e.name);
            if (it != base_uses.end() && it->second > (m == 0 ? 1 : 0)) take(e);
          }
      std::set<std::string> groups;
      for (auto &e : L[0][s]) groups.insert(e.group);
      for (auto *x : kept) groups.erase(x->group);
      for (auto &g : groups)
        for (size_t m = 0; m < k; m++) {
          bool got = false;
          for (auto &e : L[m][s]) if (e.group == g && take(e)) { got = true; break; }
          if (got) break;
        }
      // equal shares: the next unit always from the mod with the fewest kept so far (the base first on a tie), so the
      // units kept above for names and groups count towards their mod's share
      std::vector<size_t> next(k, 0), count(k, 0);
      for (auto *x : kept) count[x->mod]++;
      while (kept.size() < T) {
        int best = -1;
        for (size_t m = 0; m < k; m++)
          if (next[m] < L[m][s].size() && (best < 0 || count[m] < count[best])) best = (int)m;
        if (best < 0) break;
        while (next[best] < L[best][s].size())
          if (take(L[best][s][next[best]++])) { count[best]++; break; }
      }
      int anchor = last_base_spawn[s] >= 0 ? last_base_spawn[s] : (seg_end[s] >= 0 ? seg_end[s] - 1 : (int)acts[0].size() - 1);
      for (auto *x : kept) {
        if (x->mod == 0) keep_base.insert(x->act);
        else add_at[anchor].push_back(*x), t_added++, from_mod[P[x->mod]]++;
      }
      for (auto &e : L[0][s]) if (!std::count_if(kept.begin(), kept.end(), [&](const Entry *x) { return x->mod == 0 && x->act == e.act; })) t_dropped++;
      changed = true;
    }
    if (!changed) continue;
    // the base's trigger, its spawns cut to those kept and the others' added after its last spawn of each stretch
    std::string out;
    size_t pos = 0;
    const std::string &t = item.text;
    auto emit_added = [&](int j) {
      auto it = add_at.find(j);
      if (it == add_at.end()) return;
      for (auto &e : it->second) out += "\n" + with_guid(e.text, ++guid);
    };
    for (size_t j = 0; j < acts[0].size(); j++) {
      const Act &a = acts[0][j];
      out += t.substr(pos, a.b - pos);
      if (j == 0) emit_added(-1);   // a stretch before the first jump with no spawn of the base's: at the trigger's start
      if (!is_spawn(a) || keep_base.count(j)) out += t.substr(a.b, a.e - a.b);
      pos = a.e;
      emit_added((int)j);
    }
    out += t.substr(pos);
    item.set_text(out);
    st.triggers++, st.added += t_added, st.dropped += t_dropped, st.duplicates += t_dups;
    if (reported++ < 40) {
      std::string l = "  combine: trigger '" + item.key.substr(8) + "': " + std::to_string(t_dropped) + " of " + who[0] + "'s units left out";
      for (auto &fm : from_mod) l += ", " + std::to_string(fm.second) + " from " + who[fm.first];
      if (t_dups) l += " (" + std::to_string(t_dups) + " duplicates kept once)";
      lines.push_back(l);
    }
  }
  if (reported > 40) lines.push_back("  combine: ... and " + std::to_string(reported - 40) + " more triggers");
  return R;
}

namespace {

struct PUnit {
  size_t b = 0, e = 0;    // the record's bytes in its file
  std::string type, team, name, dup;
  float x = 0, y = 0, z = 0;
  uint32_t entity = 0, tractor = 0, trailer = 0, squad = 0;
  bool has_entity = false, has_squad = false;
};

bool read_units(const std::string &d, std::vector<PUnit> &v) {
  auto u32 = [&](size_t p, uint32_t &o) { if (p + 4 > d.size()) return false; memcpy(&o, d.data() + p, 4); return true; };
  uint32_t ver, n;
  if (!u32(0, ver) || !u32(4, n)) return false;
  size_t p = 8;
  for (uint32_t i = 0; i < n; i++) {
    PUnit u;
    u.b = p;
    uint32_t lead, k;
    if (!u32(p, lead) || p + 8 > d.size() || d.compare(p + 4, 3, "CWP") != 0) return false;
    p += 8;
    if (!u32(p, k)) return false;
    p += 4;
    for (uint32_t j = 0; j < k; j++) {
      size_t z = d.find('\0', p);
      if (z == std::string::npos || z + 1 >= d.size()) return false;
      std::string key = d.substr(p, z - p);
      unsigned char t = (unsigned char)d[z + 1];
      p = z + 2;
      if (t == 2) {
        size_t z2 = d.find('\0', p);
        if (z2 == std::string::npos) return false;
        std::string val = d.substr(p, z2 - p);
        if (key == "script_id") u.type = val;
        else if (key == "team") u.team = val;
        else if (key == "name") u.name = val;
        p = z2 + 1;
      } else if (t == 0 || t == 1) {
        uint32_t val;
        if (!u32(p, val)) return false;
        if (key == "entity_id") u.entity = val, u.has_entity = true;
        else if (key == "squad_id") u.squad = val, u.has_squad = true;
        else if (key == "tractor_link_id") u.tractor = val;
        else if (key == "trailer_link_id") u.trailer = val;
        p += 4;
      } else if (t == 5) {
        if (p + 12 > d.size()) return false;
        if (key == "position") memcpy(&u.x, d.data() + p, 4), memcpy(&u.y, d.data() + p + 4, 4), memcpy(&u.z, d.data() + p + 8, 4);
        p += 12;
      } else if (t == 7) {
        if (p + 16 > d.size()) return false;
        p += 16;
      } else return false;   // a type no file has shown (📄2b): don't guess
    }
    u.e = p;
    char buf[96];
    snprintf(buf, sizeof buf, "|%d|%d|%d", (int)std::lround(u.x), (int)std::lround(u.y), (int)std::lround(u.z));
    u.dup = u.type + "|" + u.team + buf;
    v.push_back(std::move(u));
  }
  return p == d.size();
}

}  // namespace

bool combine_units(const std::vector<std::string> &files, const std::vector<std::string> &who, const std::string &script,
                   std::string &out, std::vector<std::string> &lines, CombineStats &st) {
  size_t k = files.size();
  if (k < 2) return false;
  // the base first, then the Combine mods from the top
  std::vector<std::vector<PUnit>> L(k);
  std::vector<const std::string *> F(k);
  std::vector<std::string> W(k);
  for (size_t m = 0; m < k; m++) {
    size_t src = m == 0 ? 0 : k - m;
    F[m] = &files[src], W[m] = who[src];
    if (!read_units(*F[m], L[m])) { lines.push_back("  combine: " + W[m] + "'s placed units don't read: " + W[0] + "'s used"); return false; }
  }
  bool same = true;
  for (size_t m = 1; m < k && same; m++) same = *F[m] == *F[0];
  if (same) return false;
  std::set<std::string> words;   // what the base's script names
  {
    std::string w;
    for (size_t i = 0; i <= script.size(); i++) {
      char ch = i < script.size() ? script[i] : ' ';
      if (ch == '<' || ch == '>' || ch == ' ' || ch == ',' || ch == ';' || ch == '"' || ch == '\n' || ch == '\r' || ch == '\t' || ch == '=' || ch == '&') {
        if (!w.empty()) words.insert(w), w.clear();
      } else w += ch;
    }
  }
  // A squad is its squad record and its soldiers, sharing a squad_id (a vehicle has its own); the mods place the same
  // squads under the same ids (Re:Fate and Rebalance, 📄6a 5 Dec), so a squad_id is a slot: one mod's whole squad fills
  // it, never soldiers from two. A unit with no squad_id is a slot of its own.
  struct Slot {
    std::string key;            // "s<squad_id>" or "u<mod>:<index>"
    size_t mod = 0;
    std::vector<size_t> units;  // indexes in L[mod]
    std::string dup;            // its units' types, teams and places: the same in two mods = the same squad
  };
  std::vector<std::vector<Slot>> S(k);
  for (size_t m = 0; m < k; m++) {
    std::map<std::string, size_t> at;
    for (size_t i = 0; i < L[m].size(); i++) {
      std::string key = L[m][i].has_squad ? "s" + std::to_string(L[m][i].squad) : "u" + std::to_string(m) + ":" + std::to_string(i);
      auto it = at.find(key);
      if (it == at.end()) { at[key] = S[m].size(); Slot sl; sl.key = key, sl.mod = m; S[m].push_back(sl); it = at.find(key); }
      S[m][it->second].units.push_back(i);
    }
    for (auto &sl : S[m]) {
      std::vector<std::string> d;
      for (size_t i : sl.units) d.push_back(L[m][i].dup);
      std::sort(d.begin(), d.end());
      for (auto &x : d) sl.dup += x + ";";
    }
  }
  // duplicates first: a squad a higher mod (the base first) places the same is kept once
  size_t total = 0;
  std::set<std::string> seen_dup;
  std::vector<std::vector<bool>> dup(k);
  int dups = 0;
  for (size_t m = 0; m < k; m++) {
    total += S[m].size();
    dup[m].assign(S[m].size(), false);
    for (size_t j = 0; j < S[m].size(); j++) {
      if (seen_dup.count(S[m][j].dup)) dup[m][j] = true, dups++;
      else seen_dup.insert(S[m][j].dup);
    }
  }
  size_t T = (total + k / 2) / k;
  std::set<std::string> filled;              // slots taken
  std::set<std::string> base_slots;
  for (auto &sl : S[0]) base_slots.insert(sl.key);
  std::vector<std::vector<bool>> kept(k);
  for (size_t m = 0; m < k; m++) kept[m].assign(S[m].size(), false);
  std::vector<const PUnit *> kept_units;
  std::set<uint32_t> entities;
  std::set<std::string> names;
  std::vector<size_t> count(k, 0);
  size_t nkept = 0;
  int overlaps = 0, clashes = 0;
  std::function<bool(size_t, size_t, bool)> take = [&](size_t m, size_t j, bool force) -> bool {
    const Slot &sl = S[m][j];
    if (kept[m][j] || filled.count(sl.key) || (dup[m][j] && !force)) return false;
    for (size_t i : sl.units) {
      const PUnit &u = L[m][i];
      if ((!u.name.empty() && names.count(u.name)) || (u.has_entity && entities.count(u.entity))) return clashes++, false;
      if (m > 0 && !base_slots.count(sl.key))   // a squad in a slot the base has stands where the base's stood
        for (auto *x : kept_units) {
          float dx = x->x - u.x, dy = x->y - u.y;
          if (dx * dx + dy * dy < 16.f) return overlaps++, false;
        }
    }
    kept[m][j] = true, filled.insert(sl.key), count[m]++, nkept++;
    for (size_t i : sl.units) {
      const PUnit &u = L[m][i];
      kept_units.push_back(&u);
      if (!u.name.empty()) names.insert(u.name);
      if (u.has_entity) entities.insert(u.entity);
    }
    for (size_t i : sl.units)   // a tractor and its trailer go together (same mod)
      for (uint32_t link : {L[m][i].tractor, L[m][i].trailer})
        if (link)
          for (size_t j2 = 0; j2 < S[m].size(); j2++)
            for (size_t i2 : S[m][j2].units)
              if (L[m][i2].has_entity && L[m][i2].entity == link) take(m, j2, true);
    return true;
  };
  // the base's squads its script names stay
  for (size_t j = 0; j < S[0].size(); j++)
    for (size_t i : S[0][j].units)
      if (!L[0][i].name.empty() && (script.empty() || words.count(L[0][i].name))) { take(0, j, true); break; }
  // equal shares: the next squad always from the mod with the fewest kept (the base first on a tie)
  std::vector<size_t> next(k, 0);
  while (nkept < T) {
    int best = -1;
    for (size_t m = 0; m < k; m++)
      if (next[m] < S[m].size() && (best < 0 || count[m] < count[best])) best = (int)m;
    if (best < 0) break;
    while (next[best] < S[best].size())
      if (take(best, next[best]++, false)) break;
  }
  // every slot the base fills keeps a squad (a mission may count on it): its own where nobody filled it
  for (size_t j = 0; j < S[0].size(); j++)
    if (!filled.count(S[0][j].key)) take(0, j, true);
  // out: the base's kept squads in its order, then the others'
  std::string body;
  uint32_t n = 0;
  int added = 0, dropped = 0, units_added = 0;
  std::map<size_t, int> from;
  for (size_t m = 0; m < k; m++)
    for (size_t j = 0; j < S[m].size(); j++) {
      if (!kept[m][j]) { if (m == 0) dropped++; continue; }
      for (size_t i : S[m][j].units) body += F[m]->substr(L[m][i].b, L[m][i].e - L[m][i].b), n++;
      if (m > 0) added++, from[m]++, units_added += (int)S[m][j].units.size();
    }
  out.assign(F[0]->data(), 4);
  out.append(reinterpret_cast<const char *>(&n), 4);
  out += body;
  st.added += added, st.dropped += dropped, st.duplicates += dups;
  std::string l = "  combine: placed units: " + std::to_string(n) + " (squads and vehicles: " + std::to_string(dropped) + " of " + W[0] + "'s " +
                  std::to_string(S[0].size()) + " replaced";
  for (auto &f : from) l += ", " + std::to_string(f.second) + " from " + W[f.first];
  l += "; " + std::to_string(dups) + " the same in both kept once";
  if (overlaps) l += ", " + std::to_string(overlaps) + " not added: too close to a kept unit";
  if (clashes) l += ", " + std::to_string(clashes) + " not added: name or entity id taken";
  lines.push_back(l + ")");
  (void)units_added;
  return true;
}
}  // namespace tdfmm
