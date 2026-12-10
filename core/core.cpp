// core.cpp - tdfmm_core.dll, the TDFD Extended Mod Manager's core (📄5.3g): the manager mod's plugin.
// Before every mount it rebuilds the merged files when their inputs changed, with the merge engine (📄5.3f), and
// keeps its own mod first in mods.json. Since 0.2.0 the merged files live in the manager's own folder, and it runs the
// load-type drop-down in the game's MODS menu (ui.c) and, while that is on, writes its layout with the merged files
// (ui_layouts.cpp) (📄5.3j).
#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <exception>
#include "../engine/src/engine.hpp"
#include "ui_layouts.hpp"
extern "C" {
#include "../loader/tdfmm.h"
int ui_start(const tdfmm_host *host);  // ui.c
int ui_settings_register(const tdfmm_settings_page *p);
int ui_settings_listen(void *button);
int ui_settings_on(void);
}

using namespace tdfmm;

static const char *CORE_VERSION = "0.3.1-dev6";
static bool g_ui;  // the drop-downs are on (ui_start): their layouts go into the composite
static const tdfmm_host *H;

static void logf(const char *fmt, ...) {
  char b[1024];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(b, sizeof b, fmt, ap);
  va_end(ap);
  if (H && H->log) H->log(H, b);
}

static void on_mount(void *) {
  try {
    auto t0 = std::chrono::steady_clock::now();
    Options o;
    o.game = fs::path(std::wstring(H->game_dir));
    o.user = fs::path(std::wstring(H->user_dir));
    o.mods_json = o.user / "mods" / "mods.json";
    // the merged files live in the manager's own mod (user, 1 Dec: one entry in the list, 📄5.3j); a manager from the
    // Steam Workshop (its folder outside the game's mods\, docs/STEAM.md) can't write there: Steam replaces that folder
    // on updates, so the merged files go to a local mod of their own, mods\tdfmm_merged\, kept first in the list
    fs::path mine = fs::path(std::wstring(H->mod_dir));
    std::error_code ec0;
    bool local = fs::equivalent(mine.parent_path(), o.game / "mods", ec0);
    if (local) o.out = mine, o.in_mod_folder = true;
    else o.out = o.game / "mods" / MERGED_FOLDER, o.in_mod_folder = false;
    static bool said_where;
    if (!said_where) said_where = true, logf("merged files: %s", local ? "in the manager's own folder" : "mods\\tdfmm_merged (the manager runs from the Workshop)");
    o.workshop = workshop_dir(o.game);
    o.lang = game_language(o.user);
    if (g_ui) {
      // the id is in the manifest the composite is checked against: with the core's version in it a new core's layout
      // is always written (0.3.4 and 0.3.5 changed the layout under an unchanged id: "composite up to date", 5 Dec)
      o.edits.push_back({"scripts/ui/ModsManager/ModsManagerWindow.txt", std::string("load-type drop-down, advanced menu; core ") + CORE_VERSION,
                         edit_mods_manager_window});
      if (ui_settings_on())   // the tab only with its code (a tab that does nothing otherwise)
        o.edits.push_back({"scripts/ui/MainOptionsTab.txt", std::string("MODS settings tab; core ") + CORE_VERSION, edit_options_window});
    }
    std::string err, want, have, status;
    std::error_code ec;
    fs::path status_file = o.out / "tdfmm_status.txt", report = o.user / "logs" / "tdfmm_merge_report.txt";
    auto n = [](int k, const char *one, const char *many) { return std::to_string(k) + " " + (k == 1 ? one : many); };
    // 1. rebuild when the inputs changed (the manifest only stats files); a failed build removed its manifest, so the
    //    next start tries again
    if (!build_manifest(o, want, err)) {
      logf("can't read the mods list: %s (merged files left as they were)", err.c_str());
      status = "the manager couldn't read your mods list at the last game start (" + err + "). Details: logs\\tdfmm_loader.log.";
    } else if (read_text(o.out / "tdfmm_manifest.txt", have) && have == want && fs::exists(o.out / "mod.json", ec)) {
      logf("composite up to date (language %s)", o.lang.c_str());
      read_text(status_file, status);
    } else {
      BuildResult r;
      if (!build_composite(o, r, err)) {
        logf("rebuild failed: %s (its files removed: the game uses each file's top copy)", err.c_str());
        status = "the merge failed at the last game start (" + err +
                 "), so your mods load as without the manager: the top mod's copy of a file wins. Details: logs\\tdfmm_loader.log.";
      } else {
        write_file(report, r.report);
        auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count();
        logf("composite rebuilt in %lld ms (language %s): %s merged, %s, %s; report: logs\\tdfmm_merge_report.txt",
             (long long)ms, o.lang.c_str(), n(r.composed, "file", "files").c_str(), n(r.conflicts, "conflict", "conflicts").c_str(),
             n(r.fallbacks, "fallback", "fallbacks").c_str());
        // what was merged, file by file (user, 1 Dec: "merged 1 file from your 4 mods" read as one merge); the report's
        // real path (Documents may have been moved)
        status = build_status(r, p8(report));
        write_file(status_file, status);
      }
    }
    // the status in the manager's own description: the MODS menu reads mod.json each time it opens (📄5.3k)
    if (!g_ui) status += " The load-type drop-down is off for this game version; merging still works, with each mod's default type.";
    if (!status.empty() && fs::exists(o.out / "mod.json", ec) && !set_description_status(o.out / "mod.json", status, err)) logf("status: %s", err.c_str());
    // 2. the manager first and enabled in mods.json, before the game reads it, so its merged files win
    bool changed = false;
    std::string self = o.out.filename().u8string();
    if (!ensure_first(o.mods_json, self, "", changed, err)) logf("mods.json: %s", err.c_str());
    else if (changed) logf("mods.json: the manager (%s) put first and enabled", self.c_str());
  } catch (const std::exception &e) {
    logf("error: %s (composite left as it was)", e.what());
  } catch (...) {
    logf("unknown error (composite left as it was)");
  }
}

extern "C" __declspec(dllexport) int tdfmm_plugin_load(const tdfmm_host *host) {
  H = host;
  logf("TDFD Extended Mod Manager core %s (merge engine %s)", CORE_VERSION, ENGINE_VERSION);
  if (!host || host->abi != TDFMM_ABI || host->size < TDFMM_HOST_SIZE_V2 || !host->on_mount) {
    logf("the loader is too old for this core (needs loader 0.2.0): no merging this session");
    return 1;
  }
  g_ui = ui_start(host) != 0;
  return host->on_mount(host, on_mount, nullptr);
}

// mod settings (📄5.3o): for mods' DLLs, found with GetProcAddress (tdfmm.h)
extern "C" __declspec(dllexport) int tdfmm_settings_register(const tdfmm_settings_page *p) { return ui_settings_register(p); }
extern "C" __declspec(dllexport) int tdfmm_settings_listen(void *button) { return ui_settings_listen(button); }

// a marker the test scripts can find with findstr
extern "C" __attribute__((used)) const char TDFMM_CORE_MARKER[] = "TDFMM_CORE tdfmm_core.dll 0.3.8 (mod manager core, doc 5.3g, 5.3j, 5.3m)";
