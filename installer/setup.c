/* setup.c - tdfmm_setup.exe, the TDFD Extended Mod Manager's installer (📄5.3k). AGPL-3.0.

   It ships in the manager's mod folder (mods\tdfmm_manager\install\, with the loader files beside it) and does:
   - Install / update: copies the loader (dbghelp.dll) and its crash notice (tdfmm_crash.exe) into the game's bin
     folder, refusing to replace a dbghelp.dll that isn't ours, and turns the manager on in mods.json (first in the
     list), so the next game start runs it. Asks for administrator rights only if bin can't be written otherwise.
   - Uninstall: removes our two files from bin (only if they are ours) and turns the manager off in mods.json, so its
     merged files stop applying. The mod folder itself is left for the player to delete.
   - Collect logs: one zip on the desktop with what a bug report needs (logs, mods.json, load types, approvals, the
     merge status), for attaching to an issue.
   The game folder: three levels above this program when it sits in <game>\mods\<folder>\install\ (the GitHub
   release); else the Steam libraries (Steam's libraryfolders.vdf) and GOG's registry entries; else the player picks
   it. Command line (used when it restarts itself elevated): /install <game> <source> <workshop 0|1> | /uninstall <game>.
   The Steam Workshop release (docs/STEAM.md): the manager is a Workshop item, found by its tdfmm_manager.txt in
   <library>\steamapps\workshop\content\1839950\<item id>\ (this program may sit in its install\ folder, or be the
   separate download); its loader files are copied only with a good signature from the key built into this program,
   and never an older loader over a newer one. */
#define WIN32_LEAN_AND_MEAN
#ifndef UNICODE
#define UNICODE
#endif
#define _UNICODE
#include <windows.h>
#include "../loader/wfmt.h"
#include <shellapi.h>
#include <commctrl.h>
#include <shlobj.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>
#include "monocypher/monocypher-ed25519.h"
#include "build/pubkey.h"   /* TDFMM_HAVE_KEY, TDFMM_PUBKEY[32]: from signing_public_key.txt (build.sh) */

#define SETUP_VERSION L"0.4.0"
#define GAME_DIRNAME L"Terminator Dark Fate - Defiance"
#define USER_SUBDIR L"My Games\\Terminator Dark Fate"
__attribute__((used)) static const char MARKER[] = "TDFMM_SETUP installer (mod manager, doc 5.3k)";

static wchar_t g_here[MAX_PATH];     /* this program's folder */
static wchar_t g_game[MAX_PATH];     /* the game folder, or "" */
static wchar_t g_user[MAX_PATH];     /* Documents\My Games\Terminator Dark Fate */
static wchar_t g_folder[MAX_PATH];   /* the manager's mod folder name (this program's mod folder), or "" */
static wchar_t g_src[MAX_PATH];      /* the folder the loader files are copied from (the manager's install\) */
static int g_workshop;               /* the manager is a Steam Workshop item (g_folder is its id) */
static int g_placed;                 /* this program sits in <game>\mods\<folder>\install\ (T8: a zip extracted one level
                                        too deep left it in mods\tdfmm_manager\tdfmm_manager\, where the game can't see it) */
static HWND g_win, g_text;

