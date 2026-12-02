/* T2 test plugin (📄5.3e): crashes while the loader is loading it, to test the crash sentinel (next start: blocked,
   with a notice) and that this crash too goes to the mod manager's notice. */
#include <windows.h>
#include "tdfmm.h"
__declspec(dllexport) int tdfmm_plugin_load(const tdfmm_host *host) {
  host->log(host, "crashing during load on purpose (T2)");
  *(volatile int *)(uintptr_t)8 = 1;
  return 0;
}
BOOL WINAPI DllMain(HINSTANCE h, DWORD r, LPVOID p) { (void)h; (void)r; (void)p; return TRUE; }
