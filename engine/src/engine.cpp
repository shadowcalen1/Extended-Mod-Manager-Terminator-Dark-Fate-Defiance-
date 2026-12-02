#include "engine.hpp"
#include <algorithm>
#include <chrono>
#include <ctime>
#include <set>
#include "swt.hpp"
#include "table.hpp"
#include "text.hpp"
#include "xml.hpp"
#include <cstdio>

namespace tdfmm {

const char *ENGINE_VERSION = "0.2.3";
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
};

// one composed result, folded from vanilla over the contributions (bottom of the list first)
struct Folder {
  Kind kind = K_NONE;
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
    for (auto &c : cs) {
      std::string text;
      if (!read_file(c.file->file, text)) { lines.push_back("  " + c.mod->folder + ": can't read " + p8(c.file->file) + " (skipped)"); continue; }
      if (notice) text = drop_notice(text);
      std::string who = c.mod->folder + (c.layer.empty() ? "" : " (" + c.layer + ")");
      Mode mode = have ? c.mode : Mode::Replace;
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
        st = merge_table(rb, mb, hbp, mode, who, lines);
      } else {
        SDoc md;
        if (!md.parse(text, e)) { raw = text, structured = false, fallbacks++, changers++; lines.push_back("  " + who + ": doesn't parse (" + e + "): used as a whole file"); continue; }
        st = merge_swt(rs, md, hsp, mode, who, lines);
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
  m += std::string("default ") + mode_name(o.default_mode) + "\n";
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
  for (auto &m : mods) m.default_mode = o.default_mode;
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
  for (auto &m : mods) m.default_mode = o.default_mode;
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
  // `game_pick`: what the game loads for this path without the composite; an identical result isn't written
  auto emit = [&](const std::string &key, const fs::path &dest, const std::string &label, Folder &f, const std::vector<std::string> &hist,
                  const std::vector<Contrib> &cs, const std::string &vanilla_from, const std::string &game_pick) {
    std::string out;
    if (!f.run(key, hist, cs, out)) return;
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
    note_file(true);
    res.composed++, res.conflicts += f.conflicts, res.fallbacks += f.fallbacks;
    body += key + " -> " + label + "\n";
    body += "  vanilla: " + (vanilla_from.empty() ? std::string("none") : vanilla_from + " (" + std::to_string(hist.size()) + " version" + (hist.size() == 1 ? "" : "s") + ")") + "\n";
    for (auto &l : f.lines) body += l + "\n";
    body += "\n";
  };

  // ---- base mode: every path a mod has in basis\ or localization\<lang>\basis_<lang>\ (📄5.3f)
  std::set<std::string> keys;
  for (auto &m : mods)
    for (auto &f : m.base) keys.insert(f.first);
  std::map<std::string, Kind> kinds;
  for (auto &key : keys) {
    std::vector<Contrib> cs;
    bool loc = false, any_merge = false;
    const ModFile *top = nullptr;
    for (auto *m : bottom_up) {
      auto it = m->base.find(key);
      if (it == m->base.end()) continue;
      Contrib c{m, &it->second, m->mode_for(key), ""};
      if (c.mode != Mode::Replace) any_merge = true;
      loc |= it->second.loc;
      top = &it->second;
      cs.push_back(c);
    }
    auto cp = g.copies(key);
    bool notice = key == NOTICE_FILE;
    if (!notice && !(any_merge && (!cp.empty() || cs.size() >= 2))) continue;
    std::vector<std::string> hist;
    read_hist(cp, hist);
    std::string sample;
    if (!hist.empty()) sample = hist.back();
    else read_file(top->file, sample);
    Kind k = classify(key, sample);
    if (k == K_NONE) {
      if (cs.size() >= 2) { n_skipped++; skipped += "  " + key + " (" + std::to_string(cs.size()) + " mods; the top one's copy is used)\n"; }
      continue;
    }
    kinds[key] = k;
    if (!cp.empty() && cp.back().src->loc) loc = true;
    fs::path dest = loc ? o.out / "localization" / u8p(o.lang) / u8p("basis_" + o.lang) / u8p(top->rel) : o.out / "basis" / u8p(top->rel);
    std::string label = loc ? "localization/" + o.lang + "/basis_" + o.lang + "/" + top->rel : "basis/" + top->rel;
    Folder f;
    f.kind = k;
    std::string pick;
    top_text(cs, "", pick);  // base mode: the top mod's copy wins
    emit(key, dest, label, f, hist, cs, cp.empty() ? "" : cp.back().src->label, pick);
    if (!err.empty()) return false;
  }

  // ---- DLC modes: the mods' dlc\<D> layers, merged within that DLC only (user, 2 Dec). As in the game: where the DLC
  // has its own copy of a path, it hides every base layer (vanilla and mods), so only the mods' dlc layers merge onto
  // it; where it has none, the base copy and the mods' base layers are visible in that mode too, so they take part.
  // (Until 0.2.1 a mod's base-layer change was also re-applied onto the DLC's own copy, "apply across modes": that put
  // the main campaign's global_map.swt triggers into Uprising's map script and broke it, first tester, 2 Dec.)
  for (auto &D : g.dlcs()) {
    std::string dl = lower(D);
    std::set<std::string> dkeys;
    for (auto &m : mods) {
      auto it = m.dlc.find(dl);
      if (it != m.dlc.end())
        for (auto &f : it->second) dkeys.insert(f.first);
    }
    for (auto &key : dkeys) {
      auto cp = g.copies(key, D), cpb = g.copies(key);
      bool dlc_has = cp.size() > cpb.size();
      // the mods' base layers only where the DLC has no copy of its own (they are what the game shows there), then
      // their dlc layers
      std::vector<Contrib> cs;
      bool any_merge = false, any_dlc = false;
      const ModFile *top = nullptr;
      for (auto *m : bottom_up) {
        if (dlc_has) break;
        auto it = m->base.find(key);
        if (it == m->base.end()) continue;
        cs.push_back({m, &it->second, m->mode_for(key), ""});
        any_merge |= cs.back().mode != Mode::Replace;
        top = &it->second;
      }
      for (auto *m : bottom_up) {
        auto it = m->dlc.find(dl);
        if (it == m->dlc.end()) continue;
        auto f = it->second.find(key);
        if (f == it->second.end()) continue;
        cs.push_back({m, &f->second, m->mode_for(key), "dlc/" + D});
        any_merge |= cs.back().mode != Mode::Replace;
        any_dlc = true;
        top = &f->second;
      }
      if (!any_dlc || !any_merge || (cp.empty() && cs.size() < 2)) continue;
      bool dloc = !cp.empty() && cp.back().src->loc;
      for (auto &c : cs) dloc |= c.file->loc;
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
      f.kind = k;
      std::string pick;  // DLC mode: the top mod's dlc layer, else the DLC's own copy, else the top mod's base copy
      if (!top_text(cs, "dlc/" + D, pick)) {
        if (dlc_has && !hist.empty()) pick = hist.back();
        else top_text(cs, "", pick);
      }
      emit(key, dest, "dlc/" + D + "/" + dsub + "/" + top->rel, f, hist, cs, cp.empty() ? "" : cp.back().src->label, pick);
      if (!err.empty()) return false;
    }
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
  if (r.fallbacks) s += " " + count_of(r.fallbacks, "file", "files") + " couldn't be read and " + (r.fallbacks == 1 ? "was" : "were") + " used whole.";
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
