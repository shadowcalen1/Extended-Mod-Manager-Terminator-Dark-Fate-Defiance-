/* tdfmm_crash.exe (📄5.3d): started by the mod manager's loader in place of the game's BugReporter.exe when the game
   crashes (or the hidden report button is used) while mod code is loaded. The developers asked that such reports not
   reach their tracker. Shows what happened, names the module the crash was in (read from the game's minidump), lists
   the plugins that were loaded, copies the loader's log beside the dump, and offers to open the folder.
   Arguments: those the game gives BugReporter.exe: --crash -v "<version>" -d "<dump>" -l "<log>", or --report -v "<v>". */
#include <windows.h>
#include "wfmt.h"
#include <shellapi.h>
#include <shlobj.h>
#include <knownfolders.h>
#include <dbghelp.h>
#include <stdio.h>
#include <wchar.h>

#define TITLE L"TDFD Extended Mod Manager"
__attribute__((used)) static const char MARKER[] = "TDFMM_CRASH notice (mod manager, doc 5.3d)";

static BYTE *read_file(const wchar_t *p, DWORD *n) {
  HANDLE f = CreateFileW(p, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
  if (f == INVALID_HANDLE_VALUE) return NULL;
  DWORD sz = GetFileSize(f, NULL), r = 0; BYTE *b = (BYTE *)HeapAlloc(GetProcessHeap(), 0, sz + 2);
  if (b && ReadFile(f, b, sz, &r, NULL)) { b[r] = 0; b[r + 1] = 0; } else r = 0;
  CloseHandle(f); *n = r; return b;
}

/* the crash address's module, from the dump's exception and module-list streams */
static void crash_module(const wchar_t *dump, wchar_t *out, int outn, DWORD *code) {
  wcscpy(out, L"(unknown: the dump could not be read)"); *code = 0;
  DWORD n; BYTE *b = read_file(dump, &n);
  if (!b || n < sizeof(MINIDUMP_HEADER)) return;
  MINIDUMP_HEADER *h = (MINIDUMP_HEADER *)b;
  if (h->Signature != MINIDUMP_SIGNATURE || h->StreamDirectoryRva + h->NumberOfStreams * sizeof(MINIDUMP_DIRECTORY) > n) return;
  MINIDUMP_DIRECTORY *dir = (MINIDUMP_DIRECTORY *)(b + h->StreamDirectoryRva);
  ULONG64 addr = 0; int have_addr = 0; MINIDUMP_MODULE_LIST *mods = NULL;
  for (ULONG32 i = 0; i < h->NumberOfStreams; i++) {
    if (dir[i].Location.Rva + dir[i].Location.DataSize > n) continue;
    if (dir[i].StreamType == ExceptionStream && dir[i].Location.DataSize >= sizeof(MINIDUMP_EXCEPTION_STREAM)) {
      MINIDUMP_EXCEPTION_STREAM *e = (MINIDUMP_EXCEPTION_STREAM *)(b + dir[i].Location.Rva);
      addr = e->ExceptionRecord.ExceptionAddress; *code = e->ExceptionRecord.ExceptionCode; have_addr = 1;
    }
    if (dir[i].StreamType == ModuleListStream) mods = (MINIDUMP_MODULE_LIST *)(b + dir[i].Location.Rva);
  }
  if (!have_addr) { wcscpy(out, L"(unknown: no exception in the dump)"); return; }
  if (mods) for (ULONG32 i = 0; i < mods->NumberOfModules; i++) {
    MINIDUMP_MODULE *m = &mods->Modules[i];
    if ((BYTE *)(m + 1) > b + n) break;
    if (addr >= m->BaseOfImage && addr < m->BaseOfImage + m->SizeOfImage) {
      if (m->ModuleNameRva + 4 < n) {
        MINIDUMP_STRING *s = (MINIDUMP_STRING *)(b + m->ModuleNameRva);
        int len = (int)(s->Length / 2); if (len > outn - 1) len = outn - 1;
        if (m->ModuleNameRva + 4 + s->Length <= n) { memcpy(out, s->Buffer, len * 2); out[len] = 0; }
        wchar_t *base = wcsrchr(out, L'\\');
        if (base) { wchar_t tmp[MAX_PATH]; wfmt(tmp, MAX_PATH, L"%ls (+0x%llx)  [%ls]", base + 1, (unsigned long long)(addr - m->BaseOfImage), out); wcsncpy(out, tmp, outn - 1); out[outn - 1] = 0; }
      }
      return;
    }
  }
  wfmt(out, outn, L"(no module: address 0x%llx)", (unsigned long long)addr);
}

int WINAPI wWinMain(HINSTANCE hi, HINSTANCE hp, PWSTR cmd, int show) {
  (void)hi; (void)hp; (void)cmd; (void)show;
  int argc; wchar_t **argv = CommandLineToArgvW(GetCommandLineW(), &argc);
  int crash = 0, report = 0; const wchar_t *ver = L"?", *dump = NULL, *log = NULL;
  for (int i = 1; argv && i < argc; i++) {
    if (!wcscmp(argv[i], L"--crash")) crash = 1; else if (!wcscmp(argv[i], L"--report")) report = 1;
    else if (!wcscmp(argv[i], L"-v") && i + 1 < argc) ver = argv[++i];
    else if (!wcscmp(argv[i], L"-d") && i + 1 < argc) dump = argv[++i];
    else if (!wcscmp(argv[i], L"-l") && i + 1 < argc) log = argv[++i];
  }
  wchar_t user[MAX_PATH] = L"", loader_log[MAX_PATH] = L""; PWSTR docs = NULL;
  if (SHGetKnownFolderPath(&FOLDERID_Documents, 0, NULL, &docs) == S_OK) {
    wfmt(user, MAX_PATH, L"%ls\\My Games\\Terminator Dark Fate", docs); CoTaskMemFree(docs);
    wfmt(loader_log, MAX_PATH, L"%ls\\logs\\tdfmm_loader.log", user);
  }
  /* plugins that were loaded, from the loader's log */
  wchar_t plugins[2000] = L""; DWORD ln; BYTE *lt = loader_log[0] ? read_file(loader_log, &ln) : NULL;
  if (lt) {
    for (char *p = strstr((char *)lt, "plugin loaded: "); p; p = strstr(p + 1, "plugin loaded: ")) {
      char *e = strpbrk(p, "(\r\n"); int k = e ? (int)(e - p - 15) : 0; if (k <= 0 || k > 400) continue;
      wchar_t w[420]; int m = MultiByteToWideChar(CP_UTF8, 0, p + 15, k, w, 419); w[m] = 0;
      if (wcslen(plugins) + wcslen(w) + 6 < 2000) { wcscat(plugins, L"\n   "); wcscat(plugins, w); }
    }
  }
  if (!plugins[0]) wcscpy(plugins, L"\n   (see tdfmm_loader.log)");
  if (report && !crash) {
    MessageBoxW(NULL, L"The game's bug reporter is turned off while mods with code are loaded: the developers can't use "
                L"reports from modded games.\n\nTo report a bug in the game itself, start the game with mods off (hold Shift "
                L"while it starts) and reproduce it.", TITLE, MB_OK | MB_ICONINFORMATION | MB_TOPMOST);
    return 0;
  }
  wchar_t where[700]; DWORD code = 0;
  if (dump) crash_module(dump, where, 700, &code); else wcscpy(where, L"(unknown: no dump given)");
  wchar_t folder[MAX_PATH] = L"";
  if (dump) { wcsncpy(folder, dump, MAX_PATH - 1); wchar_t *s = wcsrchr(folder, L'\\'); if (s) *s = 0; }
  if (dump && loader_log[0]) { wchar_t copy[MAX_PATH]; if (wfmt(copy, MAX_PATH, L"%ls.tdfmm_loader.log", dump)) CopyFileW(loader_log, copy, FALSE); }
  if (user[0]) {   /* one line per crash in <user data>\logs\tdfmm_crashes.log */
    wchar_t lp[MAX_PATH]; wfmt(lp, MAX_PATH, L"%ls\\logs\\tdfmm_crashes.log", user);
    SYSTEMTIME t; GetLocalTime(&t); wchar_t w[1200];
    wfmt(w, 1200, L"%04d-%02d-%02d %02d:%02d:%02d game %ls, code 0x%08lx, in %ls, dump %ls\r\n", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond, ver, (unsigned long)code, where, dump ? dump : L"-");
    int n = (int)wcslen(w);
    char u[3600]; int k = WideCharToMultiByte(CP_UTF8, 0, w, n, u, sizeof u, NULL, NULL);
    HANDLE f = CreateFileW(lp, FILE_APPEND_DATA, FILE_SHARE_READ, NULL, OPEN_ALWAYS, 0, NULL);
    if (f != INVALID_HANDLE_VALUE) { DWORD wr; WriteFile(f, u, k, &wr, NULL); CloseHandle(f); }
  }
  wchar_t msg[4000];
  wfmt(msg, 4000, L"The game crashed while mods with their own code were loaded (TDFD Extended Mod Manager).\n\n"
             L"The crash report was NOT sent to the game's developers: they can't use reports from modded games. "
             L"If you think it's a bug in the game itself, start the game with mods off (hold Shift while it starts), "
             L"reproduce it, and report it then.\n\n"
             L"The crash happened in:\n   %ls\n   (exception 0x%08lx)\n\nMod plugins loaded:%ls\n\n"
             L"If it was in a mod's file, send that mod's author the crash files:\n   %ls\n\nOpen that folder now?",
             where, (unsigned long)code, plugins, folder[0] ? folder : L"(unknown)");
  if (MessageBoxW(NULL, msg, TITLE, MB_YESNO | MB_ICONERROR | MB_TOPMOST | MB_SETFOREGROUND) == IDYES && dump) {
    wchar_t args[MAX_PATH + 20]; if (wfmt(args, MAX_PATH + 20, L"/select,\"%ls\"", dump))
      ShellExecuteW(NULL, L"open", L"explorer.exe", args, NULL, SW_SHOWNORMAL);
  }
  (void)log;
  return 0;
}
