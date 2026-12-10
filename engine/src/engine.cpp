#include "engine.hpp"
#include "combine.hpp"
#include <functional>
#include <algorithm>
#include <chrono>
#include <ctime>
#include <set>
#include "classes.hpp"
#include "swt.hpp"
#include "table.hpp"
#include "text.hpp"
#include "xml.hpp"
#include <cstdio>

namespace tdfmm {

// the game's limit on forces (teams), compiled into logic.dll (📄2 Limits)
constexpr size_t MAX_FORCES = 20;
const char *ENGINE_VERSION = "0.3.7";
const char *MERGED_FOLDER = "tdfmm_merged";
static const char *NOTICE_FILE = "scripts/ui/mainmenucorner.txt";
static const char *NOTICE_ID = "tdfmm_required_notice";

enum Kind { K_NONE, K_TABLE, K_SWT, K_TEXT };

static Kind classify(const std::string &key, const std::string &text) {
  std::string e = ext_of(key);
  if (e == "swt") return is_swt(key, text) ? K_SWT : K_NONE;
  if (e == "xml" && is_table(text)) return K_TABLE;
  if (mergeable_ext(e) && text.find('\0') == std::string::npos) return K_TEXT;   // swt took its own branch above
  return K_NONE;
}

// the notice kit's widget is a block: its line (at column 0) and its property lines (indented with tabs) up to the
// next widget; all of it goes, or the properties would attach to the widget above (📄5.3g)
static std::string drop_notice(const std::string &s) {
  std::string o;
  bool in_notice = false;
  for (auto &l : split_lines(s)) {
    bool widget_line = !l.empty() && l[0] != '\t' && l[0] != '\r' && l[0] != '\n';
    if (widget_line) in_notice = l.find(NOTICE_ID) != std::string::npos;
    else if (!in_notice && l.find(NOTICE_ID) != std::string::npos) continue;
    if (!in_notice) o += l;
  }
  return o;
}

struct Contrib {
  const Mod *mod = nullptr;
  const ModFile *file = nullptr;
  Mode mode = Mode::Merge;
  std::string layer;  // layer: "" base, "dlc"
  bool allow_remove = true;
};

// one composed result, folded from vanilla over the contributions (bottom of the list first)
struct Folder {
  Kind kind = K_NONE;
  const std::set<std::string> *new_content = nullptr;   // for Add new items (shop lists)
  std::vector<std::string> lines;  // report lines
  int conflicts = 0, fallbacks = 0;
  int changers = 0;                 // contributions that changed something (for the status: "strres.xml (4 mods)")

