/* modslist.h - reads the game's mods.json ([{"enabled": true, "folder": "name"}, ...], top of the list first) for the
   loader. Plain C, no Windows calls, so loader/tests/test_modslist.c runs it anywhere (audit 1 Dec). Strings are
   read as JSON strings (escapes, braces or quotes inside a name are fine); unknown keys and values are skipped. */
#ifndef TDFMM_MODSLIST_H
#define TDFMM_MODSLIST_H
#include <stddef.h>
#include <string.h>

static const char *ml_ws(const char *p) { while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++; return p; }
static int ml_hex(char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; }
/* a JSON string at p ('"') into out (UTF-8, cut to n - 1 bytes); returns the character after it, or NULL */
static const char *ml_str(const char *p, char *out, size_t n) {
  size_t k = 0;
  if (*p != '"') return NULL;
  for (p++; *p && *p != '"'; p++) {
    unsigned c = (unsigned char)*p;
    if (c == '\\') {
      p++;
      switch (*p) {
        case 'n': c = '\n'; break;
        case 't': c = '\t'; break;
        case 'r': c = '\r'; break;
        case 'b': c = '\b'; break;
        case 'f': c = '\f'; break;
        case 'u': {
          int h[4];
          for (int i = 0; i < 4; i++) if ((h[i] = ml_hex(p[1 + i])) < 0) return NULL;
          c = (unsigned)(h[0] << 12 | h[1] << 8 | h[2] << 4 | h[3]);
          p += 4;
          if (c >= 0xd800 && c < 0xdc00 && p[1] == '\\' && p[2] == 'u') {   /* a surrogate pair */
            int l[4], ok = 1;
            for (int i = 0; i < 4; i++) if ((l[i] = ml_hex(p[3 + i])) < 0) ok = 0;
            unsigned lo = ok ? (unsigned)(l[0] << 12 | l[1] << 8 | l[2] << 4 | l[3]) : 0;
            if (ok && lo >= 0xdc00 && lo < 0xe000) c = 0x10000 + ((c - 0xd800) << 10) + (lo - 0xdc00), p += 6;
          }
          /* as UTF-8 */
          char u[4]; int m = 0;
          if (c < 0x80) u[m++] = (char)c;
          else if (c < 0x800) u[m++] = (char)(0xc0 | c >> 6), u[m++] = (char)(0x80 | (c & 0x3f));
          else if (c < 0x10000) u[m++] = (char)(0xe0 | c >> 12), u[m++] = (char)(0x80 | ((c >> 6) & 0x3f)), u[m++] = (char)(0x80 | (c & 0x3f));
          else u[m++] = (char)(0xf0 | c >> 18), u[m++] = (char)(0x80 | ((c >> 12) & 0x3f)), u[m++] = (char)(0x80 | ((c >> 6) & 0x3f)), u[m++] = (char)(0x80 | (c & 0x3f));
          for (int i = 0; i < m; i++) if (k + 1 < n) out[k++] = u[i];
          continue;
        }
        case 0: return NULL;
        default: c = (unsigned char)*p; break;   /* \" \\ \/ */
      }
    }
    if (k + 1 < n) out[k++] = (char)c;
  }
  if (n) out[k] = 0;
  return *p == '"' ? p + 1 : NULL;
}
/* skips any JSON value; returns the character after it, or NULL */
static const char *ml_skip(const char *p) {
  char tmp[2];
  p = ml_ws(p);
  if (*p == '"') return ml_str(p, tmp, sizeof tmp);
  if (*p == '{' || *p == '[') {
    int d = 0;
    while (*p) {
      if (*p == '"') { p = ml_str(p, tmp, sizeof tmp); if (!p) return NULL; continue; }
      if (*p == '{' || *p == '[') d++;
      else if ((*p == '}' || *p == ']') && --d == 0) return p + 1;
      p++;
    }
    return NULL;
  }
  while (*p && *p != ',' && *p != '}' && *p != ']') p++;
  return p;
}
/* calls fn(ctx, folder, enabled) for each entry with a folder, in list order; returns the number of entries, or -1 if
   the text isn't a JSON list of objects */
static int modslist_parse(const char *t, void (*fn)(void *ctx, const char *folder, int enabled), void *ctx) {
  const char *p = ml_ws(t);
  if ((unsigned char)p[0] == 0xef && (unsigned char)p[1] == 0xbb && (unsigned char)p[2] == 0xbf) p = ml_ws(p + 3);   /* BOM */
  if (*p != '[') return -1;
  p = ml_ws(p + 1);
  int n = 0;
  if (*p == ']') return 0;
  for (;;) {
    if (*p != '{') return -1;
    p = ml_ws(p + 1);
    char folder[600] = "";
    int enabled = 0;
    while (*p == '"') {
      char key[32];
      p = ml_str(p, key, sizeof key);
      if (!p) return -1;
      p = ml_ws(p);
      if (*p != ':') return -1;
      p = ml_ws(p + 1);
      if (!strcmp(key, "folder") && *p == '"') p = ml_str(p, folder, sizeof folder);
      else if (!strcmp(key, "enabled")) { enabled = !strncmp(p, "true", 4); p = ml_skip(p); }
      else p = ml_skip(p);
      if (!p) return -1;
      p = ml_ws(p);
      if (*p == ',') p = ml_ws(p + 1);
    }
    if (*p != '}') return -1;
    if (folder[0]) { fn(ctx, folder, enabled); n++; }
    p = ml_ws(p + 1);
    if (*p == ',') { p = ml_ws(p + 1); continue; }
    if (*p == ']') return n;
    return -1;
  }
}
#endif
