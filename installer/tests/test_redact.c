/* test_redact.c: Collect logs hides the player's user folders (redact.h, audit 1 Dec, item 7) */
#include <assert.h>
#include <stdio.h>
#include "../redact.h"
static void check(const char *in, const char *want) {
  unsigned long n = 0;
  char *o = redact(in, strlen(in), &n);
  assert(o);
  o = realloc(o, n + 1);
  o[n] = 0;
  if (strcmp(o, want)) { printf("in:   %s\nwant: %s\ngot:  %s\n", in, want, o); assert(0); }
  free(o);
}
int main(void) {
  red_add("D:\\Docs\\Caleb", "%DOCUMENTS%");   /* a moved Documents, added first as setup.c does */
  red_add("C:\\Users\\Caleb\\", "%USERPROFILE%");
  check("user data: C:\\Users\\Caleb\\Documents\\My Games\\x", "user data: %USERPROFILE%\\Documents\\My Games\\x");
  check("c:/users/CALEB/AppData/x and C:\\\\Users\\\\Caleb\\\\y", "%USERPROFILE%/AppData/x and %USERPROFILE%\\\\y");
  check("D:\\docs\\caleb\\My Games", "%DOCUMENTS%\\My Games");
  check("game E:\\Games\\Steam\\steamapps", "game E:\\Games\\Steam\\steamapps");
  check("", "");
  check("C:\\Users\\Cal", "C:\\Users\\Cal");   /* a shorter, different path stays */
  red_add("C:", "%X%");                        /* too short to be a folder: ignored */
  check("C:\\Games", "C:\\Games");
  printf("redact: all checks passed\n");
  return 0;
}