  bool run(const std::string &key, const std::vector<std::string> &hist, const std::vector<Contrib> &cs, std::string &out) {
    bool notice = key == NOTICE_FILE;
    std::vector<XBook> hb;
    std::vector<SDoc> hs;
    std::vector<std::vector<std::string>> ht;
    for (size_t i = 0; i < hist.size(); i++) {
      std::string e;
      if (kind == K_TABLE) { XBook b; if (b.parse(hist[i], e)) hb.push_back(std::move(b)); else lines.push_back("  (a vanilla copy doesn't parse: " + e + "; left out)"); }
      if (kind == K_SWT) { SDoc d; if (d.parse(hist[i], e)) hs.push_back(std::move(d)); else lines.push_back("  (a vanilla copy doesn't parse: " + e + "; left out)"); }
      if (kind == K_TEXT) ht.push_back(split_lines(hist[i]));
    }
    std::vector<const XBook *> hbp;
    for (auto &b : hb) hbp.push_back(&b);
    std::vector<const SDoc *> hsp;
    for (auto &d : hs) hsp.push_back(&d);
    // the result so far: structured, or raw text after a fallback
    XBook rb;
    SDoc rs;
    std::vector<std::string> rt;
    bool structured = false;
    std::string raw;
    if (kind == K_TABLE && !hb.empty()) rb = hb.back(), structured = true;
    if (kind == K_SWT && !hs.empty()) rs = hs.back(), structured = true;
    if (kind == K_TEXT && !ht.empty()) rt = ht.back(), structured = true;
    bool have = structured;
    std::vector<SDoc> comb;            // Combine (📄5.3m §5): the scripts of the mods set to it so far, bottom first
    std::vector<std::string> comb_who;
    comb.reserve(cs.size());
    for (auto &c : cs) {
      std::string text;
      int mapped = 0;
      if (!read_mod_file(*c.file, text, &mapped)) { lines.push_back("  " + c.mod->folder + ": can't read " + p8(c.file->file) + " (skipped)"); continue; }
      if (c.file->slot_map) lines.push_back("  " + c.mod->folder + (c.layer.empty() ? "" : " (" + c.layer + ")") + ": slot types renamed by " + EMM_DIR + "/" + SLOT_MAP_FILE + ": " + std::to_string(mapped) + (mapped == 1 ? " cell" : " cells"));
      if (notice) text = drop_notice(text);
      std::string who = c.mod->folder + (c.layer.empty() ? "" : " (" + c.layer + ")");
      Mode mode = have ? c.mode : Mode::Replace;
      if (kind != K_TABLE && mode == Mode::AddNew) mode = Mode::Append;   // lists only exist in tables
      if (c.mode == Mode::Combine && kind != K_SWT) mode = Mode::Replace;  // only a script's spawned units combine
      if (c.mode == Mode::Combine && kind == K_SWT) {
        SDoc md;
        std::string pe;
        if (!md.parse(text, pe)) {
          raw = text, structured = false, fallbacks++, changers++, comb.clear(), comb_who.clear();
          lines.push_back("  " + who + ": doesn't parse (" + pe + "): used as a whole file");
          have = true;
          continue;
        }
        changers++;
        if (comb.empty()) {   // combined into the result so far, if a mod below gave it (user, 5 Dec: never the game's own)
          size_t me = &c - &cs[0];
          if (me > 0 && have && structured) comb.push_back(rs), comb_who.push_back(cs[me - 1].mod->folder + (cs[me - 1].layer.empty() ? "" : " (" + cs[me - 1].layer + ")"));
          else {
            rs = std::move(md), have = true, structured = true;
            comb.push_back(rs), comb_who.push_back(who);
            lines.push_back("  " + who + " (combine): no mod below to combine into: the whole file");
            continue;
          }
        }
        comb.push_back(std::move(md)), comb_who.push_back(who);
        have = true, structured = true;
        std::vector<const SDoc *> dp;
        for (auto &d : comb) dp.push_back(&d);
        CombineStats cst;
        rs = combine_swt(dp, comb_who, lines, cst);
        lines.push_back("  " + who + " (combine): combined into " + comb_who[0] + ": " + std::to_string(cst.triggers) + " triggers; " +
                        std::to_string(cst.added) + " units added, " + std::to_string(cst.dropped) + " of " + comb_who[0] + "'s left out, " +
                        std::to_string(cst.duplicates) + " duplicates kept once" + (cst.skipped ? ", " + std::to_string(cst.skipped) + " triggers with another structure kept as " + comb_who[0] + " has them" : ""));
        continue;
      }
      if (c.mode != Mode::Combine) comb.clear(), comb_who.clear();   // a mod above that doesn't combine ends the set
      std::string e;
      if (!structured && have && kind != K_TEXT) {  // after a fallback: try to read the raw result again
        if (kind == K_TABLE) structured = rb.parse(raw, e);
        if (kind == K_SWT) structured = rs.parse(raw, e);
        if (!structured) mode = Mode::Replace;
      }
      if (kind == K_TEXT) {
        auto m = split_lines(text);
        if (mode == Mode::Replace) { if (m != rt) changers++; rt = m; lines.push_back("  " + who + " (replace): the whole file"); }
        else if (mode == Mode::Append) {
          if (!rt.empty() && !rt.back().empty() && rt.back().back() != '\n') rt.back() += "\n";
          rt.insert(rt.end(), m.begin(), m.end());
          if (!m.empty()) changers++;
          lines.push_back("  " + who + " (append): added at the end");
        } else {
          // base: the vanilla version nearest to the mod's file (the one it was most likely made from)
          const std::vector<std::string> *base = nullptr;
          size_t best = (size_t)-1;
          static const std::vector<std::string> empty;
          for (auto &h : ht) { size_t d = diff_size(h, m); if (d < best) best = d, base = &h; }
          if (!base) base = &empty;
          std::vector<std::string> o;
          int nc = 0;
          if (m != *base) changers++;
          if (diff3_merge(*base, rt, m, o, &nc)) { rt = o; lines.push_back("  " + who + " (merge): merged"); }
          else {
            rt = m, conflicts++;
            lines.push_back("  conflict: " + who + " and the result so far change the same lines (" + std::to_string(nc) + " places): " + who + "'s whole file used");
          }
        }
        structured = have = true;
        continue;
      }
      if (mode == Mode::Replace) {
        bool okp = kind == K_TABLE ? rb.parse(text, e) : rs.parse(text, e);
        structured = okp;
        if (!okp) raw = text, fallbacks++, lines.push_back("  " + who + ": doesn't parse (" + e + "): used as a whole file");
        else lines.push_back("  " + who + " (replace): the whole file");
        changers++;
        have = true;
        continue;
      }
      MergeStats st;
      if (kind == K_TABLE) {
        XBook mb;
        if (!mb.parse(text, e)) { rb = XBook(), raw = text, structured = false, fallbacks++, changers++; lines.push_back("  " + who + ": doesn't parse (" + e + "): used as a whole file"); continue; }
        MergeOpts mo;
        mo.allow_remove = c.allow_remove, mo.new_content = new_content;
        st = merge_table(rb, mb, hbp, mode, who, lines, mo);
      } else {
        SDoc md;
        if (!md.parse(text, e)) { raw = text, structured = false, fallbacks++, changers++; lines.push_back("  " + who + ": doesn't parse (" + e + "): used as a whole file"); continue; }
        st = merge_swt(rs, md, hsp, mode, who, lines, c.allow_remove);
      }
      conflicts += st.conflicts;
      if (st.changed || st.added || st.deleted) changers++;
      std::string unit = kind == K_TABLE ? "rows" : "elements";
      std::string l = "  " + who + " (" + std::string(mode_name(mode)) + "): " + std::to_string(st.changed) + " " + unit + " changed, " + std::to_string(st.added) + " added";
      if (st.deleted) l += ", " + std::to_string(st.deleted) + " deleted";
      if (st.ignored) l += ", " + std::to_string(st.ignored) + " ignored (append)";
      if (st.old_vanilla) l += "; " + std::to_string(st.old_vanilla) + " old vanilla values kept current";
      if (st.conflicts) l += "; " + std::to_string(st.conflicts) + " conflicts";
      lines.push_back(l);
    }
    if (kind == K_TEXT) out = join_lines(rt);
    else if (!structured) out = raw;
    else out = kind == K_TABLE ? rb.write() : rs.write();
    return have;
  }
};

static std::string stamp(const fs::path &p) {
  std::error_code ec;
  auto sz = fs::file_size(p, ec);
  auto t = fs::last_write_time(p, ec);
  return std::to_string(ec ? 0 : sz) + " " + std::to_string((long long)t.time_since_epoch().count());
}

static void game_pak_files(const fs::path &g, const std::string &lang, std::vector<fs::path> &v) {
  std::error_code ec;
  auto add = [&](const fs::path &d) {
    std::vector<fs::path> f;
    for (auto &e : fs::directory_iterator(d, ec))
      if (e.is_regular_file() && lower(p8(e.path().extension())) == ".pak") f.push_back(e.path());
    std::sort(f.begin(), f.end());
    v.insert(v.end(), f.begin(), f.end());
  };
  add(g);
  add(g / "localization" / u8p(lang));
  for (auto &d : fs::directory_iterator(g / "dlc", ec))
    if (d.is_directory()) add(d.path()), add(d.path() / "localization" / u8p(lang));
}

static bool manifest_for(const Options &o, const std::vector<Mod> &mods, std::string &m) {
  m = std::string("tdfmm composite manifest 1\nengine ") + ENGINE_VERSION + "\nlang " + o.lang + "\n";
  m += "order";  // the enabled mods, top first (not mods.json's time: the core rewrites that file itself)
  for (auto &md : mods) m += " " + md.folder;
  m += "\n";
  m += "tdfmm_json " + stamp(o.mods_json.parent_path() / "tdfmm.json") + "\n";
  m += std::string("default ") + mode_name(o.default_mode) + (o.class_rules ? "" : " no-class-rules") + "\n";
  for (auto &e : o.edits) m += "edit " + e.rel + " " + e.id + "\n";
  for (auto &md : mods) {
    m += "mod " + md.folder + " " + p8(md.dir) + "\n";
    auto st = [](const ModFile &f) { return f.stamp.empty() ? stamp(f.file) : f.stamp; };
    for (auto &f : md.base) if (mergeable_ext(ext_of(f.first))) m += " " + f.first + " " + st(f.second) + "\n";
    for (auto &d : md.dlc)
      for (auto &f : d.second) if (mergeable_ext(ext_of(f.first))) m += " dlc/" + d.first + "/" + f.first + " " + st(f.second) + "\n";
  }
  std::vector<fs::path> paks;
  game_pak_files(o.game, o.lang, paks);
  for (auto &p : paks) m += "source " + p8(rel_to(p, o.game)) + " " + stamp(p) + "\n";
  return true;
}

bool build_manifest(const Options &o, std::string &manifest, std::string &err) {
  std::vector<Mod> mods;
  std::vector<std::string> notes;
  if (!load_mods(o.game, o.workshop, o.mods_json, o.lang, mods, notes, err)) return false;
  for (auto &m : mods) m.default_mode = o.default_mode, m.class_rules = o.class_rules;
  return manifest_for(o, mods, manifest);
}

static std::string mod_mode(const Mod &m) {   // the mod's own load type, for the report (per-file globs aside)
  Mode md = m.default_mode;
  for (const Json *b : {&m.user, &m.tdfmm})
    if (b->type == Json::Obj && parse_mode(b->str("mode"), md)) return mode_name(md);
  return std::string(mode_name(m.default_mode)) + ", the default";
}

// a plain 256x144 icon (16:9, as the game's mods README asks): dark, with a steel-blue band and three bars
static std::string make_icon() {
  const int W = 256, H = 144;
  std::string d(128, '\0');
  auto put32 = [&](size_t at, uint32_t v) { for (int i = 0; i < 4; i++) d[at + i] = char((v >> (8 * i)) & 0xff); };
  d[0] = 'D', d[1] = 'D', d[2] = 'S', d[3] = ' ';
  put32(4, 124);                      // header size
  put32(8, 0x1 | 0x2 | 0x4 | 0x1000 | 0x8);  // caps, height, width, pixel format, pitch
  put32(12, H), put32(16, W), put32(20, W * 4);
  put32(76, 32), put32(80, 0x41);     // pixel format: RGB with alpha
  put32(88, 32), put32(92, 0x00ff0000), put32(96, 0x0000ff00), put32(100, 0x000000ff), put32(104, 0xff000000);
  put32(108, 0x1000);                 // texture
  for (int y = 0; y < H; y++)
    for (int x = 0; x < W; x++) {
      uint8_t r = 24, g = 26, b = 30;
      if (y >= 52 && y < 92) r = 46, g = 78, b = 112;
      for (int k = 0; k < 3; k++)
        if (x >= 60 + k * 50 && x < 96 + k * 50 && y >= 60 && y < 84) r = 200, g = 210, b = 220;
      d += char(b), d += char(g), d += char(r), d += char(255);
    }
  return d;
}

bool read_text(const fs::path &p, std::string &out) { return read_file(p, out); }

std::string game_language(const fs::path &user) {
  std::string cur, opt;
  if (!read_file(user / "profiles" / "current", cur)) return "en";
  cur = trim(cur);
  if (cur.empty() || !read_file(user / "profiles" / u8p(cur) / "gameoptions.xml", opt)) return "en";
  size_t a = opt.find("<game.language>"), b = opt.find("</game.language>");
  if (a == std::string::npos || b == std::string::npos || b < a) return "en";
  std::string l = trim(opt.substr(a + 15, b - a - 15));
  for (char c : l) if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || c == '-')) return "en";
  return l.empty() ? "en" : l;
}

