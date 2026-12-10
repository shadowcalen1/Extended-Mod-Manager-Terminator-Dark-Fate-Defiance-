// cli.cpp - tdfmm_merge: the merge engine's command-line harness (📄5.3f)
#include <cstdio>
#include <cstring>
#include <set>
#include "engine.hpp"
#include "slotmap.hpp"
#include "swt.hpp"
#include "table.hpp"

using namespace tdfmm;

static const char *USAGE =
    "tdfmm_merge (TDFD Extended Mod Manager, merge engine %s)\n"
    "  build     --game <dir> --user <dir> [--out <dir>] [--lang en] [--workshop <dir>] [--mods-json <file>] [--in-mod-folder]\n"
    "            [--default-mode merge|append|replace]   (default replace)\n"
    "            [--no-class-rules]   (every class takes every load type: for testing the merges themselves)\n"
    "  manifest  (same options): print what a build would be made from\n"
    "  extract   --game <dir> [--lang en] [--dlc <D>] <path> <out file>   the winning vanilla copy\n"
    "  versions  --game <dir> [--lang en] [--dlc <D>] <path>              every vanilla copy, oldest first\n"
    "  suggest-slots --game <dir> [--lang en] <mod folder> [--write]      a suggested slot-type map (📄5.3n); --write adds it\n"
    "  roundtrip --game <dir> [--lang en]                                 parse and write back every vanilla table and script\n"
    "  roundtrip-file <file>                                              the same for one file\n"
    "  ensure-first <mods.json> [<folder> <retire>]       put the composite first and enabled (what the core does at each mount)\n"
    "  language <user data dir>       the game's language, as the core reads it\n";

struct Args {
  Options o;
  std::string dlc;
  bool write = false;
  std::vector<std::string> pos;
};

static bool parse_args(int argc, char **argv, Args &a) {
  for (int i = 2; i < argc; i++) {
    std::string k = argv[i];
    auto val = [&](std::string &dst) {
      if (i + 1 >= argc) return false;
      dst = argv[++i];
      return true;
    };
    std::string v;
    if (k == "--game") { if (!val(v)) return false; a.o.game = u8p(v); }
    else if (k == "--user") { if (!val(v)) return false; a.o.user = u8p(v); }
    else if (k == "--out") { if (!val(v)) return false; a.o.out = u8p(v); }
    else if (k == "--workshop") { if (!val(v)) return false; a.o.workshop = u8p(v); }
    else if (k == "--mods-json") { if (!val(v)) return false; a.o.mods_json = u8p(v); }
    else if (k == "--in-mod-folder") a.o.in_mod_folder = true;
    else if (k == "--default-mode") { if (!val(v) || !parse_mode(v, a.o.default_mode)) return false; }
    else if (k == "--no-class-rules") a.o.class_rules = false;
    else if (k == "--write") a.write = true;
    else if (k == "--lang") { if (!val(a.o.lang)) return false; }
    else if (k == "--dlc") { if (!val(a.dlc)) return false; }
    else a.pos.push_back(k);
  }
  if (a.o.workshop.empty() && !a.o.game.empty()) a.o.workshop = workshop_dir(a.o.game);
  if (a.o.mods_json.empty() && !a.o.user.empty()) a.o.mods_json = a.o.user / "mods" / "mods.json";
  if (a.o.out.empty() && !a.o.game.empty()) a.o.out = a.o.game / "mods" / MERGED_FOLDER;
  return true;
}

static int roundtrip_text(const std::string &label, const std::string &key, const std::string &t, int &n, int &bad) {
  std::string e;
  if (ext_of(key) == "xml" && is_table(t)) {
    XBook b;
    n++;
    if (!b.parse(t, e)) { printf("  PARSE  %s: %s\n", label.c_str(), e.c_str()), bad++; return 1; }
    if (b.write() != t) { printf("  DIFF   %s\n", label.c_str()), bad++; return 1; }
    dirty_all(b);
    if (b.write() != t) { printf("  DIFF (rows rebuilt) %s\n", label.c_str()), bad++; return 1; }
  } else if (is_swt(key, t)) {
    SDoc d;
    n++;
    if (!d.parse(t, e)) { printf("  PARSE  %s: %s\n", label.c_str(), e.c_str()), bad++; return 1; }
    if (d.write() != t) { printf("  DIFF   %s\n", label.c_str()), bad++; return 1; }
  }
  return 0;
}

