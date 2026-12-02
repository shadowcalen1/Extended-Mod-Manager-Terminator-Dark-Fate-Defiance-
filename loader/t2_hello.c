/* T2 test plugin (📄5.3e): says hello through the loader's log; Ctrl+Alt+F12 crashes the game inside this DLL, to test
   that the crash report goes to the mod manager's notice (not to the developers) and that the notice names this file. */
#include <windows.h>
#include <stdio.h>
#include "tdfmm.h"
static const tdfmm_host *g_host;
static DWORD WINAPI watch(LPVOID p) {
  (void)p;
  for (;;) {
    if ((GetAsyncKeyState(VK_CONTROL) & 0x8000) && (GetAsyncKeyState(VK_MENU) & 0x8000) && (GetAsyncKeyState(VK_F12) & 0x8000)) {
      g_host->log(g_host, "Ctrl+Alt+F12: crashing on purpose (T2)");
      *(volatile int *)(uintptr_t)8 = 1;   /* access violation inside t2_hello.dll */
    }
    Sleep(50);
  }
  return 0;
}
__declspec(dllexport) int tdfmm_plugin_load(const tdfmm_host *host) {
  g_host = host;
  char line[600]; _snprintf(line, sizeof line, "hello from the T2 test plugin: ABI %u, host size %u, game build %u; Ctrl+Alt+F12 crashes the game on purpose",
                            host->abi, host->size, host->game_build);
  host->log(host, line);
  HANDLE t = CreateThread(NULL, 0, watch, NULL, 0, NULL); if (t) CloseHandle(t);
  return 0;
}
BOOL WINAPI DllMain(HINSTANCE h, DWORD r, LPVOID p) { (void)h; (void)r; (void)p; return TRUE; }