bool ensure_first(const fs::path &mods_json, const std::string &folder, const std::string &retire, bool &changed, std::string &err) {
  changed = false;
  std::string t;
  Json list;
  if (!read_file(mods_json, t)) t = "[]";
  if (!json_parse(t, list, err) || list.type != Json::Arr) { err = "mods.json: " + (err.empty() ? std::string("not a list") : err); return false; }
  bool ok = !list.a.empty() && list.a[0].type == Json::Obj && list.a[0].str("folder") == folder && list.a[0].boolean("enabled");
  for (size_t i = 1; ok && i < list.a.size(); i++)
    if (list.a[i].str("folder") == folder || (!retire.empty() && list.a[i].str("folder") == retire && list.a[i].boolean("enabled"))) ok = false;
  if (ok) return true;
  Json out;
  out.type = Json::Arr;
  Json e;
  e.type = Json::Obj;
  Json tr; tr.type = Json::Bool, tr.b = true;
  Json fo; fo.type = Json::Str, fo.s = folder;
  e.o.emplace_back("enabled", tr);
  e.o.emplace_back("folder", fo);
  out.a.push_back(e);
  for (auto &it : list.a) {
    if (it.type == Json::Obj && it.str("folder") == folder) continue;
    Json c = it;
    if (!retire.empty() && c.type == Json::Obj && c.str("folder") == retire)
      for (auto &kv : c.o) if (kv.first == "enabled") kv.second.type = Json::Bool, kv.second.b = false;
    out.a.push_back(c);
  }
  std::string text = json_write(out, 0);
  // the player's own list: the version before each rewrite is kept beside it (📄5.3k)
  write_file(mods_json.parent_path() / "mods.json.tdfmm_backup", t);
  if (!write_file(mods_json, text)) { err = "can't write " + p8(mods_json); return false; }
  changed = true;
  return true;
}
bool ensure_merged_first(const fs::path &mods_json, bool &changed, std::string &err) {
  return ensure_first(mods_json, MERGED_FOLDER, "", changed, err);
}