int main(int argc, char **argv) {
  if (argc < 2) { printf(USAGE, ENGINE_VERSION); return 2; }
  std::string cmd = argv[1];
  Args a;
  if (!parse_args(argc, argv, a)) { printf(USAGE, ENGINE_VERSION); return 2; }
  std::string err;
  if (cmd == "build" || cmd == "manifest") {
    if (a.o.game.empty() || a.o.user.empty()) { printf(USAGE, ENGINE_VERSION); return 2; }
    if (cmd == "manifest") {
      std::string m;
      if (!build_manifest(a.o, m, err)) { fprintf(stderr, "error: %s\n", err.c_str()); return 1; }
      fwrite(m.data(), 1, m.size(), stdout);
      return 0;
    }
    BuildResult r;
    if (!build_composite(a.o, r, err)) { fprintf(stderr, "error: %s\n", err.c_str()); return 1; }
    printf("composite: %s\ncomposed %d files, %d conflicts, %d fallbacks (report: tdfmm_merge_report.txt)\n", p8(a.o.out).c_str(), r.composed, r.conflicts, r.fallbacks);
    printf("status: %s\n", build_status(r, "tdfmm_merge_report.txt").c_str());
    return 0;
  }
  if (cmd == "ensure-first" && (a.pos.size() == 1 || a.pos.size() == 3)) {   // <mods.json> [<folder> <retire>]
    bool ch;
    bool ok = a.pos.size() == 1 ? ensure_merged_first(u8p(a.pos[0]), ch, err) : ensure_first(u8p(a.pos[0]), a.pos[1], a.pos[2], ch, err);
    if (!ok) { fprintf(stderr, "error: %s\n", err.c_str()); return 1; }
    printf("%s\n", ch ? "rewritten" : "already first");
    return 0;
  }
  if (cmd == "status" && a.pos.size() == 2) {   // <mod.json> <text>: the description's status part (📄5.3k)
    if (!set_description_status(u8p(a.pos[0]), a.pos[1], err)) { fprintf(stderr, "error: %s\n", err.c_str()); return 1; }
    return 0;
  }
  if (cmd == "language" && a.pos.size() == 1) { printf("%s\n", game_language(u8p(a.pos[0])).c_str()); return 0; }
  if (cmd == "roundtrip-file" && a.pos.size() == 1) {
    std::string t;
    if (!read_file(u8p(a.pos[0]), t)) { fprintf(stderr, "can't read\n"); return 1; }
    int n = 0, bad = 0;
    roundtrip_text(a.pos[0], norm_path(a.pos[0]), t, n, bad);
    printf("%d checked, %d failed\n", n, bad);
    return bad ? 1 : 0;
  }
  Game g;
  if (a.o.game.empty() || !g.open(a.o.game, a.o.lang, err)) { fprintf(stderr, "error: %s\n", err.empty() ? "--game missing" : err.c_str()); return 1; }
  if ((cmd == "extract" && a.pos.size() == 2) || (cmd == "versions" && a.pos.size() == 1)) {
    auto cp = g.copies(norm_path(a.pos[0]), a.dlc);
    if (cp.empty()) { fprintf(stderr, "not in the game's files: %s\n", a.pos[0].c_str()); return 1; }
    if (cmd == "versions") {   // with --out <dir>, each version is also written there as <n>.<ext>, oldest first
      int n = 0;
      for (auto &c : cp) {
        std::string t;
        g.read(c, t, err);
        printf("%-45s %9zu bytes\n", c.src->label.c_str(), t.size());
        if (!a.o.out.empty()) write_file(a.o.out / u8p(std::to_string(n++) + "." + ext_of(a.pos[0])), t);
      }
      return 0;
    }
    std::string t;
    if (!g.read(cp.back(), t, err) || !write_file(u8p(a.pos[1]), t)) { fprintf(stderr, "error: %s\n", err.c_str()); return 1; }
    printf("%s (from %s)\n", a.pos[1].c_str(), cp.back().src->label.c_str());
    return 0;
  }
  if (cmd == "keys") {   // every path in a mode's game sources (research aid)
    for (auto &k : g.all_keys(a.dlc)) printf("%s\n", k.c_str());
    return 0;
  }
  if (cmd == "suggest-slots" && a.pos.size() == 1) {   // 📄5.3n: print the suggested slot-type map; with --write, add it
    std::vector<SlotSuggestion> s, added;
    if (!suggest_slot_map(g, u8p(a.pos[0]), s, err)) { fprintf(stderr, "error: %s\n", err.c_str()); return 1; }
    for (auto &x : s) {
      printf("%s = %s   (%d of %d pairings", x.from.c_str(), x.to.c_str(), x.items, x.of);
      for (auto &e : x.examples) printf("; %s", e.c_str());
      printf(")\n");
    }
    if (a.write) {
      if (!add_slot_suggestions(u8p(a.pos[0]), s, added, err)) { fprintf(stderr, "error: %s\n", err.c_str()); return 1; }
      printf("%zu lines added to %s/%s\n", added.size(), EMM_DIR, SLOT_MAP_FILE);
    }
    return 0;
  }
  if (cmd == "roundtrip") {
    // every copy of every table and script, in every source
    int n = 0, bad = 0;
    std::vector<std::string> dl = {""};
    for (auto &d : g.dlcs()) dl.push_back(d);
    std::set<std::pair<const Source *, std::string>> done;
    for (auto &d : dl) {
      for (auto &key : g.all_keys(d)) {
        std::string e = ext_of(key);
        if (e != "xml" && e != "swt") continue;
        for (auto &c : g.copies(key, d)) {
          if (!done.insert({c.src, key}).second) continue;
          std::string t;
          if (!g.read(c, t, err)) { printf("  READ   %s:%s: %s\n", c.src->label.c_str(), key.c_str(), err.c_str()); bad++; continue; }
          roundtrip_text(c.src->label + ":" + key, key, t, n, bad);
        }
      }
    }
    printf("%d tables and scripts checked, %d failed\n", n, bad);
    return bad ? 1 : 0;
  }
  printf(USAGE, ENGINE_VERSION);
  return 2;
}
