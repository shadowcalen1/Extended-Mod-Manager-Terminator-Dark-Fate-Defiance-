/* redact.h - hides the player's user folders in text (Collect logs, audit 1 Dec, item 7). Plain C, no Windows calls,
   so tests/test_redact.c runs it anywhere. red_add() takes a folder as UTF-8 and the name shown instead; each folder is
   matched with \ , / and JSON's \\ as separators, ignoring ASCII case (Windows paths). */
#ifndef TDFMM_REDACT_H
#define TDFMM_REDACT_H
#include <stdlib.h>
#include <string.h>
#define NRED 6
#define RED_MAX 1100
static char g_red[NRED][RED_MAX];
static const char *g_red_to[NRED];
static int g_nred;
static int red_lower(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }
static int red_same(const char *a, const char *b, size_t n) {
  for (size_t i = 0; i < n; i++) if (red_lower((unsigned char)a[i]) != red_lower((unsigned char)b[i])) return 0;
  return 1;
}
static void red_add(const char *path, const char *to) {
  size_t n = strlen(path);
  while (n && (path[n - 1] == '\\' || path[n - 1] == '/')) n--;
  if (n < 4) return;   /* not a real folder (or a bare drive): would hide too much */
  for (int v = 0; v < 3 && g_nred < NRED; v++) {   /* separators: backslash, slash, double backslash */
    char *o = g_red[g_nred];
    size_t k = 0;
    for (size_t i = 0; i < n && k + 3 < RED_MAX; i++) {
      if (path[i] == '\\' || path[i] == '/') {
        if (v == 0) o[k++] = '\\';
        else if (v == 1) o[k++] = '/';
        else o[k++] = '\\', o[k++] = '\\';
      } else o[k++] = path[i];
    }
    o[k] = 0;
    g_red_to[g_nred++] = to;
  }
}
/* a copy of b (n bytes) with the folders replaced; *out_n its length; free() it. NULL if out of memory. */
static char *redact(const char *b, size_t n, unsigned long *out_n) {
  size_t cap = n * 2 + 64, k = 0;
  char *o = (char *)malloc(cap);
  if (!o) return NULL;
  for (size_t i = 0; i < n;) {
    int hit = -1;
    for (int r = 0; r < g_nred && hit < 0; r++) {
      size_t l = strlen(g_red[r]);
      if (i + l <= n && red_same(b + i, g_red[r], l)) hit = r;
    }
    if (hit >= 0 && k + strlen(g_red_to[hit]) < cap) {
      size_t t = strlen(g_red_to[hit]);
      memcpy(o + k, g_red_to[hit], t), k += t, i += strlen(g_red[hit]);
    } else if (k + 1 < cap) o[k++] = b[i++];
    else break;
  }
  *out_n = (unsigned long)k;
  return o;
}
#endif
