/* test_modsjson.c: the installer's mods.json edit (modsjson.h) on the game's own format */
#include <assert.h>
#include "../modsjson.h"
static const char *G = "[\n    {\n        \"enabled\": true,\n        \"folder\": \"a\"\n    },\n    {\n        \"enabled\": false,\n        \"folder\": \"tdfmm_manager\"\n    },\n    {\n        \"enabled\": true,\n        \"folder\": \"3847092745\"\n    }\n]";
int main(void) {
  size_t n; int had;
  char *o = mods_with_manager(G, "tdfmm_manager", 1, &n, &had);
  printf("%s\n---\n", o);
  assert(had && strstr(o, "[\n    {\n        \"enabled\": true,\n        \"folder\": \"tdfmm_manager\"\n    },\n    {\n        \"enabled\": true,\n        \"folder\": \"a\"") == o);
  assert(strstr(o, "3847092745") && !strstr(strstr(o, "\"tdfmm_manager\"") + 15, "tdfmm_manager"));
  char *f = mods_with_manager(o, "tdfmm_manager", 0, &n, &had);
  printf("%s\n---\n", f);
  assert(had && strstr(f, "\"folder\": \"a\"") < strstr(f, "tdfmm_manager") && strstr(f, "\"enabled\": false,\n        \"folder\": \"tdfmm_manager\""));
  char *e = mods_with_manager("[]", "tdfmm_manager", 1, &n, &had);
  printf("%s\n", e);
  assert(!had && !strcmp(e, "[\n    {\n        \"enabled\": true,\n        \"folder\": \"tdfmm_manager\"\n    }\n]"));
  assert(!mods_with_manager("{}", "x", 1, &n, &had));
  printf("PASS\n");
  return 0;
}