/* ---------------------------------------------------------------- files */
static int exists(const wchar_t *p) { return GetFileAttributesW(p) != INVALID_FILE_ATTRIBUTES; }
static int read_file(const wchar_t *p, char **out, DWORD *len) {
  HANDLE h = CreateFileW(p, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
  if (h == INVALID_HANDLE_VALUE) return 0;
  DWORD n = GetFileSize(h, NULL), got = 0;
  char *b = (char *)HeapAlloc(GetProcessHeap(), 0, n + 1);
  int ok = b && ReadFile(h, b, n, &got, NULL) && got == n;
  CloseHandle(h);
  if (!ok) { if (b) HeapFree(GetProcessHeap(), 0, b); return 0; }
  b[n] = 0, *out = b, *len = n;
  return 1;
}
/* a temp file beside it, flushed, then moved over it: a crash or power cut leaves the old file or the new one, never
   a cut-off mods.json (audit 1 Dec, item 2) */
static int write_file(const wchar_t *p, const char *s, DWORD n) {
  wchar_t tmp[MAX_PATH];
  if (!wfmt(tmp, MAX_PATH, L"%ls.tdfmm_tmp", p)) return 0;
  HANDLE h = CreateFileW(tmp, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
  if (h == INVALID_HANDLE_VALUE) return 0;
  DWORD put = 0;
  int ok = WriteFile(h, s, n, &put, NULL) && put == n && FlushFileBuffers(h);
  CloseHandle(h);
  if (ok) ok = MoveFileExW(tmp, p, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
  if (!ok) DeleteFileW(tmp);
  return ok;
}
static int contains(const char *b, DWORD n, const char *s) {
  size_t k = strlen(s);
  for (DWORD i = 0; i + k <= n; i++) if (!memcmp(b + i, s, k)) return 1;
  return 0;
}
/* 1: the file is ours (has our marker), 0: someone else's, -1: no file */
static int ours(const wchar_t *p, const char *marker) {
  char *b; DWORD n;
  if (!exists(p)) return -1;
  if (!read_file(p, &b, &n)) return 0;
  int r = contains(b, n, marker);
  HeapFree(GetProcessHeap(), 0, b);
  return r;
}
static int same_file(const wchar_t *a, const wchar_t *b) {
  char *x, *y; DWORD nx, ny;
  if (!read_file(a, &x, &nx)) return 0;
  if (!read_file(b, &y, &ny)) { HeapFree(GetProcessHeap(), 0, x); return 0; }
  int r = nx == ny && !memcmp(x, y, nx);
  HeapFree(GetProcessHeap(), 0, x), HeapFree(GetProcessHeap(), 0, y);
  return r;
}

/* ---------------------------------------------------------------- finding the game */
static int is_game(const wchar_t *dir) {
  wchar_t p[MAX_PATH];
  return wfmt(p, MAX_PATH, L"%ls\\bin\\trm.exe", dir) && exists(p);
}
static void up(wchar_t *p) { wchar_t *s = wcsrchr(p, L'\\'); if (s) *s = 0; }
static int from_here(void) {   /* <game>\mods\<folder>\install\setup.exe */
  wchar_t p[MAX_PATH], mods[MAX_PATH];
  wcscpy(p, g_here);
  up(p);   /* <game>\mods\<folder> */
  const wchar_t *f = wcsrchr(p, L'\\');
  if (f) wcscpy(g_folder, f + 1);
  wcscpy(mods, p), up(mods);   /* <game>\mods */
  wcscpy(p, mods), up(p);      /* <game> */
  const wchar_t *m = wcsrchr(mods, L'\\');
  if (m && !_wcsicmp(m + 1, L"mods") && is_game(p)) { wcscpy(g_game, p); wcscpy(g_src, g_here); return 1; }
  return 0;
}
/* this program in a Workshop item: <lib>\steamapps\workshop\content\1839950\<id>\install\setup.exe */
static int from_workshop_here(void) {
  wchar_t p[MAX_PATH], id[MAX_PATH], c[MAX_PATH];
  wcscpy(p, g_here);
  up(p);                                   /* ...\1839950\<id> */
  const wchar_t *f = wcsrchr(p, L'\\');
  if (!f) return 0;
  wcscpy(id, f + 1);
  if (!wfmt(c, MAX_PATH, L"%ls\\tdfmm_manager.txt", p) || !exists(c)) return 0;
  up(p);                                   /* ...\content\1839950 */
  f = wcsrchr(p, L'\\');
  if (!f || wcscmp(f + 1, L"1839950")) return 0;
  up(p), up(p), up(p);                     /* <lib>\steamapps\workshop\content -> <lib> */
  wchar_t game[MAX_PATH];
  if (wfmt(game, MAX_PATH, L"%ls\\steamapps\\common\\" GAME_DIRNAME, p) && is_game(game)) wcscpy(g_game, game);
  wcscpy(g_folder, id), wcscpy(g_src, g_here), g_workshop = 1;
  return 1;
}
/* the separate download: the Workshop item beside the game (Steam keeps an app's Workshop items in its library) */
static int find_workshop_item(void) {
  if (!g_game[0]) return 0;
  wchar_t lib[MAX_PATH], pat[MAX_PATH];
  wcscpy(lib, g_game), up(lib), up(lib), up(lib);   /* <lib>\steamapps\common\<game> -> <lib> */
  if (!wfmt(pat, MAX_PATH, L"%ls\\steamapps\\workshop\\content\\1839950\\*", lib)) return 0;
  WIN32_FIND_DATAW fd;
  HANDLE h = FindFirstFileW(pat, &fd);
  if (h == INVALID_HANDLE_VALUE) return 0;
  int found = 0;
  do {
    if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || fd.cFileName[0] == L'.') continue;
    wchar_t m[MAX_PATH], src[MAX_PATH];
    if (wfmt(m, MAX_PATH, L"%ls\\steamapps\\workshop\\content\\1839950\\%ls\\tdfmm_manager.txt", lib, fd.cFileName) && exists(m) &&
        wfmt(src, MAX_PATH, L"%ls\\steamapps\\workshop\\content\\1839950\\%ls\\install", lib, fd.cFileName)) {
      wcscpy(g_folder, fd.cFileName), wcscpy(g_src, src), g_workshop = 1, found = 1;
    }
  } while (!found && FindNextFileW(h, &fd));
  FindClose(h);
  return found;
}
static int from_steam(void) {   /* every Steam library in libraryfolders.vdf */
  wchar_t steam[MAX_PATH], vdf[MAX_PATH];
  DWORD sz = sizeof steam;
  if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Valve\\Steam", L"SteamPath", RRF_RT_REG_SZ, NULL, steam, &sz) != ERROR_SUCCESS) return 0;
  for (wchar_t *c = steam; *c; c++) if (*c == L'/') *c = L'\\';
  wfmt(vdf, MAX_PATH, L"%ls\\steamapps\\libraryfolders.vdf", steam);
  wchar_t cand[MAX_PATH];
  wfmt(cand, MAX_PATH, L"%ls\\steamapps\\common\\" GAME_DIRNAME, steam);
  if (is_game(cand)) { wcscpy(g_game, cand); return 1; }
  char *b; DWORD n;
  if (!read_file(vdf, &b, &n)) return 0;
  for (char *q = b; (q = strstr(q, "\"path\"")); ) {   /* "path"   "D:\\SteamLibrary" */
    q += 6;
    char *a = strchr(q, '"'); if (!a) break;
    char *e = strchr(a + 1, '"'); if (!e) break;
    char path[MAX_PATH]; int k = 0;
    for (char *c = a + 1; c < e && k < MAX_PATH - 1; c++) { if (c[0] == '\\' && c[1] == '\\') c++; path[k++] = *c; }
    path[k] = 0;
    wchar_t wp[MAX_PATH];
    MultiByteToWideChar(CP_UTF8, 0, path, -1, wp, MAX_PATH);
    wfmt(cand, MAX_PATH, L"%ls\\steamapps\\common\\" GAME_DIRNAME, wp);
    if (is_game(cand)) { wcscpy(g_game, cand); HeapFree(GetProcessHeap(), 0, b); return 1; }
    q = e + 1;
  }
  HeapFree(GetProcessHeap(), 0, b);
  return 0;
}
static int from_gog(void) {   /* HKLM\SOFTWARE\WOW6432Node\GOG.com\Games\<id>: gameName, path */
  HKEY k;
  if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\WOW6432Node\\GOG.com\\Games", 0, KEY_READ, &k) != ERROR_SUCCESS) return 0;
  wchar_t sub[256];
  int found = 0;
  for (DWORD i = 0; !found; i++) {
    DWORD sl = 256;
    if (RegEnumKeyExW(k, i, sub, &sl, NULL, NULL, NULL, NULL) != ERROR_SUCCESS) break;
    wchar_t name[512], path[MAX_PATH];
    DWORD nl = sizeof name, pl = sizeof path;
    if (RegGetValueW(k, sub, L"gameName", RRF_RT_REG_SZ, NULL, name, &nl) != ERROR_SUCCESS) continue;
    if (!wcsstr(name, L"Terminator") || !wcsstr(name, L"Defiance")) continue;
    if (RegGetValueW(k, sub, L"path", RRF_RT_REG_SZ, NULL, path, &pl) == ERROR_SUCCESS && is_game(path)) wcscpy(g_game, path), found = 1;
  }
  RegCloseKey(k);
  return found;
}
static int pick(void) {
  BROWSEINFOW bi = {0};
  bi.hwndOwner = g_win;
  bi.lpszTitle = L"Choose the game folder (the one with bin\\trm.exe):";
  bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
  PIDLIST_ABSOLUTE id = SHBrowseForFolderW(&bi);
  if (!id) return 0;
  wchar_t p[MAX_PATH];
  int ok = SHGetPathFromIDListW(id, p) && is_game(p);
  CoTaskMemFree(id);
  if (ok) wcscpy(g_game, p);
  else MessageBoxW(g_win, L"That folder has no bin\\trm.exe, so it isn't the game.", L"TDFD Extended Mod Manager", MB_ICONWARNING);
  return ok;
}

/* ---------------------------------------------------------------- mods.json (a JSON list of {"enabled", "folder"}) */
#include "modsjson.h"
/* the manager's entry first and enabled (on) or set to disabled (off); the old file kept as mods.json.tdfmm_backup */
static int set_manager(int on, wchar_t *msg, size_t mn) {
  wchar_t p[MAX_PATH], bak[MAX_PATH];
  if (!wfmt(p, MAX_PATH, L"%ls\\mods\\mods.json", g_user) || !wfmt(bak, MAX_PATH, L"%ls\\mods\\mods.json.tdfmm_backup", g_user)) {
    wfmt(msg, mn, L"(the path to mods.json is too long: turn the manager on in the MODS menu yourself)");
    return 0;
  }
  char folder[MAX_PATH * 3];
  WideCharToMultiByte(CP_UTF8, 0, g_folder, -1, folder, sizeof folder, NULL, NULL);
  if (!folder[0]) { wfmt(msg, mn, L"(the manager's mod folder is unknown: turn it on in the MODS menu yourself)"); return 0; }
  char *t = NULL; DWORD n = 0;
  if (!read_file(p, &t, &n)) {   /* no mods.json yet (game never started with mods): make one */
    if (!on) return 1;
    char s[1024];
    int k = snprintf(s, sizeof s, "[\n    {\n        \"enabled\": true,\n        \"folder\": \"%s\"\n    }\n]", folder);
    wchar_t d[MAX_PATH];
    CreateDirectoryW(g_user, NULL);
    wfmt(d, MAX_PATH, L"%ls\\mods", g_user);
    CreateDirectoryW(d, NULL);
    return write_file(p, s, (DWORD)k);
  }
  size_t on_ = 0;
  int had = 0;
  char *o = mods_with_manager(t, folder, on, &on_, &had);
  if (!o) { HeapFree(GetProcessHeap(), 0, t); wfmt(msg, mn, L"(mods.json isn't a list: left alone)"); return 0; }
  if (!on && !had) { HeapFree(GetProcessHeap(), 0, t), free(o); return 1; }
  int ok = write_file(bak, t, n) && write_file(p, o, (DWORD)on_);
  HeapFree(GetProcessHeap(), 0, t), free(o);
  if (!ok) wfmt(msg, mn, L"(couldn't write mods.json)");
  return ok;
}

/* ---------------------------------------------------------------- install / uninstall */
static const wchar_t *FILES[2] = {L"dbghelp.dll", L"tdfmm_crash.exe"};
static const char *MARKS[2] = {"TDFMM_LOADER", "TDFMM_CRASH"};
static int elevate(const wchar_t *verb) {
  wchar_t exe[MAX_PATH], args[MAX_PATH + 32];
  GetModuleFileNameW(NULL, exe, MAX_PATH);
  wchar_t args2[3 * MAX_PATH];
  (void)args;
  if (!wfmt(args2, 3 * MAX_PATH, L"/%ls \"%ls\" \"%ls\" %d", verb, g_game, g_src, g_workshop)) return -1;
  SHELLEXECUTEINFOW se;
  memset(&se, 0, sizeof se);
  se.cbSize = sizeof se;
  se.fMask = SEE_MASK_NOCLOSEPROCESS, se.hwnd = g_win, se.lpVerb = L"runas", se.lpFile = exe, se.lpParameters = args2, se.nShow = SW_HIDE;
  if (!ShellExecuteExW(&se)) return -1;
  WaitForSingleObject(se.hProcess, INFINITE);
  DWORD code = 1;
  GetExitCodeProcess(se.hProcess, &code);
  CloseHandle(se.hProcess);
  return (int)code;
}
/* a loader's version, from its TDFMM_LOADER_VERSION mark; 0 if none */
static int loader_version(const wchar_t *p, int v[3]) {
  char *t; DWORD n;
  v[0] = v[1] = v[2] = 0;
  if (!read_file(p, &t, &n)) return 0;
  static const char key[] = "TDFMM_LOADER_VERSION ";
  int ok = 0;
  for (DWORD i = 0; !ok && i + sizeof key + 5 < n; i++)
    if (t[i] == 'T' && !memcmp(t + i, key, sizeof key - 1) && t[i + sizeof key - 1] >= '0' && t[i + sizeof key - 1] <= '9')
      ok = sscanf(t + i + sizeof key - 1, "%d.%d.%d", &v[0], &v[1], &v[2]) == 3;
  HeapFree(GetProcessHeap(), 0, t);
  return ok;
}
static int vcmp(const int a[3], const int b[3]) { for (int k = 0; k < 3; k++) if (a[k] != b[k]) return a[k] < b[k] ? -1 : 1; return 0; }
/* a Workshop copy's file and its .sig (128 hex digits) against the key built in */
static int signed_ok(const wchar_t *p) {
#if TDFMM_HAVE_KEY
  wchar_t sp[MAX_PATH];
  char *m, *h; DWORD n, hn;
  if (!wfmt(sp, MAX_PATH, L"%ls.sig", p) || !read_file(p, &m, &n)) return 0;
  if (!read_file(sp, &h, &hn)) { HeapFree(GetProcessHeap(), 0, m); return 0; }
  uint8_t sig[64];
  int k = 0, hi = -1;
  for (DWORD i = 0; i < hn && k <= 64; i++) {
    int c = h[i], v = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
    if (v < 0) continue;
    if (hi < 0) hi = v;
    else if (k < 64) sig[k++] = (uint8_t)(hi << 4 | v), hi = -1;
    else k = 65;
  }
  int ok = k == 64 && crypto_ed25519_check(sig, TDFMM_PUBKEY, (const uint8_t *)m, n) == 0;
  HeapFree(GetProcessHeap(), 0, m), HeapFree(GetProcessHeap(), 0, h);
  return ok;
#else
  (void)p;
  return 0;
#endif
}
/* the file part, as admin if need be: 0 done, 1 refused (not ours, unsigned, older), 2 failed, 3 needs rights */
static int copy_loader(wchar_t *msg, size_t mn) {
  if (g_workshop) {   /* the Workshop copy: signed by the maintainer's key, and not older than the loader in bin */
    for (int i = 0; i < 2; i++) {
      wchar_t src[MAX_PATH];
      if (!wfmt(src, MAX_PATH, L"%ls\\%ls", g_src, FILES[i])) { wfmt(msg, mn, L"A folder path is too long."); return 2; }
      if (!signed_ok(src)) {
        wfmt(msg, mn, TDFMM_HAVE_KEY ? L"%ls in the Workshop copy isn't signed by the manager's key, so it wasn't installed. "
                                       L"Let Steam verify the manager (unsubscribe and subscribe again), then try again."
                                     : L"This setup was built without a signing key, so it can't check the Workshop copy's %ls.", FILES[i]);
        return 1;
      }
    }
    int have[3], got[3];
    wchar_t dl[MAX_PATH], src[MAX_PATH];
    wfmt(dl, MAX_PATH, L"%ls\\bin\\dbghelp.dll", g_game), wfmt(src, MAX_PATH, L"%ls\\dbghelp.dll", g_src);
    if (ours(dl, "TDFMM_LOADER") == 1 && loader_version(dl, have) && (!loader_version(src, got) || vcmp(got, have) < 0)) {
      wfmt(msg, mn, L"The loader in the game (%d.%d.%d) is newer than the Workshop copy's: left as it is.", have[0], have[1], have[2]);
      return 1;
    }
  }
  for (int i = 0; i < 2; i++) {
    wchar_t dst[MAX_PATH];
    if (!wfmt(dst, MAX_PATH, L"%ls\\bin\\%ls", g_game, FILES[i])) { wfmt(msg, mn, L"The game's folder path is too long."); return 2; }
    if (ours(dst, MARKS[i]) == 0) {
      wfmt(msg, mn, L"bin\\%ls is there and isn't the mod manager's (another mod loader?). Nothing was changed.", FILES[i]);
      return 1;
    }
  }
  for (int i = 0; i < 2; i++) {
    wchar_t src[MAX_PATH], dst[MAX_PATH];
    if (!wfmt(src, MAX_PATH, L"%ls\\%ls", g_src, FILES[i]) || !wfmt(dst, MAX_PATH, L"%ls\\bin\\%ls", g_game, FILES[i])) {
      wfmt(msg, mn, L"A folder path is too long.");
      return 2;
    }
    if (!CopyFileW(src, dst, FALSE)) {
      DWORD e = GetLastError();
      if (e == ERROR_ACCESS_DENIED) return 3;
      if (e == ERROR_SHARING_VIOLATION) { wfmt(msg, mn, L"bin\\%ls is in use: quit the game first.", FILES[i]); return 2; }
      wfmt(msg, mn, L"Couldn't copy %ls into the game's bin folder (error %lu).", FILES[i], e);
      return 2;
    }
  }
  return 0;
}
static int remove_loader(wchar_t *msg, size_t mn) {
  for (int i = 0; i < 2; i++) {
    wchar_t dst[MAX_PATH];
    if (!wfmt(dst, MAX_PATH, L"%ls\\bin\\%ls", g_game, FILES[i])) { wfmt(msg, mn, L"The game's folder path is too long."); return 2; }
    if (ours(dst, MARKS[i]) != 1) continue;   /* absent, or someone else's: left alone */
    if (!DeleteFileW(dst)) {
      DWORD e = GetLastError();
      if (e == ERROR_ACCESS_DENIED) return 3;
      wfmt(msg, mn, e == ERROR_SHARING_VIOLATION ? L"bin\\%ls is in use: quit the game first." : L"Couldn't remove bin\\%ls.", FILES[i]);
      return 2;
    }
  }
  return 0;
}
/* the manager's folder isn't directly in the game's mods folder: say where it is and where it belongs */
static void say_misplaced(void) {
  wchar_t msg[1400], at[MAX_PATH];
  if (!wcsstr(g_here, L"\\mods\\")) {   /* not in a mods folder at all: the separate download, no Workshop item found */
    MessageBoxW(g_win, L"The mod manager wasn't found.\n\nOn Steam: subscribe to the TDFD Extended Mod Manager on the Steam Workshop and start "
                       L"the game once, so Steam downloads it; then run this setup again.\n\nWithout the Workshop: extract the GitHub "
                       L"release's tdfmm_manager zip into the game's mods folder and run the setup in its install folder.",
                L"TDFD Extended Mod Manager: not installed", MB_ICONWARNING);
    return;
  }
  wcscpy(at, g_here), up(at);   /* the manager's folder: this program is in its install folder */
  wfmt(msg, 1400,
       L"This copy of the manager isn't directly in the game's mods folder, so the game can't see it.\n\n"
       L"It is in:\n%ls\n\nIt belongs in:\n%ls%lsmods\\tdfmm_manager\\\n(the folder holding mod.json, bin and install).\n\n"
       L"Move the folder there (replace an older copy if there is one), then run the setup from its install folder. "
       L"When extracting the zip, choose the mods folder itself: Windows suggests a new folder named after the zip.",
       at, g_game[0] ? g_game : L"<the game folder>", L"\\");
  MessageBoxW(g_win, msg, L"TDFD Extended Mod Manager: not installed", MB_ICONWARNING);
}
/* other folders in mods holding the manager's marker (an older copy under another name): named in `out` */
static int other_copies(wchar_t *out, size_t n) {
  wchar_t pat[MAX_PATH];
  out[0] = 0;
  if (!wfmt(pat, MAX_PATH, L"%ls\\mods\\*", g_game)) return 0;
  WIN32_FIND_DATAW fd;
  HANDLE h = FindFirstFileW(pat, &fd);
  if (h == INVALID_HANDLE_VALUE) return 0;
  int k = 0;
  do {
    if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || fd.cFileName[0] == L'.' || !_wcsicmp(fd.cFileName, g_folder)) continue;
    wchar_t m[MAX_PATH];
    if (wfmt(m, MAX_PATH, L"%ls\\mods\\%ls\\tdfmm_manager.txt", g_game, fd.cFileName) && exists(m)) {
      size_t l = wcslen(out);
      wfmt(out + l, n - l, L"%lsmods\\%ls", k ? L", " : L"", fd.cFileName);
      k++;
    }
  } while (FindNextFileW(h, &fd));
  FindClose(h);
  return k;
}
static void do_install(void) {
  wchar_t msg[1024] = L"", extra[256] = L"";
  if (!g_placed) { say_misplaced(); return; }
  int r = copy_loader(msg, 1024);
  if (r == 3) r = elevate(L"install") == 0 ? 0 : 2, wcscpy(msg, L"Copying into the game's bin folder needs administrator rights, and it didn't go through.");
  if (r) { MessageBoxW(g_win, msg, L"TDFD Extended Mod Manager: not installed", MB_ICONWARNING); return; }
  set_manager(1, extra, 256);
  if (g_workshop) {   /* the merged files' own mod (docs/STEAM.md): made now, since the game only finds mod folders at its start */
    wchar_t d[MAX_PATH], f[MAX_PATH], m[MAX_PATH];
    static const char MJ[] = "{\n    \"name\": \"TDFD Extended Mod Manager: merged files\",\n    \"description\": \"Made by the TDFD Extended "
                             "Mod Manager from your enabled mods: their tables, scripts and text merged. The manager keeps it at the top of the "
                             "list and rebuilds it when your mods change.\",\n    \"tdfmm\": { \"composite\": true }\n}\n";
    static const char MK[] = "This folder is generated by the TDFD Extended Mod Manager. Edits are overwritten.\n";
    if (wfmt(d, MAX_PATH, L"%ls\\mods\\tdfmm_merged", g_game) && wfmt(f, MAX_PATH, L"%ls\\mod.json", d) && wfmt(m, MAX_PATH, L"%ls\\tdfmm_composite.txt", d)) {
      CreateDirectoryW(d, NULL);
      if (!exists(f) && (!write_file(f, MJ, (DWORD)strlen(MJ)) || !write_file(m, MK, (DWORD)strlen(MK)))) {
        size_t l = wcslen(extra);
        wfmt(extra + l, 256 - l, L"%lsmods\\tdfmm_merged couldn't be made: the manager makes it at the first start, and uses it from the second.", l ? L"\n\n" : L"");
      }
    }
  }
  wchar_t others[400];
  if (other_copies(others, 400)) {
    size_t l = wcslen(extra);
    wfmt(extra + l, 256 - l, L"%lsAnother copy of the manager is in %ls: delete it, or the two get mixed up.", l ? L"\n\n" : L"", others);
  }
  wfmt(msg, 1024,
             L"Installed into:\n%ls\n\nThe manager is turned on in your mods list. Start the game: it asks once to approve the manager's "
             L"core (tdfmm_core.dll); click Yes. %ls%ls%ls",
             g_game, g_workshop ? L"Its merged files (tdfmm_merged) are kept at the top of the MODS list." : L"The manager then keeps itself at the top of the MODS list.",
             extra[0] ? L"\n\n" : L"", extra);
  MessageBoxW(g_win, msg, L"TDFD Extended Mod Manager", MB_ICONINFORMATION);
}
static void do_uninstall(void) {
  wchar_t msg[1024] = L"", extra[256] = L"";
  if (MessageBoxW(g_win, L"Remove the mod manager's loader from the game and turn the manager off in your mods list?\n\n"
                         L"Your mods stay installed; they load as without the manager (the top mod's copy of a file wins).",
                  L"TDFD Extended Mod Manager", MB_OKCANCEL | MB_ICONQUESTION) != IDOK) return;
  int r = remove_loader(msg, 1024);
  if (r == 3) r = elevate(L"uninstall") == 0 ? 0 : 2, wcscpy(msg, L"Removing files from the game's bin folder needs administrator rights, and it didn't go through.");
  if (r) { MessageBoxW(g_win, msg, L"TDFD Extended Mod Manager: not removed", MB_ICONWARNING); return; }
  set_manager(0, extra, 256);
  if (g_workshop) wfmt(msg, 1024, L"Removed. You can also unsubscribe from the manager on the Steam Workshop, and delete mods\\tdfmm_merged.%ls%ls", extra[0] ? L"\n\n" : L"", extra);
  else wfmt(msg, 1024, L"Removed. You can now delete the manager's folder (mods\\%ls) if you like.%ls%ls", g_folder, extra[0] ? L"\n\n" : L"", extra);
  MessageBoxW(g_win, msg, L"TDFD Extended Mod Manager", MB_ICONINFORMATION);
}

/* ---------------------------------------------------------------- collect logs: a stored (uncompressed) zip */
static uint32_t crc_table[256];
static uint32_t crc32(const uint8_t *p, size_t n) {
  if (!crc_table[1]) for (uint32_t i = 0; i < 256; i++) { uint32_t c = i; for (int k = 0; k < 8; k++) c = c & 1 ? 0xedb88320u ^ (c >> 1) : c >> 1; crc_table[i] = c; }
  uint32_t c = 0xffffffffu;
  while (n--) c = crc_table[(c ^ *p++) & 0xff] ^ (c >> 8);
  return c ^ 0xffffffffu;
}
typedef struct { char name[128]; uint32_t crc, size, off; } zent;
static void put16(HANDLE h, uint16_t v) { DWORD w; WriteFile(h, &v, 2, &w, NULL); }
static void put32(HANDLE h, uint32_t v) { DWORD w; WriteFile(h, &v, 4, &w, NULL); }
static int zip_add(HANDLE h, zent *e, int *ne, uint32_t *off, const char *name, const char *data, DWORD n) {
  if (*ne >= 64) return 0;
  zent *z = &e[(*ne)++];
  snprintf(z->name, sizeof z->name, "%s", name);
  z->crc = crc32((const uint8_t *)data, n), z->size = n, z->off = *off;
  uint16_t nl = (uint16_t)strlen(z->name);
  put32(h, 0x04034b50); put16(h, 20); put16(h, 0x0800); put16(h, 0); put16(h, 0); put16(h, 0x21);
  put32(h, z->crc); put32(h, n); put32(h, n); put16(h, nl); put16(h, 0);
  DWORD w; WriteFile(h, z->name, nl, &w, NULL); WriteFile(h, data, n, &w, NULL);
  *off += 30 + nl + n;
  return 1;
}
static void zip_end(HANDLE h, zent *e, int ne, uint32_t off) {
  uint32_t cd = off, cl = 0;
  for (int i = 0; i < ne; i++) {
    uint16_t nl = (uint16_t)strlen(e[i].name);
    put32(h, 0x02014b50); put16(h, 20); put16(h, 20); put16(h, 0x0800); put16(h, 0); put16(h, 0); put16(h, 0x21);
    put32(h, e[i].crc); put32(h, e[i].size); put32(h, e[i].size); put16(h, nl); put16(h, 0); put16(h, 0); put16(h, 0); put16(h, 0);
    put32(h, 0); put32(h, e[i].off);
    DWORD w; WriteFile(h, e[i].name, nl, &w, NULL);
    cl += 46 + nl;
  }
  put32(h, 0x06054b50); put16(h, 0); put16(h, 0); put16(h, (uint16_t)ne); put16(h, (uint16_t)ne); put32(h, cl); put32(h, cd); put16(h, 0);
}
/* the zip is meant for public bug reports: the player's Windows user folder (which holds their account name) shows
   as %USERPROFILE%, a Documents folder moved elsewhere as %DOCUMENTS% (audit 1 Dec, item 7; redact.h) */
#include "redact.h"
static void red_setup(void) {
  if (g_nred) return;
  wchar_t prof[MAX_PATH] = L"", docs[MAX_PATH] = L"";
  SHGetFolderPathW(NULL, CSIDL_PROFILE, NULL, 0, prof);
  SHGetFolderPathW(NULL, CSIDL_PERSONAL, NULL, 0, docs);
  char pu[MAX_PATH * 3] = "", du[MAX_PATH * 3] = "";
  WideCharToMultiByte(CP_UTF8, 0, prof, -1, pu, sizeof pu, NULL, NULL);
  WideCharToMultiByte(CP_UTF8, 0, docs, -1, du, sizeof du, NULL, NULL);
  size_t pl = wcslen(prof);
  if (docs[0] && !(pl && !_wcsnicmp(docs, prof, pl))) red_add(du, "%DOCUMENTS%");   /* first: it may lie outside the profile */
  red_add(pu, "%USERPROFILE%");
}
/* zip_add with the user folders hidden */
static int zip_add_red(HANDLE h, zent *e, int *ne, uint32_t *off, const char *name, const char *data, DWORD n) {
  unsigned long m = 0;
  char *r = redact(data, n, &m);
  int ok = r ? zip_add(h, e, ne, off, name, r, (DWORD)m) : zip_add(h, e, ne, off, name, data, n);
  free(r);
  return ok;
}
static void do_logs(void) {
  red_setup();
  wchar_t desk[MAX_PATH], zipp[MAX_PATH];
  if (SHGetFolderPathW(NULL, CSIDL_DESKTOPDIRECTORY, NULL, 0, desk) != S_OK) GetTempPathW(MAX_PATH, desk);
  SYSTEMTIME st; GetLocalTime(&st);
  wfmt(zipp, MAX_PATH, L"%ls\\TDFD mod manager logs %04d-%02d-%02d %02d%02d.zip", desk, st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute);
  HANDLE h = CreateFileW(zipp, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
  if (h == INVALID_HANDLE_VALUE) { MessageBoxW(g_win, L"Couldn't create the zip on the desktop.", L"TDFD Extended Mod Manager", MB_ICONWARNING); return; }
  zent e[64]; int ne = 0; uint32_t off = 0;
  struct { const wchar_t *base; const wchar_t *rel; const char *as; } list[] = {
      {g_user, L"logs\\tdfmm_loader.log", "logs/tdfmm_loader.log"}, {g_user, L"logs\\tdfmm_crashes.log", "logs/tdfmm_crashes.log"},
      {g_user, L"logs\\tdfmm_merge_report.txt", "logs/tdfmm_merge_report.txt"}, {g_user, L"logs\\game.log", "logs/game.log"},
      {g_user, L"mods\\mods.json", "mods/mods.json"}, {g_user, L"mods\\tdfmm.json", "mods/tdfmm.json"},
      {g_user, L"mods\\tdfmm_approved.txt", "mods/tdfmm_approved.txt"}, {g_user, L"mods\\tdfmm_blocked.txt", "mods/tdfmm_blocked.txt"},
  };
  int got = 0;
  for (size_t i = 0; i < sizeof list / sizeof list[0]; i++) {
    wchar_t p[MAX_PATH]; char *b; DWORD n;
    wfmt(p, MAX_PATH, L"%ls\\%ls", list[i].base, list[i].rel);
    if (read_file(p, &b, &n)) { zip_add_red(h, e, &ne, &off, list[i].as, b, n); HeapFree(GetProcessHeap(), 0, b); got++; }
  }
  if (g_game[0] && g_folder[0]) {   /* the manager's own status files */
    const wchar_t *mf[] = {L"mod.json", L"tdfmm_status.txt", L"tdfmm_manifest.txt", L"tdfmm_generated.txt"};
    for (int i = 0; i < 4; i++) {
      wchar_t p[MAX_PATH]; char *b; DWORD n; char as[160];
      wfmt(p, MAX_PATH, L"%ls\\mods\\%ls\\%ls", g_game, g_folder, mf[i]);
      snprintf(as, sizeof as, "manager/%ls", mf[i]);
      if (read_file(p, &b, &n)) { zip_add_red(h, e, &ne, &off, as, b, n); HeapFree(GetProcessHeap(), 0, b); }
    }
  }
  {   /* a summary: versions and what's installed */
    char s[2048], game[MAX_PATH * 3] = "(not found)";
    if (g_game[0]) WideCharToMultiByte(CP_UTF8, 0, g_game, -1, game, sizeof game, NULL, NULL);
    wchar_t dl[MAX_PATH], gd[MAX_PATH];
    wfmt(dl, MAX_PATH, L"%ls\\bin\\dbghelp.dll", g_game);
    wfmt(gd, MAX_PATH, L"%ls\\bin\\game.dll", g_game);
    uint32_t stamp = 0;
    HANDLE gh = g_game[0] ? CreateFileW(gd, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL) : INVALID_HANDLE_VALUE;
    if (gh != INVALID_HANDLE_VALUE) {   /* only the headers: the build stamp */
      uint8_t hd[4096]; DWORD got = 0;
      if (ReadFile(gh, hd, sizeof hd, &got, NULL) && got >= 0x40) { uint32_t pe = *(uint32_t *)(hd + 0x3c); if (pe + 12 <= got) stamp = *(uint32_t *)(hd + pe + 8); }
      CloseHandle(gh);
    }
    int o = ours(dl, "TDFMM_LOADER");
    int k = snprintf(s, sizeof s, "TDFD Extended Mod Manager setup %ls\r\ngame: %s\r\ngame.dll build stamp: %u\r\nloader (bin\\dbghelp.dll): %s\r\n"
                     "manager folder: mods\\%ls\r\ncollected %04d-%02d-%02d %02d:%02d\r\n",
                     SETUP_VERSION, game, stamp, o == 1 ? "installed" : o == 0 ? "a dbghelp.dll that isn't ours" : "not installed",
                     g_folder, st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute);
    zip_add_red(h, e, &ne, &off, "summary.txt", s, (DWORD)k);
  }
  zip_end(h, e, ne, off);
  CloseHandle(h);
  wchar_t msg[MAX_PATH + 256];
  wfmt(msg, MAX_PATH + 256, L"Saved on your desktop:\n%ls\n\nAttach it to your bug report. It holds the mod manager's logs, your mods list and settings, and the game's log; nothing else. Your Windows user folder is shown as %%USERPROFILE%%.%ls",
             zipp, got ? L"" : L"\n\n(No logs were found: has the game run with the manager yet?)");
  MessageBoxW(g_win, msg, L"TDFD Extended Mod Manager", MB_ICONINFORMATION);
}

/* ---------------------------------------------------------------- the window */
enum { ID_INSTALL = 101, ID_UNINSTALL, ID_LOGS, ID_FOLDER, ID_CLOSE };
static void refresh(void) {
  wchar_t s[1024], dl[MAX_PATH], src[MAX_PATH];
  if (!g_game[0]) { SetWindowTextW(g_text, L"The game wasn't found. Use \"Choose game folder\"."); return; }
  wfmt(dl, MAX_PATH, L"%ls\\bin\\dbghelp.dll", g_game);
  wfmt(src, MAX_PATH, L"%ls\\dbghelp.dll", g_src[0] ? g_src : g_here);
  int o = ours(dl, "TDFMM_LOADER");
  const wchar_t *state = o == -1 ? L"not installed" : o == 0 ? L"blocked: bin\\dbghelp.dll belongs to something else" :
                         same_file(dl, src) ? L"installed, up to date" : L"installed, an update is available";
  wfmt(s, 1024, L"Game: %ls\r\nMod manager: %ls%ls%ls", g_game, state,
       g_workshop ? L" (Steam Workshop item " : L"", g_workshop ? g_folder : L"");
  if (g_workshop) wcscat(s, L")");
  if (!g_placed) wcscat(s, L"\r\nThis copy isn't directly in the game's mods folder, and no Workshop copy was found: Install says what to do.");
  SetWindowTextW(g_text, s);
}
static LRESULT CALLBACK wndproc(HWND w, UINT m, WPARAM wp, LPARAM lp) {
  switch (m) {
    case WM_COMMAND:
      switch (LOWORD(wp)) {
        case ID_INSTALL: if (g_game[0] || pick()) do_install(); refresh(); return 0;
        case ID_UNINSTALL: if (g_game[0] || pick()) do_uninstall(); refresh(); return 0;
        case ID_LOGS: do_logs(); return 0;
        case ID_FOLDER: pick(); refresh(); return 0;
        case ID_CLOSE: DestroyWindow(w); return 0;
      }
      break;
    case WM_DESTROY: PostQuitMessage(0); return 0;
  }
  return DefWindowProcW(w, m, wp, lp);
}

/* sizes in 96-DPI pixels, scaled to the screen (the manifest makes the program DPI-aware, so Windows no longer blurs it
   by stretching it) */
static int g_dpi = 96;
static int S(int x) { return MulDiv(x, g_dpi, 96); }
int WINAPI wWinMain(HINSTANCE inst, HINSTANCE prev, PWSTR cmd, int show) {
  (void)prev;
  (void)show;
  GetModuleFileNameW(NULL, g_here, MAX_PATH);
  up(g_here);
  wchar_t docs[MAX_PATH];
  if (SHGetFolderPathW(NULL, CSIDL_PERSONAL, NULL, 0, docs) == S_OK) wfmt(g_user, MAX_PATH, L"%ls\\" USER_SUBDIR, docs);
  /* elevated rerun: /install <game> or /uninstall <game> (the file part only) */
  int argc;
  wchar_t **argv = CommandLineToArgvW(GetCommandLineW(), &argc);
  if (argc >= 3 && (!wcscmp(argv[1], L"/install") || !wcscmp(argv[1], L"/uninstall"))) {
    wcsncpy(g_game, argv[2], MAX_PATH - 1);
    wcscpy(g_src, g_here);
    if (argc >= 5) wcsncpy(g_src, argv[3], MAX_PATH - 1), g_workshop = !wcscmp(argv[4], L"1");   /* checked again here */
    wchar_t msg[512];
    return !wcscmp(argv[1], L"/install") ? copy_loader(msg, 512) : remove_loader(msg, 512);
  }
  (void)cmd;
  CoInitialize(NULL);
  InitCommonControls();   /* current-style buttons (the manifest asks for Common Controls 6) */
  { HDC dc = GetDC(NULL); if (dc) { g_dpi = GetDeviceCaps(dc, LOGPIXELSX); ReleaseDC(NULL, dc); } if (g_dpi < 96) g_dpi = 96; }
  g_placed = from_here() || from_workshop_here();
  if (!g_game[0] && !from_steam()) from_gog();
  if (!g_placed) g_placed = find_workshop_item();   /* the separate download */
  if (!g_folder[0]) wcscpy(g_folder, L"tdfmm_manager");
  WNDCLASSW wc = {0};
  wc.lpfnWndProc = wndproc, wc.hInstance = inst, wc.lpszClassName = L"tdfmm_setup", wc.hCursor = LoadCursor(NULL, IDC_ARROW);
  wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
  RegisterClassW(&wc);
  g_win = CreateWindowW(L"tdfmm_setup", L"TDFD Extended Mod Manager " SETUP_VERSION, WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
                        CW_USEDEFAULT, CW_USEDEFAULT, S(560), S(250), NULL, NULL, inst, NULL);
  NONCLIENTMETRICSW ncm;
  ncm.cbSize = sizeof ncm;
  HFONT f = SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof ncm, &ncm, 0) ? CreateFontIndirectW(&ncm.lfMessageFont) : NULL;
  if (!f) f = (HFONT)GetStockObject(DEFAULT_GUI_FONT);   /* Windows' own message font, at the screen's scale */
  g_text = CreateWindowW(L"STATIC", L"", WS_CHILD | WS_VISIBLE, S(16), S(12), S(520), S(74), g_win, NULL, inst, NULL);
  struct { const wchar_t *t; int id, x, y, w; } b[] = {
      {L"Install / update", ID_INSTALL, 16, 90, 160}, {L"Uninstall", ID_UNINSTALL, 186, 90, 160}, {L"Collect logs for a bug report", ID_LOGS, 356, 90, 172},
      {L"Choose game folder", ID_FOLDER, 16, 140, 160}, {L"Close", ID_CLOSE, 368, 140, 160}};
  SendMessageW(g_text, WM_SETFONT, (WPARAM)f, TRUE);
  for (size_t i = 0; i < sizeof b / sizeof b[0]; i++) {
    HWND h = CreateWindowW(L"BUTTON", b[i].t, WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, S(b[i].x), S(b[i].y), S(b[i].w), S(34), g_win, (HMENU)(intptr_t)b[i].id, inst, NULL);
    SendMessageW(h, WM_SETFONT, (WPARAM)f, TRUE);
  }
  refresh();
  ShowWindow(g_win, SW_SHOW);
  MSG msg;
  while (GetMessageW(&msg, NULL, 0, 0) > 0) { TranslateMessage(&msg); DispatchMessageW(&msg); }
  return 0;
}
