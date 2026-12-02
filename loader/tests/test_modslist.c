/* test_modslist.c: the loader's mods.json reader (modslist.h, audit 1 Dec) */
#include <assert.h>
#include <stdio.h>
#include "../modslist.h"
static char got[1024];
static void add(void *ctx, const char *f, int on) { (void)ctx; size_t l = strlen(got); snprintf(got + l, sizeof got - l, "%s%s=%d", l ? "," : "", f, on); }
static void check(const char *json, int want_n, const char *want) {
  got[0] = 0;
  int n = modslist_parse(json, add, NULL);
  if (n != want_n || strcmp(got, want)) { printf("json: %s\nwant %d [%s]\ngot  %d [%s]\n", json, want_n, want, n, got); assert(0); }
}
int main(void) {
  /* the game's own format */
  check("[\n    {\n        \"enabled\": true,\n        \"folder\": \"tdfmm_manager\"\n    },\n    {\n        \"enabled\": false,\n"
        "        \"folder\": \"3847092745\"\n    }\n]", 2, "tdfmm_manager=1,3847092745=0");
  check("[]", 0, "");
  check("\xef\xbb\xbf[{\"folder\":\"a\",\"enabled\":true}]", 1, "a=1");                      /* BOM, other key order */
  check("[{\"enabled\": true, \"folder\": \"we{ir}d \\\"name\\\"\"}]", 1, "we{ir}d \"name\"=1");  /* braces, quotes */
  check("[{\"enabled\": true, \"folder\": \"caf\\u00e9\"}]", 1, "caf\xc3\xa9=1");             /* \\u escape */
  check("[{\"enabled\": true, \"extra\": {\"x\": [1, \"}\"]}, \"folder\": \"b\"}]", 1, "b=1");   /* unknown nested */
  check("[{\"enabled\": true}]", 0, "");                                                        /* no folder */
  check("{\"folder\": \"a\"}", -1, "");                                                         /* not a list */
  check("[{\"enabled\": true, \"folder\": \"a\"}, {\"folder\": ", -1, "a=1");                   /* cut off */
  printf("modslist: all checks passed\n");
  return 0;
}
