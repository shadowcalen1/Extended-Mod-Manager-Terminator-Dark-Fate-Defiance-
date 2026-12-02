/* modsjson.h - the installer's mods.json edit, plain C (tests/test_modsjson.c runs it off Windows; 📄5.3k).
   mods.json is the game's list of mods: [ { "enabled": bool, "folder": "<name>" }, ... ], top of the list first.
   Returns a new text (malloc) with the manager's entry first and enabled (on) or last and disabled (off), every other
   entry kept as it was, in order; NULL if the text isn't a list. *had: the manager had an entry. */
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
static char *mods_with_manager(const char *t, const char *folder, int on, size_t *len, int *had) {
  const char *lb = strchr(t, '[');
  if (!lb) return NULL;
  size_t tn = strlen(t), cap = tn + strlen(folder) + 256, n = 0, rn = 0;
  char *o = (char *)malloc(cap), *rest = (char *)malloc(tn + 16);
  char want[600];
  snprintf(want, sizeof want, "\"%s\"", folder);
  *had = 0;
  for (const char *q = lb + 1; (q = strchr(q, '{')); ) {
    const char *e = strchr(q, '}');
    if (!e) break;
    int mine = 0;
    for (const char *f = q; f < e; f++)
      if (!strncmp(f, "\"folder\"", 8)) {
        const char *v = strchr(f + 8, '"');
        if (v && v < e && !strncmp(v, want, strlen(want))) mine = 1;
        break;
      }
    if (mine) *had = 1;
    else {
      if (rn) memcpy(rest + rn, ",\n    ", 6), rn += 6;
      memcpy(rest + rn, q, (size_t)(e + 1 - q)), rn += (size_t)(e + 1 - q);
    }
    q = e + 1;
  }
  char me[700];
  int ml = snprintf(me, sizeof me, "{\n        \"enabled\": %s,\n        \"folder\": \"%s\"\n    }", on ? "true" : "false", folder);
  memcpy(o + n, "[\n    ", 6), n += 6;
  if (on) { memcpy(o + n, me, (size_t)ml), n += (size_t)ml; if (rn) memcpy(o + n, ",\n    ", 6), n += 6; }
  memcpy(o + n, rest, rn), n += rn;
  if (!on) { if (rn) memcpy(o + n, ",\n    ", 6), n += 6; memcpy(o + n, me, (size_t)ml), n += (size_t)ml; }
  memcpy(o + n, "\n]", 2), n += 2;
  o[n] = 0;
  free(rest);
  *len = n;
  return o;
}
