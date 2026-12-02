// dry_core.cpp - the core's rebuild with the drop-downs' layout edits, outside the game (📄5.3j dry run):
//   dry_core <game> <user> <workshop> <out>   (as the core: mods.json and tdfmm.json from <user>\mods)
#include <cstdio>
#include "../../engine/src/engine.hpp"
#include "../ui_layouts.hpp"
using namespace tdfmm;
int main(int argc, char **argv) {
  if (argc < 5) { fprintf(stderr, "dry_core <game> <user> <workshop> <out>\n"); return 2; }
  Options o;
  o.game = argv[1], o.user = argv[2], o.workshop = argv[3], o.out = argv[4];
  o.mods_json = o.user / "mods" / "mods.json";
  o.lang = game_language(o.user);
  o.edits.push_back({"scripts/ui/ModsManager/ModsManagerWindow.txt", "load-type drop-down 2", edit_mods_manager_window});
  BuildResult r;
  std::string err;
  if (!build_composite(o, r, err)) { fprintf(stderr, "failed: %s\n", err.c_str()); return 1; }
  printf("%d composed, %d conflicts\n", r.composed, r.conflicts);
  size_t a = r.report.find("Edits by the core:");
  printf("%s", a == std::string::npos ? "no edits section\n" : r.report.substr(a, r.report.find("\n\n", a) - a + 1).c_str());
  return 0;
}
