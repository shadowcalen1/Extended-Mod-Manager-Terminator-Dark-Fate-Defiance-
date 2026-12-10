/* SPDX-License-Identifier: MIT
   Copyright (c) 2026 TDFD Extended Mod Manager contributors

   Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated
   documentation files (the "Software"), to deal in the Software without restriction, including without limitation
   the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to
   permit persons to whom the Software is furnished to do so, subject to the following conditions:

   The above copyright notice and this permission notice shall be included in all copies or substantial portions of
   the Software.

   THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO
   THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
   AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT,
   TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
   SOFTWARE.

   This header is MIT so that plugins of any licence can include it; the rest of the manager is AGPL-3.0-or-later
   with an exception for mods (LICENSE-EXCEPTION.md). */
/* tdfmm.h - plugin interface of the mod manager's loader, ABI 1 (📄5.3d; on_mount added in loader 0.2.0, 📄5.3g).
   A plugin is a DLL in a mod's bin\ folder. It may export
       int tdfmm_plugin_load(const tdfmm_host *host);    returns 0 on success
   which the loader calls on the game's main thread right after loading it (before the main menu). The host struct
   lives for the whole session. A DLL without this export is loaded as a legacy plugin (its DllMain starts itself). */
#ifndef TDFMM_H
#define TDFMM_H
#include <stddef.h>
#include <stdint.h>
#include <wchar.h>
#define TDFMM_ABI 1
typedef struct tdfmm_host tdfmm_host;
struct tdfmm_host {
  uint32_t abi;                 /* TDFMM_ABI */
  uint32_t size;                /* sizeof(tdfmm_host) */
  void (*log)(const tdfmm_host *self, const char *utf8_line);   /* one line into tdfmm_loader.log, tagged with the plugin */
  const wchar_t *game_dir;      /* the game folder (holds bin\) */
  const wchar_t *mod_dir;       /* this plugin's mod folder */
  const wchar_t *user_dir;      /* Documents\My Games\Terminator Dark Fate */
  const wchar_t *plugin_path;   /* this DLL */
  uint32_t game_build;          /* game.dll's build stamp (PE TimeDateStamp), 0 if not loaded */
  uint32_t reserved;
  /* loader 0.2.0 and later (check size >= TDFMM_HOST_SIZE_V2 first, 📄5.3g): fn(ctx) runs on the game's main thread
     at every hooked updateFSMounts, while the manager is enabled, before the game's own function. Returns 0 on success. */
  int (*on_mount)(const tdfmm_host *self, void (*fn)(void *ctx), void *ctx);
};
#define TDFMM_HOST_SIZE_V2 (offsetof(tdfmm_host, on_mount) + sizeof(void *))
typedef int (*tdfmm_plugin_load_fn)(const tdfmm_host *host);

/* ---- mod settings (core 0.3.1 and later, 📄5.3o): a page in the game's settings window, MODS tab, that your DLL
   draws and runs itself. The manager lists your page in the tab's drop-down and hands you an empty page widget; what
   goes on it, and what your settings do and where you keep them, is up to you.
   The core exports two functions; find them from tdfmm_plugin_load (the core is loaded before other plugins):
       HMODULE core = GetModuleHandleW(L"tdfmm_core.dll");
       tdfmm_settings_register_fn reg = core ? (tdfmm_settings_register_fn)GetProcAddress(core, "tdfmm_settings_register") : 0;
   Without the manager (or with an older core) they are missing: carry on without a settings page. */
typedef struct tdfmm_settings_page {
  uint32_t size;          /* sizeof(tdfmm_settings_page) */
  const char *name;       /* shown in the drop-down (UTF-8; copied) */
  /* your page was picked: draw it under `page` (the page area, 366,236-1554,890 in the window's 1920x1080 layout);
     `window` is the settings window (Leonardo::MainOptionsMenu). Main thread. */
  void (*open)(void *ctx, void *page, void *window);
  /* your page is going away (another mod or tab picked, or the window closed): hide or remove what you made */
  void (*close)(void *ctx);
  /* a click on a button of yours that you passed to tdfmm_settings_listen (may be null) */
  void (*click)(void *ctx, void *button);
  void *ctx;              /* passed back to the three above */
} tdfmm_settings_page;
typedef int (*tdfmm_settings_register_fn)(const tdfmm_settings_page *page);   /* 0: registered */
/* make the settings window a listener of your button, so its clicks reach your page's click(); call while your page
   is open. 0: done */
typedef int (*tdfmm_settings_listen_fn)(void *button);
#endif