static bool build_impl(const Options &o, BuildResult &res, std::string &err, std::vector<std::string> &generated) {
  Game g;
  if (!g.open(o.game, o.lang, err)) return false;
  std::vector<Mod> mods;
  std::vector<std::string> notes;
  if (!load_mods(o.game, o.workshop, o.mods_json, o.lang, mods, notes, err)) return false;
  for (auto &m : mods) m.default_mode = o.default_mode, m.class_rules = o.class_rules;
  std::vector<const Mod *> bottom_up;
  for (auto it = mods.rbegin(); it != mods.rend(); ++it) bottom_up.push_back(&*it);

  std::string rep = std::string("TDFD Extended Mod Manager: merge report (engine ") + ENGINE_VERSION + ")\n";
  {
    std::time_t now = std::time(nullptr);
    char buf[64];
    std::strftime(buf, sizeof buf, "%Y-%m-%d %H:%M:%S", std::localtime(&now));
    rep += std::string("built ") + buf + "; game " + p8(o.game) + "; language " + o.lang + "\n\nMods, top of the list first (the top wins a shared value):\n";
  }
  res.mods = (int)mods.size();
  for (size_t i = 0; i < mods.size(); i++)
    rep += "  " + std::to_string(i + 1) + ". " + mods[i].folder + (mods[i].name.empty() ? "" : " \"" + mods[i].name + "\"") + " (" + mod_mode(mods[i]) + ")" + (mods[i].workshop ? " [Workshop]" : "") + "\n";
  for (auto &n : notes) rep += "  note: " + n + "\n";
  rep += "\n";

  std::error_code ec;
  // `generated`: relative paths written (in_mod_folder: listed for the next rebuild; removed again if the build fails)
  if (!o.in_mod_folder) for (const char *sub : {"basis", "localization", "dlc"}) fs::remove_all(o.out / sub, ec);
  else {   // only what the last build wrote; then the directories it left empty
    std::string g;
    if (read_file(o.out / "tdfmm_generated.txt", g)) {
      size_t a = 0;
      while (a < g.size()) {
        size_t b2 = g.find('\n', a);
        std::string l = g.substr(a, b2 == std::string::npos ? std::string::npos : b2 - a);
        a = b2 == std::string::npos ? g.size() : b2 + 1;
        if (!l.empty() && l.back() == '\r') l.pop_back();
        // only plain relative paths inside the folder: never "..", a drive or a root (audit 1 Dec, item 5: an
        // absolute path joined onto o.out replaces it, so a tampered list could point anywhere)
        fs::path rp = u8p(l);
        if (l.empty() || l.find("..") != std::string::npos || l.find(':') != std::string::npos || l[0] == '/' || l[0] == '\\' ||
            rp.is_absolute() || rp.has_root_name() || rp.has_root_directory())
          continue;
        fs::path p = o.out / rp;
        fs::remove(p, ec);
        for (fs::path d = p.parent_path(); d != o.out && d.has_parent_path() && fs::is_empty(d, ec); d = d.parent_path()) fs::remove(d, ec);
      }
    }
  }
  auto rel_of = [&](const fs::path &p) { return rel_to(p, o.out).generic_u8string(); };
  std::string body, skipped;
  int n_skipped = 0, unchanged = 0;
  auto top_text = [](const std::vector<Contrib> &cs, const std::string &layer, std::string &t) {
    for (auto it = cs.rbegin(); it != cs.rend(); ++it)
      if (it->layer == layer) return read_file(it->file->file, t);
    return false;
  };

  auto read_hist = [&](const std::vector<Copy> &cp, std::vector<std::string> &hist) {
    for (auto &c : cp) {
      std::string t, e;
      if (g.read(c, t, e)) hist.push_back(std::move(t));
      else notes.push_back(c.src->label + ":" + c.key + ": " + e);
    }
  };
  // ---- the factions check (3 Dec): the game takes at most 20 forces, and a relations table only if it is square with
  // the rows in the same order as the columns (📄2 Limits); a table it rejects leaves every unit without a team and the
  // game crashes. A merged result that breaks this isn't written (the game loads the top mod's copy, as without the
  // manager), and neither is its partner file in the same folder, so the forces and their relations stay one mod's.
  std::set<std::string> faction_failed;                   // folders (relative to the output) where a check failed
  std::vector<std::pair<fs::path, std::string>> faction_written;
  auto faction_file = [](const std::string &key) {
    return key == "scripts/species/forces.xml" || key == "scripts/species/forces_relations.xml" ||
           key == "scripts/species/forces_network.xml" || key == "scripts/species/forces_relations_network.xml";
  };
  auto faction_check = [](const std::string &key, const std::string &text, std::string &why) {
    XBook b;
    std::string e;
    if (!b.parse(text, e) || b.sheets.empty()) return true;   // not a table: the merge said so already
    const XSheet &sh = b.sheets[0];
    std::vector<std::string> rows, cols;
    for (size_t j = 1; j < sh.rows.size(); j++)
      if (!sh.rows[j].deleted && !sh.rows[j].key.empty() && sh.rows[j].key[0] != '#') rows.push_back(sh.rows[j].key);
    if (rows.size() > MAX_FORCES) { why = std::to_string(rows.size()) + " forces (the game allows " + std::to_string(MAX_FORCES) + ")"; return false; }
    if (key.find("relations") != std::string::npos) {
      for (auto &kv : sh.colname)
        if (kv.first > 1 && !kv.second.empty() && kv.second[0] != '#') cols.push_back(kv.second);
      if (cols != rows) {
        size_t i = 0;
        while (i < rows.size() && i < cols.size() && rows[i] == cols[i]) i++;
        why = "the relations table isn't square with its rows in the same order as its columns (" + std::to_string(rows.size()) + " rows, " +
              std::to_string(cols.size()) + " columns; first difference at " + std::to_string(i + 1) + ": row '" + (i < rows.size() ? rows[i] : "") +
              "', column '" + (i < cols.size() ? cols[i] : "") + "')";
        return false;
      }
    }
    return true;
  };
  // the game wants row i and column i to be the same force. The table merge puts a new row after the row before it in
  // its mod, but a new column at the end, so two mods' new forces can come out in different orders: rows follow the
  // columns here (rows only move; their text is kept)
  auto faction_order = [](std::string &text) {
    XBook b;
    std::string e;
    if (!b.parse(text, e) || b.sheets.empty()) return;
    XSheet &sh = b.sheets[0];
    std::map<std::string, int> colpos;
    for (auto &kv : sh.colname) if (kv.first > 1 && !kv.second.empty()) colpos.emplace(kv.second, kv.first);
    std::vector<size_t> at;
    std::vector<XRow> keyed;
    for (size_t j = 1; j < sh.rows.size(); j++)
      if (!sh.rows[j].deleted && colpos.count(sh.rows[j].key) && sh.rows[j].orig_index == 0) at.push_back(j), keyed.push_back(sh.rows[j]);
    std::vector<XRow> sorted = keyed;
    std::stable_sort(sorted.begin(), sorted.end(), [&](const XRow &a, const XRow &b2) { return colpos[a.key] < colpos[b2.key]; });
    bool moved = false;
    for (size_t i = 0; i < at.size(); i++) if (sorted[i].key != keyed[i].key) moved = true;
    if (!moved) return;
    for (size_t i = 0; i < at.size(); i++) sh.rows[at[i]] = sorted[i];
    sh.rows_changed();
    text = b.write();
  };
  std::map<std::string, std::string> base_written;   // the composite's base-layer files, by key (Run in)
  // `game_pick`: what the game loads for this path without the composite; an identical result isn't written
  auto emit = [&](const std::string &key, const fs::path &dest, const std::string &label, Folder &f, const std::vector<std::string> &hist,
                  const std::vector<Contrib> &cs, const std::string &vanilla_from, const std::string &game_pick) {
    std::string out;
    if (!f.run(key, hist, cs, out)) return;
    std::string why;
    if (faction_file(key) && key.find("relations") != std::string::npos) faction_order(out);
    if (faction_file(key) && !faction_check(key, out, why)) {
      faction_failed.insert(rel_of(dest.parent_path()));
      res.fallbacks++;
      res.warnings.push_back("factions: " + why + " in " + label + "; the top mod's faction files are used whole");
      body += key + " -> " + label + ": not written: factions check: " + why + ". The game loads the top mod's copy, as without the manager.\n";
      for (auto &l : f.lines) body += l + "\n";
      body += "\n";
      return;
    }
    auto note_file = [&](bool written) {   // the per-file summary for the status (by name: DLC layers fold together)
      std::string name = p8(dest.filename());   // as the mod spells it (the key is lower case)
      for (auto &fr : res.files)
        if (fr.name == name) { fr.written |= written, fr.mods_changed = std::max(fr.mods_changed, f.changers), fr.conflicts += f.conflicts; return; }
      res.files.push_back({name, written, f.changers, f.conflicts});
    };
    if (out == game_pick) {  // listed, not written
      note_file(false);
      unchanged++;
      res.conflicts += f.conflicts, res.fallbacks += f.fallbacks;
      body += key + " -> " + label + ": not written (the merge gives exactly the copy the game loads anyway)\n";
      for (auto &l : f.lines) body += l + "\n";
      body += "\n";
      return;
    }
    if (!write_file(dest, out)) { err = "can't write " + p8(dest); return; }
    generated.push_back(rel_of(dest));
    if (label.compare(0, 4, "dlc/") != 0) base_written[key] = out;   // what every mode sees here unless its layer differs
    if (faction_file(key)) faction_written.push_back({dest, key});
    note_file(true);
    res.composed++, res.conflicts += f.conflicts, res.fallbacks += f.fallbacks;
    body += key + " -> " + label + "\n";
    body += "  vanilla: " + (vanilla_from.empty() ? std::string("none") : vanilla_from + " (" + std::to_string(hist.size()) + " version" + (hist.size() == 1 ? "" : "s") + ")") + "\n";
    for (auto &l : f.lines) body += l + "\n";
    body += "\n";
  };

  // ---- new content, for Add new items (📄5.3m §4): rows of the mods' tables (outside the shops) that the game's own
  // copy of that table doesn't have, from mods whose class for that table isn't Off. Only when a mod uses Add new items.
  std::set<std::string> new_content;
  {
    bool any_addnew = false;
    for (auto &m : mods) {
      for (auto &f : m.base) if (!any_addnew && ext_of(f.first) == "xml" && m.mode_for(f.first) == Mode::AddNew) any_addnew = true;
      for (auto &d : m.dlc)
        for (auto &f : d.second) if (!any_addnew && ext_of(f.first) == "xml" && m.mode_for(f.first) == Mode::AddNew) any_addnew = true;
    }
    auto collect = [&](const Mod &m, const std::string &key, const ModFile &mf, const std::vector<Copy> &cp) {
      if (key.rfind("scripts/species/", 0) != 0 || ext_of(key) != "xml") return;
      if (std::string(class_of(key).id) == "shops") return;
      Mode md = m.mode_for(key);
      if (md == Mode::Off) return;
      std::string t, e, vt;
      XBook mb, vb;
      if (!read_file(mf.file, t) || !mb.parse(t, e)) return;
      bool have_v = !cp.empty() && g.read(cp.back(), vt, e) && vb.parse(vt, e);
      for (auto &sh : mb.sheets) {
        const XSheet *vs = have_v ? vb.sheet(sh.name) : nullptr;
        for (size_t j = 1; j < sh.rows.size(); j++) {
          const std::string &k = sh.rows[j].key;
          if (k.empty() || k[0] == '#') continue;
          if (!vs || vs->last_row(k) < 0) new_content.insert(lower(k));   // shop lists match names in any case
        }
      }
    };
    if (any_addnew)
      for (auto &m : mods) {
        for (auto &f : m.base) collect(m, f.first, f.second, g.copies(f.first));
        for (auto &d : m.dlc) {
          std::string D;
          for (auto &x : g.dlcs()) if (lower(x) == d.first) D = x;
          if (D.empty()) continue;
          for (auto &f : d.second) collect(m, f.first, f.second, g.copies(f.first, D));
        }
      }
  }

  // ---- base mode: every path a mod has in basis\ or localization\<lang>\basis_<lang>\ (📄5.3f)
  std::set<std::string> keys;
  for (auto &m : mods)
    for (auto &f : m.base) keys.insert(f.first);
  std::map<std::string, Kind> kinds;
  for (auto &key : keys) {
    std::vector<Contrib> all, cs;   // every mod's copy; those that take part (Off ones don't)
    bool loc = false, any_merge = false;
    const ModFile *top = nullptr;
    for (auto *m : bottom_up) {
      auto it = m->base.find(key);
      if (it == m->base.end()) continue;
      Contrib c{m, &it->second, m->mode_in(key, ""), "", m->allow_remove()};   // Off where it doesn't run in base mode
      if (c.mode != Mode::Replace || (it->second.slot_map && c.mode != Mode::Off)) any_merge = true;   // a slot-type map changes the file
      loc |= it->second.loc;
      top = &it->second;
      all.push_back(c);
      if (c.mode != Mode::Off) cs.push_back(c);
    }
    auto cp = g.copies(key);
    bool notice = key == NOTICE_FILE;
    if (!notice && !(any_merge && (!cp.empty() || all.size() >= 2))) continue;
    if (cs.empty() && cp.empty()) continue;   // only Off mods have it and the game doesn't: new content, loads as it is
    std::vector<std::string> hist;
    read_hist(cp, hist);
    std::string sample;
    if (!hist.empty()) sample = hist.back();
    else read_file(top->file, sample);
    Kind k = classify(key, sample);
    if (k == K_NONE) {
      int combining = 0;   // placed units of mods set to Combine: combined below, not "the top one's copy"
      for (auto &c : all) combining += c.mode == Mode::Combine;
      if (all.size() >= 2 && !(ends_with(key, ".units.swp") && combining >= 1)) { n_skipped++; skipped += "  " + key + " (" + std::to_string(all.size()) + " mods; the top one's copy is used)\n"; }
      continue;
    }
    kinds[key] = k;
    if (!cp.empty() && cp.back().src->loc) loc = true;
    fs::path dest = loc ? o.out / "localization" / u8p(o.lang) / u8p("basis_" + o.lang) / u8p(top->rel) : o.out / "basis" / u8p(top->rel);
    std::string label = loc ? "localization/" + o.lang + "/basis_" + o.lang + "/" + top->rel : "basis/" + top->rel;
    Folder f;
    f.kind = k, f.new_content = &new_content;
    std::string pick;
    top_text(all, "", pick);  // base mode: the top mod's copy wins
    emit(key, dest, label, f, hist, cs, cp.empty() ? "" : cp.back().src->label, pick);
    if (!err.empty()) return false;
  }

  // ---- DLC modes: the mods' dlc\<D> layers, merged within that DLC only (user, 2 Dec). As in the game: where the DLC
  // has its own copy of a path, it hides every base layer (vanilla and mods), so only the mods' dlc layers merge onto
  // it; where it has none, the base copy and the mods' base layers are visible in that mode too, so they take part.
  // (Until 0.2.1 a mod's base-layer change was also re-applied onto the DLC's own copy, "apply across modes": that put
  // the main campaign's global_map.swt triggers into Uprising's map script and broke it, first tester, 2 Dec.)
  // Run in (📄5.3m §3): a mod that runs in base mode but not in this DLC, or the other way round, makes the mode's
  // view of its base-layer paths differ from the base layer's: those paths are composed for the DLC too (where the DLC
  // has no copy of its own; where it has, base layers don't show there anyway) and written into its layer, which the
  // game mounts above every mod's base layer.
  for (auto &D : g.dlcs()) {
    std::string dl = lower(D);
    std::set<std::string> dkeys, run_diff;
    for (auto &m : mods) {
      auto it = m.dlc.find(dl);
      if (it != m.dlc.end())
        for (auto &f : it->second) dkeys.insert(f.first);
      if (m.runs_in("") != m.runs_in(D))
        for (auto &f : m.base) if (mergeable_ext(ext_of(f.first))) run_diff.insert(f.first), dkeys.insert(f.first);
    }
    for (auto &key : dkeys) {
      auto cp = g.copies(key, D), cpb = g.copies(key);
      bool dlc_has = cp.size() > cpb.size();
      bool differs = run_diff.count(key) && !dlc_has;   // composed here only because of Run in
      // the mods' base layers only where the DLC has no copy of its own (they are what the game shows there), then
      // their dlc layers
      std::vector<Contrib> all, cs;
      bool any_merge = false, any_dlc = false;
      const ModFile *top = nullptr;
      for (auto *m : bottom_up) {
        if (dlc_has) break;
        auto it = m->base.find(key);
        if (it == m->base.end()) continue;
        all.push_back({m, &it->second, m->mode_in(key, D), "", m->allow_remove()});
        any_merge |= all.back().mode != Mode::Replace || (it->second.slot_map && all.back().mode != Mode::Off);
        top = &it->second;
      }
      for (auto *m : bottom_up) {
        auto it = m->dlc.find(dl);
        if (it == m->dlc.end()) continue;
        auto f = it->second.find(key);
        if (f == it->second.end()) continue;
        all.push_back({m, &f->second, m->mode_in(key, D), "dlc/" + D, m->allow_remove()});
        any_merge |= all.back().mode != Mode::Replace || (f->second.slot_map && all.back().mode != Mode::Off);
        any_dlc = true;
        top = &f->second;
      }
      for (auto &c : all) if (c.mode != Mode::Off) cs.push_back(c);
      if (!differs && (!any_dlc || !any_merge || (cp.empty() && all.size() < 2))) continue;
      if (cs.empty() && cp.empty()) continue;
      bool dloc = !cp.empty() && cp.back().src->loc;
      for (auto &c : all) dloc |= c.file->loc;
      // where the DLC has its own copy, only its versions are history: the base mode's copies are another file to the
      // game (Uprising's global_map.swt is not the campaign's), so they can't say what a mod changed or removed
      if (dlc_has) cp.erase(cp.begin(), cp.begin() + cpb.size());
      std::vector<std::string> hist;
      read_hist(cp, hist);
      std::string sample;
      if (!hist.empty()) sample = hist.back();
      else read_file(top->file, sample);
      Kind k = classify(key, sample);
      if (k == K_NONE) continue;
      std::string dsub = dloc ? "localization/" + o.lang + "/basis_" + o.lang : "basis";
      fs::path dest = o.out / "dlc" / u8p(D) / u8p(dsub) / u8p(top->rel);
      Folder f;
      f.kind = k, f.new_content = &new_content;
      std::string pick;  // DLC mode: the top mod's dlc layer, else the DLC's own copy, else the composite's base-layer
      if (!top_text(all, "dlc/" + D, pick)) {   // file, else the top mod's base copy
        if (dlc_has && !hist.empty()) pick = hist.back();
        else if (base_written.count(key)) pick = base_written[key];
        else if (!top_text(all, "", pick) && !hist.empty()) pick = hist.back();
      }
      emit(key, dest, "dlc/" + D + "/" + dsub + "/" + top->rel, f, hist, cs, cp.empty() ? "" : cp.back().src->label, pick);
      if (!err.empty()) return false;
    }
  }

  // ---- Combine (📄5.3m §5): a map's placed units (<map>.units.swp) of the mods set to Combine at the top of the list
  // for that file, combined into the first mod below them that isn't (a mod above that isn't decides alone; Off ones
  // step aside; with no mod below, the lowest Combine mod is the base)
  {
    auto combine_map = [&](const std::string &key, const std::string &view, std::vector<std::pair<const Mod *, const ModFile *>> top_first,
                           const fs::path &dest, const std::string &label, const std::function<const ModFile *(const Mod *, const std::string &)> &script_of) {
      std::vector<std::pair<const Mod *, const ModFile *>> set;   // the Combine mods from the top, then the one they combine into
      for (auto &c : top_first) {
        Mode md = c.first->mode_in(key, view);
        if (md == Mode::Off) continue;
        if (md != Mode::Combine) { if (!set.empty()) set.push_back(c); break; }
        set.push_back(c);
      }
      if (set.size() < 2) return;
      std::vector<std::string> files, who;
      for (auto it = set.rbegin(); it != set.rend(); ++it) {
        std::string d;
        if (!read_file(it->second->file, d)) { notes.push_back(key + ": can't read " + it->first->folder + "'s copy (not combined)"); return; }
        files.push_back(std::move(d)), who.push_back(it->first->folder);
      }
      std::string script, out;
      std::string skey = key.substr(0, key.size() - 10) + ".swt";
      if (const ModFile *sf = script_of(set.back().first, skey)) read_file(sf->file, script);   // the base's map script
      std::vector<std::string> l;
      CombineStats cst;
      if (!combine_units(files, who, script, out, l, cst)) { for (auto &x : l) body += key + " -> " + label + ":" + x.substr(1) + "\n"; return; }
      if (!write_file(dest, out)) { err = "can't write " + p8(dest); return; }
      generated.push_back(rel_of(dest));
      res.composed++;
      body += key + " -> " + label + "\n";
      for (auto &x : l) body += x + "\n";
      body += "\n";
    };
    for (auto &key : [&] { std::set<std::string> k; for (auto &m : mods) for (auto &f : m.base) if (ends_with(f.first, ".units.swp")) k.insert(f.first); return k; }()) {
      std::vector<std::pair<const Mod *, const ModFile *>> tf;
      for (auto &m : mods) { auto it = m.base.find(key); if (it != m.base.end()) tf.push_back({&m, &it->second}); }
      fs::path dest = o.out / "basis" / u8p(tf[0].second->rel);
      combine_map(key, "", tf, dest, rel_of(dest), [](const Mod *m, const std::string &sk) -> const ModFile * {
        auto it = m->base.find(sk);
        return it == m->base.end() ? nullptr : &it->second;
      });
      if (!err.empty()) return false;
    }
    for (auto &D : g.dlcs()) {
      std::string dl = lower(D);
      std::set<std::string> dk;
      for (auto &m : mods) { auto it = m.dlc.find(dl); if (it != m.dlc.end()) for (auto &f : it->second) if (ends_with(f.first, ".units.swp")) dk.insert(f.first); }
      for (auto &key : dk) {
        std::vector<std::pair<const Mod *, const ModFile *>> tf;
        for (auto &m : mods) {
          auto it = m.dlc.find(dl);
          if (it == m.dlc.end()) continue;
          auto f = it->second.find(key);
          if (f != it->second.end()) tf.push_back({&m, &f->second});
        }
        fs::path dest = o.out / "dlc" / u8p(D) / "basis" / u8p(tf[0].second->rel);
        combine_map(key, D, tf, dest, rel_of(dest), [dl](const Mod *m, const std::string &sk) -> const ModFile * {
          auto it = m->dlc.find(dl);
          if (it == m->dlc.end()) return nullptr;
          auto f = it->second.find(sk);
          return f == it->second.end() ? nullptr : &f->second;
        });
        if (!err.empty()) return false;
      }
    }
  }

  // ---- files that aren't merged (textures, models, sounds, …) of a class set to Off or to Add only: the game reads
  // them straight from the mod's folder, so the composite (mounted above the mods) carries what the game would show
  // without that mod: the next mod's copy, else the game's own. A file the game doesn't have is new content and loads
  // as it is (📄5.3m §2). Read in the game's order: a mode's own layers first.
  {
    int hidden = 0;
    uintmax_t hidden_bytes = 0;
    auto hides = [](Mode m) { return m == Mode::Off || adds_only(m); };
    struct Cand { const Mod *mod; const ModFile *file; const Copy *copy; };
    std::set<std::string> base_hidden;   // keys the base layer carries a copy of (a DLC view may need its own, Run in)
    // `view`: the mode ("" base); `force`: the composite's base layer has a file here that this view must not see, so
    // the view's own winner is written even if it isn't hidden
    auto hide = [&](const std::string &key, const std::vector<Cand> &cands, const fs::path &dest, const std::string &label,
                    const std::string &view, bool force) {
      if (cands.empty() || !cands[0].mod) return;
      bool top_hidden = hides(cands[0].mod->mode_in(key, view));
      if (!top_hidden && !force) return;   // the game shows a file in use
      const Cand *w = nullptr;
      for (auto &c : cands)
        if (!c.mod || !hides(c.mod->mode_in(key, view))) { w = &c; break; }
      if (!w) return;   // only hidden mods have it: new content
      if (!top_hidden && w != &cands[0]) return;
      std::string data, e;
      bool ok = w->mod ? read_file(w->file->file, data) : g.read(*w->copy, data, e);
      if (!ok) { notes.push_back(key + ": can't read the copy to show instead (" + e + ")"); return; }
      if (!write_file(dest, data)) { err = "can't write " + p8(dest); return; }
      generated.push_back(rel_of(dest));
      hidden++, hidden_bytes += data.size();
      if (view.empty()) base_hidden.insert(key);
      if (hidden <= 40) {
        if (top_hidden)
          body += key + " -> " + label + ": " + cands[0].mod->folder + "'s copy hidden (" +
                  (cands[0].mod->runs_in(view) ? std::string(mode_name(cands[0].mod->mode_for(key))) : "doesn't run in this mode") +
                  "); shown instead: " + (w->mod ? w->mod->folder + "'s copy" : w->copy->src->label) + "\n";
        else body += key + " -> " + label + ": " + w->mod->folder + "'s copy (it runs in this mode; the base layer hides it)\n";
      }
    };
    std::set<std::string> bkeys;
    for (auto &m : mods) for (auto &f : m.base) if (!mergeable_ext(ext_of(f.first))) bkeys.insert(f.first);
    for (auto &key : bkeys) {
      std::vector<Cand> cands;
      std::vector<Copy> cp = g.copies(key);
      const ModFile *topf = nullptr;
      for (auto &m : mods) {   // top first
        auto it = m.base.find(key);
        if (it == m.base.end()) continue;
        if (!topf) topf = &it->second;
        cands.push_back({&m, &it->second, nullptr});
      }
      if (!cp.empty()) cands.push_back({nullptr, nullptr, &cp.back()});
      fs::path dest = topf->loc ? o.out / "localization" / u8p(o.lang) / u8p("basis_" + o.lang) / u8p(topf->rel) : o.out / "basis" / u8p(topf->rel);
      hide(key, cands, dest, rel_of(dest), "", false);
      if (!err.empty()) return false;
    }
    for (auto &D : g.dlcs()) {
      std::string dl = lower(D);
      std::set<std::string> dk;
      for (auto &m : mods) {
        auto it = m.dlc.find(dl);
        if (it != m.dlc.end()) for (auto &f : it->second) if (!mergeable_ext(ext_of(f.first))) dk.insert(f.first);
        if (m.runs_in("") != m.runs_in(D))   // Run in: this mode's view of the mod's base files differs
          for (auto &f : m.base) if (!mergeable_ext(ext_of(f.first))) dk.insert(f.first);
      }
      for (auto &key : dk) {
        std::vector<Cand> cands;
        auto cp = g.copies(key, D), cpb = g.copies(key);
        const ModFile *topf = nullptr;
        for (auto &m : mods) {
          auto it = m.dlc.find(dl);
          if (it == m.dlc.end()) continue;
          auto f = it->second.find(key);
          if (f == it->second.end()) continue;
          if (!topf) topf = &f->second;
          cands.push_back({&m, &f->second, nullptr});
        }
        if (cp.size() > cpb.size()) cands.push_back({nullptr, nullptr, &cp.back()});   // the DLC's own copy
        else {
          for (auto &m : mods) {
            auto it = m.base.find(key);
            if (it != m.base.end()) cands.push_back({&m, &it->second, nullptr});
          }
          if (!cpb.empty()) cands.push_back({nullptr, nullptr, &cpb.back()});
        }
        if (!topf)   // only in base layers (Run in): the base copies decide the file's place
          for (auto &m : mods) { auto it = m.base.find(key); if (it != m.base.end()) { topf = &it->second; break; } }
        if (!topf) continue;
        bool force = cp.size() <= cpb.size() && base_hidden.count(key);   // the base layer's copy shows here too
        fs::path dest = o.out / "dlc" / u8p(D) / u8p(topf->loc ? "localization/" + o.lang + "/basis_" + o.lang : "basis") / u8p(topf->rel);
        hide(key, cands, dest, rel_of(dest), D, force);
        if (!err.empty()) return false;
      }
    }
    if (hidden > 40) body += "... and " + std::to_string(hidden - 40) + " more\n";
    if (hidden) body += "Files not merged that are hidden (Off or Add only): " + std::to_string(hidden) + " (" + std::to_string(hidden_bytes / 1048576) + " MB)\n\n";
    res.hidden = hidden;
  }

  // the factions check's partner files: where one of the folder's faction files failed, the others aren't kept either
  for (auto &fw : faction_written) {
    if (!faction_failed.count(rel_of(fw.first.parent_path()))) continue;
    std::error_code ec;
    fs::remove(fw.first, ec);
    generated.erase(std::remove(generated.begin(), generated.end(), rel_of(fw.first)), generated.end());
    res.composed--;
    body += fw.second + " -> " + rel_of(fw.first) + ": removed again: another faction file in its folder failed the factions check.\n\n";
  }

  // ---- the reference check (📄5.3m §2): with classes switched off or added only, a squad can name a slot, a slot a
  // default item, a shop a unit that isn't there. Per mode, on what the game will load (the composite's file, else the
  // top mod's, else the game's). Reported, not blocked: the mods themselves ship a few of these (3 Dec).
  {
    std::map<std::string, std::string> gen_lc;   // lower-case relative path -> as written
    for (auto &r : generated) gen_lc[lower(r)] = r;
    auto eff = [&](const std::string &key, const std::string &D, std::string &text) {
      auto from_out = [&](const std::string &prefix) {
        for (const std::string &sub : {std::string("basis/"), "localization/" + o.lang + "/basis_" + o.lang + "/"}) {
          auto it = gen_lc.find(lower(prefix + sub + key));
          if (it != gen_lc.end() && read_file(o.out / u8p(it->second), text)) return true;
        }
        return false;
      };
      auto top_mod = [&](bool dlc_layer) {
        for (auto &m : mods) {   // top first
          const std::map<std::string, ModFile> *layer = &m.base;
          if (dlc_layer) { auto it = m.dlc.find(lower(D)); if (it == m.dlc.end()) continue; layer = &it->second; }
          auto f = layer->find(key);
          if (f != layer->end() && m.mode_for(key) != Mode::Off) return read_file(f->second.file, text);
        }
        return false;
      };
      std::string e;
      if (!D.empty()) {
        if (from_out("dlc/" + D + "/") || top_mod(true)) return true;
        auto cp = g.copies(key, D), cpb = g.copies(key);
        if (cp.size() > cpb.size()) return g.read(cp.back(), text, e);
      }
      if (from_out("") || top_mod(false)) return true;
      auto cp = g.copies(key);
      return !cp.empty() && g.read(cp.back(), text, e);
    };
    using Rows = std::map<std::string, std::map<std::string, std::string>>;
    auto table = [&](const std::string &key, const std::string &D, Rows &rows) {
      std::string t, e;
      XBook b;
      if (!eff(key, D, t) || !b.parse(t, e) || b.sheets.empty()) return false;
      for (auto &sh : b.sheets)
        for (size_t j = 1; j < sh.rows.size(); j++) {
          const std::string &k = sh.rows[j].key;
          if (k.empty() || k[0] == '#' || sh.rows[j].deleted) continue;
          auto &r = rows[k];
          for (auto &kv : sh.colname) r[kv.second] = sh.rows[j].value(kv.first);
        }
      return true;
    };
    auto words = [](const std::string &v) {
      std::vector<std::string> out;
      std::string cur;
      for (char c : v + ",") {
        if (c == ',' || c == ' ' || c == '\t' || c == '\n' || c == '\r') { if (!cur.empty()) out.push_back(trim(cur.substr(0, cur.find(':')))), cur.clear(); }
        else cur += c;
      }
      return out;
    };
    const std::string SP = "scripts/species/";
    std::vector<std::string> views = {""};
    for (auto &D : g.dlcs()) views.push_back(D);
    std::string refs;
    for (auto &D : views) {
      bool touched = false;   // only modes the mods reach
      for (auto &m : mods) if (D.empty() ? !m.base.empty() : m.dlc.count(lower(D))) touched = true;
      if (!touched) continue;
      Rows squads, slots, items, shops;
      if (!table(SP + "squads.xml", D, squads) || !table(SP + "weapon_slots.xml", D, slots) || !table(SP + "inventory_items.xml", D, items)) continue;
      int miss_slot = 0, miss_item = 0, misfit = 0, miss_shop = 0;
      std::vector<std::string> ex;
      for (auto &sq : squads)
        for (const char *col : {"weapon_slots_standard", "weapon_slots_special"})
          for (auto &sl : words(sq.second[col])) {
            auto s = slots.find(sl);
            if (s == slots.end()) { if (miss_slot++ < 3) ex.push_back("squad " + sq.first + ": slot " + sl + " missing"); continue; }
            std::string di = trim(s->second["squad_default_item"]);
            if (di.empty()) continue;
            auto it = items.find(di);
            if (it == items.end()) { if (miss_item++ < 3) ex.push_back("slot " + sl + ": default item " + di + " missing"); continue; }
            auto types = words(it->second["slot_type"]);
            if (std::find(types.begin(), types.end(), trim(s->second["slot_type"])) == types.end()) misfit++;
          }
      if (table(SP + "shop_presets.xml", D, shops)) {
        std::map<std::string, Rows> kinds;
        kinds["squads"] = squads, kinds["inventory_items"] = items;
        for (const char *t : {"tanks", "cars", "helicopters"}) table(SP + t + ".xml", D, kinds[t]);
        // a list entry can be "a;b;c" (a pick from these), "car@preset" (with a loadout) and any case (vanilla has all three)
        std::map<std::string, std::set<std::string>> have;
        for (auto &kv : kinds) for (auto &r : kv.second) have[kv.first].insert(lower(r.first));
        for (auto &sh : shops)
          for (auto &kv : kinds)
            for (auto &w : words(sh.second[kv.first]))
              for (size_t a = 0; a <= w.size();) {
                size_t b = w.find(';', a);
                std::string n = w.substr(a, b == std::string::npos ? std::string::npos : b - a);
                a = b == std::string::npos ? w.size() + 1 : b + 1;
                n = trim(n.substr(0, n.find('@')));
                if (n.empty() || kv.second.empty() || have[kv.first].count(lower(n))) continue;
                { if (miss_shop++ < 3) ex.push_back("shop " + sh.first + ": " + kv.first + " " + n + " missing"); }
              }
      }
      refs += "  " + (D.empty() ? std::string("main game") : D) + ": " + std::to_string(miss_slot) + " missing slots, " + std::to_string(miss_item) +
              " missing default items, " + std::to_string(miss_shop) + " shop entries for missing content; " + std::to_string(misfit) +
              " default items that don't list their slot's type (the mods ship some; the game seems to accept them)\n";
      for (auto &x : ex) refs += "    " + x + "\n";
      res.missing_refs += miss_slot + miss_item + miss_shop;

      // links between the vehicle and weapon tables (📄6a 6 Dec: a Replace mod's table from before a game patch drops
      // the patch's rows that other tables name). A name counts as missing when the table the game loads lacks it but
      // some copy of that table, the game's or an enabled mod's, has it: so words in a cell that aren't names never count.
      struct Link { const char *target; std::vector<std::pair<const char *, std::vector<const char *>>> from; };
      static const std::vector<Link> LINKS = {
        {"modules", {{"cars", {"modules"}}, {"tanks", {"modules"}}, {"helicopters", {"modules"}}, {"airplanes", {"modules"}},
                     {"car_armor_upgrades", {"modules"}}, {"car_engine_upgrades", {"modules"}}, {"car_gun_upgrades", {"modules"}},
                     {"tank_armor_upgrades", {"modules"}}, {"tank_gun_upgrades", {"modules"}}}},
        {"joints", {{"gun_mounts", {"joints"}}}},
        {"guns", {{"gun_mounts", {"gun"}}}},
        {"gun_mounts", {{"cars", {"gun_mounts"}}, {"tanks", {"gun_mounts"}}, {"helicopters", {"gun_mounts"}}, {"airplanes", {"gun_mounts"}},
                        {"car_gun_upgrades", {"gun_mounts"}}, {"tank_gun_upgrades", {"gun_mounts"}}, {"heli_gun_upgrades", {"gun_mounts"}},
                        {"squads", {"gun_mounts_standard", "gun_mounts_special"}}, {"squad_upgrades", {"gun_mounts_standard", "gun_mounts_special"}},
                        {"inventory_items", {"squad_gunmount"}}}},
        {"ammunition", {{"guns", {"ammunition", "ammunition_upgraded"}}, {"cars", {"ammunition"}}, {"tanks", {"ammunition"}},
                        {"helicopters", {"ammunition"}}, {"airplanes", {"ammunition"}}, {"car_gun_upgrades", {"ammunition"}},
                        {"tank_gun_upgrades", {"ammunition"}}, {"heli_gun_upgrades", {"ammunition"}}, {"squads", {"ammunition"}},
                        {"squad_upgrades", {"ammunition"}}}},
        {"armor_types", {{"modules", {"left_armor_layers", "right_armor_layers", "top_armor_layers", "bottom_armor_layers",
                                      "forward_armor_layers", "backward_armor_layers"}}}},
      };
      std::map<std::string, Rows> loaded;   // this view's tables, as the game loads them
      auto get = [&](const std::string &name) -> Rows * {
        auto it = loaded.find(name);
        if (it == loaded.end()) { Rows r; if (!table(SP + name + ".xml", D, r)) r.clear(); it = loaded.emplace(name, std::move(r)).first; }
        return it->second.empty() ? nullptr : &it->second;
      };
      auto known = [&](const std::string &name) {   // every row name any copy of the table has: the game's, the enabled mods'
        std::set<std::string> k;
        auto add = [&](const std::string &text) {
          XBook b;
          std::string e;
          if (!b.parse(text, e)) return;
          for (auto &sh : b.sheets)
            for (size_t j = 1; j < sh.rows.size(); j++) if (!sh.rows[j].key.empty()) k.insert(sh.rows[j].key);
        };
        std::string key = SP + name + ".xml", t, e;
        for (auto &c : g.copies(key)) if (g.read(c, t, e)) add(t);
        if (!D.empty()) for (auto &c : g.copies(key, D)) if (g.read(c, t, e)) add(t);
        for (auto &m : mods) {
          if (m.mode_for(key) == Mode::Off) continue;
          auto f = m.base.find(key);
          if (f != m.base.end() && read_file(f->second.file, t)) add(t);
          if (!D.empty()) {
            auto dl = m.dlc.find(lower(D));
            if (dl != m.dlc.end()) { auto f2 = dl->second.find(key); if (f2 != dl->second.end() && read_file(f2->second.file, t)) add(t); }
          }
        }
        return k;
      };
      std::string link_line;
      std::vector<std::string> link_ex;
      int miss_link = 0;
      for (auto &L : LINKS) {
        Rows *tg = get(L.target);
        if (!tg) continue;
        std::set<std::string> kn;
        bool kn_done = false;
        std::set<std::string> missing;
        for (auto &fr : L.from) {
          Rows *src = get(fr.first);
          if (!src) continue;
          for (auto &row : *src)
            for (auto &cv : row.second) {
              bool want = false;
              for (const char *col : fr.second) if (trim(cv.first) == col) want = true;
              if (!want) continue;
              const std::string &v = cv.second;
              for (size_t a = 0; a < v.size();) {
                if (!(isalnum((unsigned char)v[a]) || v[a] == '_')) { a++; continue; }
                size_t b = a;
                while (b < v.size() && (isalnum((unsigned char)v[b]) || v[b] == '_')) b++;
                std::string w = v.substr(a, b - a);
                a = b;
                if (tg->count(w)) continue;
                if (!kn_done) kn = known(L.target), kn_done = true;
                if (!kn.count(w) || missing.count(w)) continue;
                missing.insert(w);
                if (missing.size() <= 3) link_ex.push_back(std::string(fr.first) + " " + row.first + ": " + L.target + " " + w + " missing");
              }
            }
        }
        if (!missing.empty()) link_line += (link_line.empty() ? "" : ", ") + std::to_string(missing.size()) + " " + L.target;
        miss_link += (int)missing.size();
      }
      refs += "    links between vehicle and weapon tables: " + (link_line.empty() ? std::string("none missing") : link_line + " named but missing") + "\n";
      for (auto &x : link_ex) refs += "      " + x + "\n";
      res.missing_refs += miss_link;
    }
    if (!refs.empty()) body += "Reference check (what the game will load):\n" + refs + "\n";
  }

  // ---- the core's edits (base mode: what the game loads from basis\ for this path)
  if (!o.edits.empty()) body += "Edits by the core:\n";
  for (auto &e : o.edits) {
    std::string key = norm_path(e.rel), text, from, note;
    fs::path dest = o.out / "basis" / u8p(e.rel);
    if (read_file(dest, text)) from = "the merge's result";
    else {
      for (auto *m : bottom_up) {   // the top mod with the file wins (last in bottom_up)
        auto it = m->base.find(key);
        if (it != m->base.end() && !it->second.loc) { from = m->folder; read_file(it->second.file, text); }
      }
      if (from.empty()) {
        auto cp = g.copies(key);
        std::string e2;
        if (!cp.empty() && g.read(cp.back(), text, e2)) from = cp.back().src->label;
      }
    }
    if (from.empty()) { body += "  " + e.rel + ": not found in the game: not edited\n"; continue; }
    if (!e.fn(text, note)) { body += "  " + e.rel + " (from " + from + "): not edited: " + note + "\n"; continue; }
    if (!write_file(dest, text)) { err = "can't write " + p8(dest); return false; }
    if (std::find(generated.begin(), generated.end(), rel_of(dest)) == generated.end()) generated.push_back(rel_of(dest));
    res.edited++;
    body += "  " + e.rel + " (from " + from + "): " + e.id + (note.empty() ? "" : "; " + note) + "\n";
  }
  if (!o.edits.empty()) body += "\n";

  rep += "Composed " + std::to_string(res.composed) + " file" + (res.composed == 1 ? "" : "s") + "; " + std::to_string(res.conflicts) + " conflict" +
         (res.conflicts == 1 ? "" : "s") + "; " + std::to_string(res.fallbacks) + " fallback" + (res.fallbacks == 1 ? "" : "s") + "; " +
         std::to_string(unchanged) + " left to the game (the merge gave what the game loads anyway).\n\n" + body;
  if (n_skipped) rep += "Not merged (no merge for this format; the game uses the top mod's copy):\n" + skipped + "\n";
  for (auto &n : notes) if (rep.find(n) == std::string::npos) rep += "note: " + n + "\n";

  // ---- the composite's own files
  std::string mj = "{\n    \"name\": \"TDFD Extended Mod Manager: merged files\",\n    \"description\": "
                   "\"Made by the TDFD Extended Mod Manager from your enabled mods: their tables, scripts and text merged. "
                   "The manager keeps it at the top of the list and rebuilds it when your mods change.\",\n"
                   "    \"icon\": \"basis/mod_icon.dds\",\n    \"tdfmm\": { \"composite\": true }\n}\n";
  manifest_for(o, mods, res.manifest);
  res.report = rep;
  if (o.in_mod_folder) {   // the mod keeps its own mod.json and icon; the list of what to remove next time
    std::string g;
    for (auto &r : generated) g += r + "\n";
    if (!write_file(o.out / "tdfmm_generated.txt", g)) { err = "can't write into " + p8(o.out); return false; }
  } else {
    write_file(o.out / "basis" / "mod_icon.dds", make_icon());
    if (!write_file(o.out / "mod.json", mj) || !write_file(o.out / "tdfmm_composite.txt", "This folder is generated by the TDFD Extended Mod Manager. Edits are overwritten.\n")) {
      err = "can't write into " + p8(o.out);
      return false;
    }
  }
  if (!write_file(o.out / "tdfmm_merge_report.txt", rep) || !write_file(o.out / "tdfmm_manifest.txt", res.manifest)) {
    err = "can't write into " + p8(o.out);
    return false;
  }
  return true;
}

const char *STATUS_MARK = "\n\nStatus: ";
bool set_description_status(const fs::path &mod_json, const std::string &status, std::string &err) {
  std::string t;
  Json j;
  if (!read_file(mod_json, t)) { err = "can't read " + p8(mod_json); return false; }
  if (!json_parse(t, j, err) || j.type != Json::Obj) { err = "mod.json: " + (err.empty() ? std::string("not an object") : err); return false; }
  bool found = false;
  for (auto &kv : j.o)
    if (kv.first == "description" && kv.second.type == Json::Str) {
      std::string base = kv.second.s.substr(0, kv.second.s.find(STATUS_MARK));
      kv.second.s = base + STATUS_MARK + status;
      found = true;
    }
  if (!found) {
    Json d; d.type = Json::Str, d.s = std::string(STATUS_MARK + 2) + status;
    j.o.emplace_back("description", d);
  }
  std::string text = json_write(j, 0) + "\n";
  if (text == t) return true;
  if (!write_file(mod_json, text)) { err = "can't write " + p8(mod_json); return false; }
  return true;
}
static std::string count_of(int k, const char *one, const char *many) { return std::to_string(k) + " " + (k == 1 ? one : many); }
std::string merged_summary(const BuildResult &r, int max) {
  std::string o;
  int k = 0, n = 0;
  for (auto &f : r.files) {
    if (!f.written) continue;
    if (k++ < max) o += (o.empty() ? "" : ", ") + f.name + (f.mods_changed ? " (" + count_of(f.mods_changed, "mod", "mods") + ")" : "");
    else n++;
  }
  if (n) o += ", and " + std::to_string(n) + " more";
  return o;
}
std::string conflict_summary(const BuildResult &r, int max) {
  std::string o;
  int k = 0, n = 0;
  for (auto &f : r.files) {
    if (!f.conflicts) continue;
    if (k++ < max) o += (o.empty() ? "" : ", ") + f.name;
    else n++;
  }
  if (n) o += ", and " + std::to_string(n) + " more";
  return o;
}
std::string build_status(const BuildResult &r, const std::string &report_path) {
  std::string s;
  if (r.composed == 0) s = "nothing needed merging among your " + count_of(r.mods, "enabled mod", "enabled mods") + ".";
  else s = "merged " + merged_summary(r, 4) + ", out of your " + count_of(r.mods, "enabled mod", "enabled mods") + ".";
  if (r.conflicts)
    s += " " + count_of(r.conflicts, "conflict", "conflicts") + " (" + conflict_summary(r, 3) +
         "): where two mods change the same value, the one higher in the list wins.";
  int fw = (int)r.warnings.size();
  if (r.fallbacks > fw) s += " " + count_of(r.fallbacks - fw, "file", "files") + " couldn't be read and " + (r.fallbacks - fw == 1 ? "was" : "were") + " used whole.";
  if (fw) s += " Factions: the merged faction tables would be more than the game can load (it allows 20 factions), so the top mod's faction files are used whole (see the report).";
  return s + " Report: " + report_path + ".";
}

// a failed build leaves no half result (📄5.3k): what it wrote is removed, with the manifest, so the game falls back
// to its own rule (the top mod's copy wins) and the next start tries again
bool build_composite(const Options &o, BuildResult &res, std::string &err) {
  std::vector<std::string> generated;
  if (build_impl(o, res, err, generated)) return true;
  std::error_code ec;
  if (o.in_mod_folder) {
    for (auto &r : generated) {
      fs::path p = o.out / u8p(r);
      fs::remove(p, ec);
      for (fs::path d = p.parent_path(); d != o.out && d.has_parent_path() && fs::is_empty(d, ec); d = d.parent_path()) fs::remove(d, ec);
    }
    write_file(o.out / "tdfmm_generated.txt", "");
  } else {
    for (const char *sub : {"basis", "localization", "dlc"}) fs::remove_all(o.out / sub, ec);
  }
  fs::remove(o.out / "tdfmm_manifest.txt", ec);
  res.composed = 0;
  return false;
}

}  // namespace tdfmm
