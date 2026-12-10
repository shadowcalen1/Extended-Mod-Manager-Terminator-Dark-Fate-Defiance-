/* ui.c - the load type in the game's MODS menu, part of the core (📄5.3j; findings 📄5.3h, saving and restart
   📄5.3i). Moved here from the T4/T5 probe (ModManager\probes\t4\t4_dropdown.c, version l), then simplified
   (user, 1 Dec): drop-downs in the list's rows can't follow the scroll bar (the game draws window widgets only where
   the layout puts them, and a list's rows take no clicks), so:
   - Under ENABLE/DISABLE: one drop-down ("tdfmm_load_type", added to the window layout by ui_layouts.cpp, which the
     core writes into the composite) sets the selected mod's load type.
   - In the list: each enabled mod's ENABLED label (the row's own "enabled_image" text) says its load type instead.
     The composite and the manager have none (no drop-down, ENABLED as usual).
   - Load types: shown from <user data>\mods\tdfmm.json, else the mod's mod.json "tdfmm" default, else Replace (the
     engine's default, user 2 Dec);
     saved there only when the game keeps its own changes (BACK with nothing to restart for, or "yes" in the restart
     dialog); "no" puts them back. A change to an enabled mod makes BACK ask to restart (the merge runs at the start).
   - Addresses: found by resolve.c (patterns, RTTI), never fixed; any miss and all this stays off. */
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "../loader/tdfmm.h"
#include "../loader/wfmt.h"
#include "resolve.h"
#include "types_json.h"

static const tdfmm_host *H;
static uint8_t *G;  /* game.dll base */

static void logf_(const char *fmt, ...) {
  char b[1024];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(b, sizeof b, fmt, ap);
  va_end(ap);
  if (H && H->log) H->log(H, b);
}

/* ---- what the code calls in game.dll, as RVAs, set by ui_start from resolve_ui (resolve.c); names as in 📄5.3h */
static uint32_t RVA_ROW_UPDATE, RVA_CALLSITE, RVA_FIND_CHILD, RVA_COMBO_ADD, RVA_LIST_SELECT, RVA_LIST_TEXT,
    RVA_EDIT_SETTEXT, RVA_COMBO_CONNECT, RVA_COMBO_VTABLE, RVA_SET_TEXT, RVA_ADD_LISTENER, RVA_BUTTON_REDRAW, RVA_ROW_VTABLE, RVA_SEL_FUNCTOR_VT,
    RVA_SEL_CALL, RVA_RESTORE_SEL, RVA_RESTORE_CALLSITE, RVA_WIN_CLICK, RVA_ASK_VTABLE, RVA_ASK_CALL,
    RVA_WINDOW_VTABLE;
/* offsets read out of the game's own code by resolve_ui (they moved between builds: enabled +0x84 on 1.09.1220,
   +0xa4 on 1.09.1231) */
static uint32_t OFF_BACK, OFF_RECS, OFF_ENABLED, OFF_INDEX;
static int CLICK_SLOT;

/* MSVC std::string (x64): 16-byte buffer or pointer, size, capacity; short strings (< 16) live inline */
typedef struct { union { char buf[16]; char *ptr; } u; size_t size, cap; } msvc_string;
/* a string the game only reads (a const reference): short ones inline, longer ones point at our own text
   (T4b: "tdfmm_load_type_text" is 20 characters; truncating it to 15 made the search miss) */
static void sso(msvc_string *s, const char *t) {
  memset(s, 0, sizeof *s);
  size_t n = strlen(t);
  if (n < 16) { memcpy(s->u.buf, t, n); s->cap = 15; }
  else { s->u.ptr = (char *)t; s->cap = n; }
  s->size = n;
}
static const char *str_of(const msvc_string *s) { return s->cap >= 16 ? s->u.ptr : s->u.buf; }

typedef void (*row_update_fn)(void *row);
typedef void *(*find_child_fn)(void *widget, const msvc_string *name);
typedef void (*combo_add_fn)(void *combo, const msvc_string *text);
typedef void (*list_select_fn)(void *list, size_t i);
typedef void *(*list_text_fn)(void *list, size_t i);
typedef void (*edit_settext_fn)(void *edit, void *text);
typedef void *(*connect_fn)(void *signal, void *connection, void *function, void *tracker);
typedef void (*set_text_fn)(void *text, const msvc_string *s);
typedef void (*add_listener_fn)(void *button, void *listener);
typedef void (*sel_call_fn)(void *self, void *a, void *b, void *c);
typedef void *(*list_item_fn)(void *list, size_t i);

/* the main drop-down (user, 4 Dec): the three load types and the Add new content only preset; Custom is shown (the
   drop-down's text, nothing selected) when ADVANCED sets anything else, never picked. Load type numbers (tdfmm.json):
   0 merge, 1 append, 2 replace. */
static const char *MAIN_NAMES[] = {"Merge", "Add only", "Add new content", "Replace", "Custom"};
#define MAIN_N 5        /* Custom (user, 5 Dec: the drop-down keeps it): picking it opens ADVANCED */
#define MAIN_CUSTOM 4
static const char *ROW_NAMES[] = {"Merge", "Add only", "Add new", "Replace", "Custom"};   /* the list row's label */
static const char *CLASS_MODES[TJ_MODES] = {"Merge", "Add only", "Replace", "Off", "Add new items", "Combine (experimental)"};
/* the presets (user, 5 Dec: the base load types are presets too): Mod default resets to the author's load type;
   Custom is what any class change gives, and picking it changes nothing */
static const char *PRESET_NAMES[] = {"Mod default", "Merge", "Add only", "Add new content", "Replace", "Combine (experimental)", "Custom"};
#define PRESET_N 7
#define PRESET_COMBINE 5   /* tdfmm.json preset 3, "combine": campaign and maps combined (📄5.3m §5) */
#define PRESET_CUSTOM 6
#define MODE_DEFAULT 2   /* Replace: as without the manager, until the player picks Merge or Add only (user, 2 Dec) */

/* ---- load types saved in <user data>\mods\tdfmm.json, the file the merge engine reads (📄5.3f):
   { "<mod folder>": { "mode": "merge" | "append" | "replace", ... }, ... }. A mod without an entry shows its author's
   default (its mod.json "tdfmm": { "mode": ... }), else Replace. Read and written through the engine's JSON code
   (types_json.cpp); a save keeps anything else in the file (e.g. per-file "files" overrides). */
#define MAXMODS 512
/* adv: the advanced mode's settings (📄5.3m): preset (-1 none = the mod's default), a load type per class (-1 not
   set), allow_remove (-1 not set = allowed, 0 not allowed); open_adv what they were when the window opened */
typedef struct { int preset, cls[TJ_CLASSES], rm, off; tj_custom c; } adv_t;   /* c: the custom setup kept for Custom */   /* off: Run in, the modes it doesn't run in (tj bits) */
static struct { char folder[128]; int mode, open_mode, user; adv_t adv, open_adv; } g_modes[MAXMODS];
static void adv_clear(adv_t *a) { a->preset = -1, a->rm = -1, a->off = 0; for (int k = 0; k < TJ_CLASSES; k++) a->cls[k] = -1; }
static int g_nmodes;
static void types_path(wchar_t *out, size_t n) { wfmt(out, n, L"%ls\\mods\\tdfmm.json", H->user_dir); }
static int find_mode(const char *f) {
  for (int i = 0; i < g_nmodes; i++) if (!_stricmp(g_modes[i].folder, f)) return i;   // folder names ignore case
  return -1;
}
static int add_mode(const char *f, int m, int user) {
  if (g_nmodes >= MAXMODS) return -1;
  snprintf(g_modes[g_nmodes].folder, 128, "%s", f);
  g_modes[g_nmodes].mode = g_modes[g_nmodes].open_mode = m, g_modes[g_nmodes].user = user;
  adv_clear(&g_modes[g_nmodes].adv), adv_clear(&g_modes[g_nmodes].open_adv);
  g_modes[g_nmodes].adv.c.has = g_modes[g_nmodes].open_adv.c.has = 0;
  return g_nmodes++;
}
static void got_type(void *ctx, const char *f, int m) {
  int *count = (int *)ctx;
  if (find_mode(f) < 0 && add_mode(f, m, 1) >= 0) ++*count;
}
static int mode_of(const char *f);
static void got_adv(void *ctx, const char *f, int preset, const int *cls, int rm, int off, const tj_custom *c) {
  (void)ctx;
  int i = find_mode(f);
  if (i < 0) { mode_of(f); i = find_mode(f); }
  if (i < 0) return;
  g_modes[i].adv.preset = preset, g_modes[i].adv.rm = rm, g_modes[i].adv.off = off, g_modes[i].adv.c = *c;
  for (int k = 0; k < TJ_CLASSES; k++) g_modes[i].adv.cls[k] = cls[k];
  g_modes[i].open_adv = g_modes[i].adv;
}
static void load_types(void) {   /* at plugin load: the player's saved picks */
  wchar_t p[1024];
  int count = 0;
  types_path(p, 1024);
  int r = tj_load(p, got_type, &count);
  if (r == -1) logf_("drop-downs: no tdfmm.json yet: every mod shows its author's load type, else Replace");
  else if (r == -2) logf_("drop-downs: tdfmm.json is not a JSON object: ignored (it will be kept as tdfmm.json.bad at the first save)");
  else logf_("drop-downs: tdfmm.json: %d saved load type%s", count, count == 1 ? "" : "s");
  if (r >= 0) {
    int na = tj_load_adv(p, got_adv, NULL);
    if (na > 0) logf_("advanced: tdfmm.json: %d mod%s with advanced settings", na, na == 1 ? "" : "s");
  }
}
static void save_type(const char *f, int m) {   /* one pick into tdfmm.json, keeping the rest of the file */
  wchar_t p[1024];
  types_path(p, 1024);
  int r = tj_save(p, f, m);
  if (r == 2) logf_("drop-downs: tdfmm.json couldn't be read as a JSON object: moved to tdfmm.json.bad, a new one started");
  if (r) logf_("drop-downs: tdfmm.json: %s = %s (saved)", f, tj_mode_key(m));
  else logf_("drop-downs: tdfmm.json: can't write it: %s = %s kept for this session only", f, tj_mode_key(m));
}
static int mode_of(const char *f) {
  int i = find_mode(f);
  if (i < 0) {
    int a = tj_author_mode(H->game_dir, f);
    if (a >= 0) logf_("drop-downs: %s: its author's load type is %s (mod.json)", f, tj_mode_key(a));
    i = add_mode(f, a >= 0 ? a : MODE_DEFAULT, 0);
    if (i < 0) return MODE_DEFAULT;
  }
  return g_modes[i].mode;
}
static adv_t *adv_of(const char *f) {
  int i = find_mode(f);
  if (i < 0) { mode_of(f); i = find_mode(f); }
  return i < 0 ? NULL : &g_modes[i].adv;
}
static int adv_custom(const adv_t *a) {   /* a preset other than the mod's default, or any class set */
  if (!a) return 0;
  if (a->preset > 0) return 1;
  for (int k = 0; k < TJ_CLASSES; k++) if (a->cls[k] >= 0) return 1;
  return 0;
}
static int adv_classes_set(const adv_t *a) { int n = 0; if (a) for (int k = 0; k < TJ_CLASSES; k++) n += a->cls[k] >= 0; return n; }
static int mode_of(const char *f);
static void set_mode(const char *f, int m);
/* Custom (user, 5 Dec): picking a preset or a load type keeps the mod's custom setup (its classes, over its preset or
   load type); picking Custom brings it back. Nothing kept: Custom changes nothing. */
static void adv_keep(const char *f, adv_t *a) {
  if (!a || (!adv_classes_set(a) && a->preset < 2)) return;   /* classes set, or a preset beyond the main drop-down's */
  a->c.has = 1, a->c.preset = a->preset, a->c.mode = mode_of(f);
  for (int k = 0; k < TJ_CLASSES; k++) a->c.classes[k] = a->cls[k];
}
static int adv_back_to_custom(const char *f, adv_t *a) {
  if (!a || !a->c.has || adv_classes_set(a) || a->preset >= 2) return 0;
  a->preset = a->c.preset;
  for (int k = 0; k < TJ_CLASSES; k++) a->cls[k] = a->c.classes[k];
  if (a->c.mode >= 0) set_mode(f, a->c.mode);
  logf_("advanced: %s: back to its custom setup", f);
  return 1;
}
static int main_index(const char *f) {   /* the main drop-down's entry for mod f, MAIN_CUSTOM for Custom */
  adv_t *a = adv_of(f);
  if (a && (adv_classes_set(a) || a->preset >= 2)) return MAIN_CUSTOM;
  if (a && a->preset == 1) return 2;
  int m = mode_of(f);
  return m == 2 ? 3 : m;
}
static int adv_differs(const adv_t *a, const adv_t *b) {
  if (a->preset != b->preset || a->rm != b->rm || a->off != b->off || memcmp(&a->c, &b->c, sizeof a->c)) return 1;
  for (int k = 0; k < TJ_CLASSES; k++) if (a->cls[k] != b->cls[k]) return 1;
  return 0;
}
/* a pick is pending until the window closes the way the game keeps its own changes (T5: "No" kept it):
   BACK with nothing to restart for, or "yes" in the restart dialog, saves it; "no", or the window going away
   otherwise, puts back the type it had when the window opened. */
static void set_mode(const char *f, int m) {
  int i = find_mode(f);
  if (i < 0) { mode_of(f); i = find_mode(f); }
  if (i < 0) return;
  g_modes[i].mode = m;
}
static void types_opened(void) {   /* the MODS window opened: what a restart is measured against */
  for (int i = 0; i < g_nmodes; i++) g_modes[i].open_mode = g_modes[i].mode, g_modes[i].open_adv = g_modes[i].adv;
}
static void save_adv(int i) {
  wchar_t p[1024];
  types_path(p, 1024);
  adv_t *a = &g_modes[i].adv;
  int r = tj_save_adv(p, g_modes[i].folder, a->preset, a->cls, a->rm, a->off, &a->c);
  logf_("advanced: tdfmm.json: %s: preset %s, %s, removals %s (%s)", g_modes[i].folder, a->preset >= 0 ? tj_preset_key(a->preset) : "none",
        adv_custom(a) ? "classes set" : "no classes set", a->rm == 0 ? "not allowed" : "allowed", r ? "saved" : "can't write: kept for this session");
}
static int types_commit(void) {
  int k = 0;
  for (int i = 0; i < g_nmodes; i++) {
    if (g_modes[i].mode != g_modes[i].open_mode) save_type(g_modes[i].folder, g_modes[i].mode), g_modes[i].open_mode = g_modes[i].mode, g_modes[i].user = 1, k++;
    if (adv_differs(&g_modes[i].adv, &g_modes[i].open_adv)) save_adv(i), g_modes[i].open_adv = g_modes[i].adv, k++;
  }
  return k;
}
static int types_discard(void) {
  int k = 0;
  for (int i = 0; i < g_nmodes; i++)
    if (g_modes[i].mode != g_modes[i].open_mode || adv_differs(&g_modes[i].adv, &g_modes[i].open_adv)) {
      logf_("drop-downs: load type of %s back to %s (not saved)", g_modes[i].folder, tj_mode_key(g_modes[i].open_mode));
      g_modes[i].mode = g_modes[i].open_mode, g_modes[i].adv = g_modes[i].open_adv, k++;
    }
  return k;
}

static void *find_child(void *w, const char *name) {
  if (!w) return NULL;
  msvc_string n;
  sso(&n, name);
  return ((find_child_fn)(G + RVA_FIND_CHILD))(w, &n);
}
static void set_text(void *text, const char *t) {
  msvc_string s;
  sso(&s, t);
  ((set_text_fn)(G + RVA_SET_TEXT))(text, &s);
}
/* the mod record's folder name: a std::string whose offset is found at run time, as the one string field equal to a
   folder in mods.json (+0x00 on 1.09.1231; the record's layout changes between builds) */
static int g_folder_off = -1;
static char g_folders[4096];   /* mods.json's folder names, NUL-separated, a second NUL at the end */
static int readable(const void *p, size_t n) {
  MEMORY_BASIC_INFORMATION mi;
  if (!VirtualQuery(p, &mi, sizeof mi) || mi.State != MEM_COMMIT || (mi.Protect & (PAGE_NOACCESS | PAGE_GUARD))) return 0;
  return (const uint8_t *)p + n <= (const uint8_t *)mi.BaseAddress + mi.RegionSize;
}
/* ---- checks before touching the game's objects (audit 1 Dec). Some offsets here are fixed numbers (window +0x120 root,
   +0x160 list; list +0x308 selection; row +0x1a0 record, +0x1b8 root; combo +0x1a0..+0x1d0): the same in every build
   checked (1.09.1220, 1.09.1231), but not read out of the game's code. So each object is checked before use, ours by
   its exact vtable, the others by pointing at a vtable inside game.dll, and the first mismatch switches the drop-downs
   off for the session (every hook then passes straight through) instead of reading the wrong memory. */
static int g_off;
static size_t g_image_size;
static int in_image(const void *p) { return (const uint8_t *)p >= G && (const uint8_t *)p < G + g_image_size; }
static int is_obj(const void *o, size_t size) { return o && readable(o, size) && in_image(*(void *const *)o); }
static int is_class(const void *o, uint32_t vt_rva, size_t size) { return o && readable(o, size) && *(void *const *)o == (void *)(G + vt_rva); }
static int mismatch(const char *what) {
  if (!g_off) logf_("drop-downs: %s isn't as expected in this game build: off for this session (merging is not affected)", what);
  g_off = 1;
  return 0;
}

static int str_at(uint8_t *rec, int off, char *out, size_t n) {
  msvc_string *s = (msvc_string *)(rec + off);
  if (s->size == 0 || s->size >= 120 || s->cap < s->size || s->cap < 15) return 0;
  const char *p = str_of(s);
  if (s->cap >= 16 && !readable(p, s->size)) return 0;
  for (size_t i = 0; i < s->size; i++) if ((unsigned char)p[i] < 32) return 0;
  snprintf(out, n, "%.*s", (int)s->size, p);
  return 1;
}
static void load_folders(void) {
  wchar_t p[1024];
  wfmt(p, 1024, L"%ls\\mods\\mods.json", H->user_dir);
  tj_folders(p, g_folders, sizeof g_folders);
}
static int is_folder(const char *f) {
  for (const char *q = g_folders; *q; q += strlen(q) + 1) if (!_stricmp(q, f)) return 1;
  return 0;
}
static void folder_of(uint8_t *rec, char *out, size_t n) {
  out[0] = 0;
  if (!rec) return;
  if (!readable(rec, OFF_INDEX + 8)) { mismatch("a mod record"); return; }
  if (g_folder_off < 0) {
    if (!g_folders[0]) load_folders();
    for (int off = 0; off + 0x20 <= (int)OFF_INDEX && g_folder_off < 0; off += 8)   /* the strings come before the place */
      if (str_at(rec, off, out, n) && is_folder(out)) g_folder_off = off;
    if (g_folder_off < 0) { out[0] = 0; return; }   /* try again with the next record */
    logf_("drop-downs: a mod record's folder name is at +0x%x", g_folder_off);
  }
  if (!str_at(rec, g_folder_off, out, n)) out[0] = 0;
}

/* the manager's own entry has no load type: no drop-down, no text */
static char g_manager_folder[128];
static int has_type(const char *f) { return f[0] && strcmp(f, g_manager_folder); }
typedef void (*set_visible_fn)(void *widget, char v);       /* widget vtable slot 9 */
static void set_visible(void *w, int v) {   /* only on a change (visible flag at +0x5b) */
  if (((uint8_t *)w)[0x5b] != (v != 0)) ((set_visible_fn)(*(void ***)w)[9])(w, (char)(v != 0));
}

/* the row's own ENABLED label (ModListItem.txt "enabled_image", a text widget the game shows only for enabled mods)
   says the mod's load type instead (user, 1 Dec); the composite and the manager keep ENABLED */
static void row_show(void *row) {
  uint8_t *r = (uint8_t *)row;
  if (g_off) return;
  if (!is_class(r, RVA_ROW_VTABLE, 0x1c0)) { mismatch("a MODS list row"); return; }
  void *root = *(void **)(r + 0x1b8);
  if (!is_obj(root, 0x160)) { mismatch("a MODS list row's widgets"); return; }
  void *t = find_child(root, "enabled_image");
  if (t && !is_obj(t, 0x160)) { mismatch("a row's ENABLED label"); return; }
  char f[128];
  folder_of(*(uint8_t **)(r + 0x1a0), f, sizeof f);
  if (t && has_type(f) && !g_off) set_text(t, ROW_NAMES[main_index(f)]);
}

/* ---- the drop-down's handler: an MSVC std::function implementation (vtable + one captured pointer, the window).
   Slots as the game's own handlers (e.g. game.dll vtable 0x521710): copy, move, call, target type, delete, get. */
typedef struct fn_impl { void **vt; void *window; } fn_impl;
static void *fi_copy(fn_impl *self, fn_impl *where) { where->vt = self->vt; where->window = self->window; return where; }
static void fi_call(fn_impl *self, void *a1, size_t *index);
static const void *fi_type(fn_impl *self) { (void)self; static const char ti[32] = "tdfmm_load_type_handler"; return ti; }
static void fi_delete(fn_impl *self, char dealloc) { (void)self; (void)dealloc; /* stored inline: nothing to free */ }
static void *fi_get(fn_impl *self) { return &self->window; }
static void *FI_VT[6] = {(void *)fi_copy, (void *)fi_copy, (void *)fi_call, (void *)fi_type, (void *)fi_delete, (void *)fi_get};
static void *g_handles[256][2];  /* connection handles we keep (dropping them would disconnect) */
static int g_nhandles;

/* the selected row of the MODS window (list at window+0x160, selected index at list+0x308, item = list vslot 0xb8) */
static void *selected_row(void *window) {
  if (g_off || !is_obj(window, 0x180)) return g_off ? NULL : (mismatch("the MODS window"), NULL);
  uint8_t *list = *(uint8_t **)((uint8_t *)window + 0x160);
  if (!list) return NULL;
  if (!is_obj(list, 0x310)) { mismatch("the MODS list"); return NULL; }
  size_t idx = *(size_t *)(list + 0x308);
  void *item = ((list_item_fn)(*(void ***)list)[0xb8 / 8])(list, idx);
  if (!item || *(void **)item != (void *)(G + RVA_ROW_VTABLE)) return NULL;
  return item;
}

static void on_selection(void *window);
static void adv_refresh(void *window);
static void adv_summary(void *window, const char *f);
static void adv_open(void *window);
static void fi_call(fn_impl *self, void *a1, size_t *index) {
  (void)a1;
  size_t i = index ? *index : 99;
  void *row = selected_row(self->window);
  char f[128] = "";
  if (row) folder_of(*(uint8_t **)((uint8_t *)row + 0x1a0), f, sizeof f);
  if (!f[0] || i >= MAIN_N) { logf_("drop-downs: drop-down changed to index %llu, but no mod is selected", (unsigned long long)i); return; }
  adv_t *a = adv_of(f);
  if (i == MAIN_CUSTOM) {   /* Custom: the mod's kept custom setup, if it has one */
    if (!adv_back_to_custom(f, a)) logf_("drop-downs: %s: no custom setup to go back to (set classes in ADVANCED)", f);
    row_show(row);
    adv_summary(self->window, f);
    return;
  }
  adv_keep(f, a);
  int rm = a ? a->rm : -1, off = a ? a->off : 0;   /* removals and Run in stay */
  if (a) { if (adv_custom(a)) logf_("advanced: %s: classes and preset cleared by the load type", f); adv_clear(a); a->rm = rm, a->off = off; }
  if (i == 2) { if (a) a->preset = 1; }    /* Add new content: the preset, over the mod's load type */
  else set_mode(f, i == 3 ? 2 : (int)i);
  row_show(row);
  adv_summary(self->window, f);
  logf_("drop-downs: load type of %s set to %s", f, MAIN_NAMES[i]);
}

static void combo_select(uint8_t *c, size_t sel) {
  void *list = *(void **)(c + 0x1b0), *edit = *(void **)(c + 0x1a0);
  if (!list) return;
  if (!is_obj(list, 0x1d0) || (edit && !is_obj(edit, 8))) { mismatch("the drop-down's parts"); return; }
  *(size_t *)(c + 0x1c8) = sel;
  ((list_select_fn)(G + RVA_LIST_SELECT))(list, sel);
  void *txt = ((list_text_fn)(G + RVA_LIST_TEXT))(list, sel);
  if (edit && txt) ((edit_settext_fn)(G + RVA_EDIT_SETTEXT))(edit, txt);
}
/* text in the drop-down with nothing selected (index -1, as the game's own clear): any pick then signals a change */
static void combo_text(uint8_t *c, const char *t) {
  void *edit = *(void **)(c + 0x1a0);
  if (!edit || !is_obj(edit, 8)) return;
  *(size_t *)(c + 0x1c8) = (size_t)-1;
  msvc_string s;
  sso(&s, t);
  ((edit_settext_fn)(G + RVA_EDIT_SETTEXT))(edit, &s);
}
static void combo_show(uint8_t *c, int i, int n) { if (i >= 0 && i < n) combo_select(c, (size_t)i); else combo_text(c, "Custom"); }

/* ---- the advanced mode (0.3, 📄5.3m §7; the design canvas, user 4 Dec): ADVANCED... under the load-type drop-down
   opens a menu over the list and description area: a preset, a load type per class of file with what it gives, Others
   (always loaded), whether the mod may remove content, checks, the load types explained; APPLY keeps the changes, BACK
   or the window's BACK puts them back, RESET TO MOD DEFAULTS clears them. Its widgets are in the window layout
   (ui_layouts.cpp) at fixed places (code can't move them, 📄5.3h), hidden until opened; the game's widgets there are
   hidden while it's open and put back as they were. Kept changes are pending like load types: saved by BACK of the
   window (or "yes" to restart). Each drop-down's change signal names the drop-down, so one handler serves them all;
   its captured pointer is a tag (1000 preset, 1100+r class row r). Buttons reach the window's slot 22 (hook_wclick). */
static int g_adv_open;          /* the menu is open in g_adv_window */
static void *g_adv_window;
static int g_adv_filled;        /* drop-downs filled and connected in g_adv_window */
static char g_adv_folder[128];  /* the mod the menu shows */
static adv_t g_adv_snap;        /* its settings when the menu opened: BACK puts them back */
static int g_adv_snap_mode;     /* and its load type (the presets set it) */
static int g_counts[TJ_CLASSES + 1], g_counts_ok;
static char g_counts_folder[128];
static int g_said_no_adv;
static const char *GAME_HIDE[] = {"Text1", "frame_2", "description_panel", "frame_3", "list_background",
    "scrollbar_background", "mods_list", "button_down_disabled", "button_up_disabled", "move_up_button",
    "move_down_button", "active_mods_checkbox", "change_mod_status_enable", "change_mod_status_disable",
    "tdfmm_load_type", "tdfmm_adv_button", "tdfmm_adv_button_text", "tdfmm_adv_button_sum"};
#define NHIDE (sizeof GAME_HIDE / sizeof *GAME_HIDE)
static signed char g_hidden_was[NHIDE];   /* each one's visible flag before the menu opened, -1 not found */
static const char *OURS[] = {"tdfmm_adv_title", "tdfmm_adv_frame_l_bg", "tdfmm_adv_frame_l", "tdfmm_adv_frame_r_bg",
    "tdfmm_adv_frame_r", "tdfmm_adv_run_head", "tdfmm_adv_run_label_0", "tdfmm_adv_run_label_1", "tdfmm_adv_run_label_2",
    "tdfmm_adv_run_label_3", "tdfmm_adv_run_0", "tdfmm_adv_run_1", "tdfmm_adv_run_2", "tdfmm_adv_run_3", "tdfmm_adv_run_note",
    "tdfmm_adv_preset_label",
    "tdfmm_adv_preset", "tdfmm_adv_preset_hint", "tdfmm_adv_head_0", "tdfmm_adv_head_1", "tdfmm_adv_head_2",
    "tdfmm_adv_head_3", "tdfmm_adv_fixed_12", "tdfmm_adv_remove_label", "tdfmm_adv_remove", "tdfmm_adv_remove_note",
    "tdfmm_adv_checks_head", "tdfmm_adv_checks", "tdfmm_adv_types_head", "tdfmm_adv_types", "tdfmm_adv_hint",
    "tdfmm_adv_reset", "tdfmm_adv_reset_text", "tdfmm_adv_apply", "tdfmm_adv_apply_text", "tdfmm_adv_slots",
    "tdfmm_adv_slots_text"};
static const char *ROW_PARTS[] = {"tdfmm_adv_label_", "tdfmm_adv_files_", "tdfmm_adv_class_", "tdfmm_adv_note_"};
static const char *NOTES[TJ_MODES] = {"changes and new content, mixed with other mods", "new content only, at the game's values",
    "the mod's files as they are", "the game's own (or the mods below)", "new units and items added to the shops",
    "its units mixed into the mod below, in equal shares"};
static const char *LEVEL_NOTES[TJ_MODES] = {"level bonuses, mixed with other mods", "level bonuses for its new units only",
    "its level table as it is", "the game's level bonuses", "", ""};
/* icons, music, extras: Off keeps the mod's new files and hides only its replacements, so the menu calls it Add only
   (user, 6 Dec); stored as "off" */
static const char *class_mode_name(int r, int m) { return m == 3 && tj_class_off_adds(r) ? "Add only" : CLASS_MODES[m]; }
static const char *class_mode_note(int r, int m) {
  if (m == 3 && tj_class_off_adds(r))
    return !strcmp(tj_class_id(r), "icons") ? "its new icons only; the game's stay" : !strcmp(tj_class_id(r), "music") ? "its new music only; the game's stays" : "its new files only; the game's stay";
  return !strcmp(tj_class_id(r), "levels") ? LEVEL_NOTES[m] : NOTES[m];
}
static void *adv_root(void *window) {
  if (!is_obj(window, 0x180)) return NULL;
  void *r = *(void **)((uint8_t *)window + 0x120);
  return is_obj(r, 0x160) ? r : NULL;
}
static void *adv_w(void *root, const char *name) {
  void *w = find_child(root, name);
  return w && is_obj(w, 0x160) ? w : NULL;
}
static void *adv_combo(void *root, const char *name) {
  void *c = find_child(root, name);
  return c && is_class(c, RVA_COMBO_VTABLE, 0x1e0) ? c : NULL;
}
static void adv_text(void *root, const char *name, const char *t) { void *w = adv_w(root, name); if (w) set_text(w, t); }
static void adv_ours(void *root, int v) {   /* our menu's widgets on or off */
  char n[64];
  for (size_t k = 0; k < sizeof OURS / sizeof *OURS; k++) { void *w = adv_w(root, OURS[k]); if (w) set_visible(w, v); }
  for (int r = 0; r <= TJ_CLASSES; r++)
    for (size_t p = 0; p < sizeof ROW_PARTS / sizeof *ROW_PARTS; p++) {
      snprintf(n, sizeof n, "%s%d", ROW_PARTS[p], r);
      void *w = adv_w(root, n);
      if (w) set_visible(w, v);
    }
}
static void adv_game(void *root, int open) {   /* the game's widgets in the menu's place: hidden, or back as they were */
  for (size_t k = 0; k < NHIDE; k++) {
    uint8_t *w = (uint8_t *)adv_w(root, GAME_HIDE[k]);
    if (open) { g_hidden_was[k] = w ? (signed char)(w[0x5b] != 0) : -1; if (w) set_visible(w, 0); }
    else if (w && g_hidden_was[k] >= 0) set_visible(w, g_hidden_was[k]);
  }
}
/* a check button's state: the game flips +0x26c itself on a click (0x2c4e50, check mode: +0x268 == 1) and then tells
   its listeners; set from code, it's redrawn by the game's own call (BUTTON_REDRAW, the not-hovered look) */
typedef void (*redraw_fn)(void *button, char a);
static int check_ok(uint8_t *b) { return b && readable(b, 0x270) && *(int32_t *)(b + 0x268) == 1; }
static void check_set(uint8_t *b, int on) {
  if (!check_ok(b) || (b[0x26c] != 0) == (on != 0)) return;
  b[0x26c] = (uint8_t)(on != 0);
  ((redraw_fn)(G + RVA_BUTTON_REDRAW))(b, 0);
}
static void fa_call(fn_impl *self, void *a1, size_t *index);
static const void *fa_type(fn_impl *self) { (void)self; static const char ti[32] = "tdfmm_advanced_handler"; return ti; }
static void *FA_VT[6] = {(void *)fi_copy, (void *)fi_copy, (void *)fa_call, (void *)fa_type, (void *)fi_delete, (void *)fi_get};
static void adv_connect(void *combo, uintptr_t tag) {
  struct { fn_impl impl; uint8_t pad[0x38 - sizeof(fn_impl)]; fn_impl *ptr; } fn;
  memset(&fn, 0, sizeof fn);
  fn.impl.vt = FA_VT, fn.impl.window = (void *)tag, fn.ptr = &fn.impl;
  void *conn[2] = {0, 0};
  ((connect_fn)(G + RVA_COMBO_CONNECT))((uint8_t *)combo + 0x1d0, conn, &fn, NULL);
  if (g_nhandles < 256) { g_handles[g_nhandles][0] = conn[0]; g_handles[g_nhandles][1] = conn[1]; g_nhandles++; }
}
static void adv_add(void *combo, const char *t) { msvc_string s; sso(&s, t); ((combo_add_fn)(G + RVA_COMBO_ADD))(combo, &s); }
static int adv_fill(void *window, void *root) {   /* once per window: entries, handlers and the fixed texts */
  if (g_adv_window == window && g_adv_filled) return 1;
  void *pc = adv_combo(root, "tdfmm_adv_preset");
  if (!pc || !adv_w(root, "tdfmm_adv_apply")) { if (!g_said_no_adv++) logf_("advanced: the menu's widgets aren't in the MODS window (layout not loaded?): no ADVANCED"); return 0; }
  for (int k = 0; k < PRESET_N; k++) adv_add(pc, PRESET_NAMES[k]);
  adv_connect(pc, 1000);
  for (int r = 0; r < TJ_CLASSES; r++) {
    char n[64];
    snprintf(n, sizeof n, "tdfmm_adv_class_%d", r);
    void *c = adv_combo(root, n);
    if (!c) continue;
    int m[TJ_MODES], k = tj_class_modes(r, m, TJ_MODES);
    for (int j = 0; j < k; j++) adv_add(c, class_mode_name(r, m[j]));
    adv_connect(c, 1100 + (uintptr_t)r);
  }
  adv_text(root, "tdfmm_adv_preset_label", "PRESET");
  adv_text(root, "tdfmm_adv_preset_hint", "Changing any class below switches this to Custom.");
  adv_text(root, "tdfmm_adv_head_0", "CLASS"), adv_text(root, "tdfmm_adv_head_1", "FILES");
  adv_text(root, "tdfmm_adv_head_2", "LOAD TYPE"), adv_text(root, "tdfmm_adv_head_3", "WHAT YOU GET");
  adv_text(root, "tdfmm_adv_label_12", "Others");
  adv_text(root, "tdfmm_adv_fixed_12", "loads with the mod");
  adv_text(root, "tdfmm_adv_note_12", "file types the game doesn't have (for DLL content)");
  adv_text(root, "tdfmm_adv_run_head", "RUN IN");
  for (int k = 0; k < TJ_RUN; k++) { char n[48]; snprintf(n, sizeof n, "tdfmm_adv_run_label_%d", k); adv_text(root, n, tj_run_name(k)); }
  adv_text(root, "tdfmm_adv_run_note", "Skirmish follows Campaign. Switching mode reloads the game.");
  adv_text(root, "tdfmm_adv_remove_label", "Allow mod to remove content");
  adv_text(root, "tdfmm_adv_remove_note", "Rows, triggers and factions the mod's full copies leave out are removed, as when the game loads the mod alone. Off: they stay.");
  adv_text(root, "tdfmm_adv_checks_head", "CHECKS");
  adv_text(root, "tdfmm_adv_types_head", "LOAD TYPES");
  adv_text(root, "tdfmm_adv_types", "Merge: the mod's changes and new content, mixed with other mods.\n"
                                    "Add only: only what the mod adds; existing values stay.\n"
                                    "Add new items: the mod's new units and items put into existing shops.\n"
                                    "Replace: the mod's files as they are.\n"
                                    "Off: the game's own (or the mods below).\n"
                                    "Combine (experimental): campaign and maps; the units this mod spawns or places, mixed into the mod below in equal shares.");
  adv_text(root, "tdfmm_adv_hint", "Changes apply after the game restarts, like load types.");
  adv_text(root, "tdfmm_adv_reset_text", "RESET TO MOD DEFAULTS");
  adv_text(root, "tdfmm_adv_slots_text", "SUGGEST SLOT LINKS");
  adv_text(root, "tdfmm_adv_apply_text", "APPLY");
  g_adv_window = window, g_adv_filled = 1;
  logf_("advanced: MODS window %p: menu filled and connected", window);
  return 1;
}
static int adv_class_mode(const char *f, int r) {   /* what class r gets for mod f (as the engine reads it) */
  adv_t *a = adv_of(f);
  if (a && a->cls[r] >= 0) return a->cls[r];
  return tj_effective(r, a ? a->preset : -1, mode_of(f));
}
/* the ADVANCED... button's summary on the main view: what ADVANCED sets beyond the drop-down */
static void adv_summary(void *window, const char *f) {
  void *root = adv_root(window);
  if (!root || !f || !f[0]) return;
  adv_text(root, "tdfmm_adv_button_text", "ADVANCED...");
  adv_t *a = adv_of(f);
  char t[96] = "";
  int n = adv_classes_set(a);
  if (n) snprintf(t, sizeof t, "%d class%s", n, n == 1 ? "" : "es");
  else if (a && a->preset == 2) snprintf(t, sizeof t, "Replace all");
  if (a && a->off) {
    int on = 0;
    for (int k = 0; k < TJ_RUN; k++) on += !(a->off & (1 << k));
    snprintf(t + strlen(t), sizeof t - strlen(t), "%s%d of %d modes", t[0] ? ", " : "", on, TJ_RUN);
  }
  if (a && a->rm == 0) snprintf(t + strlen(t), sizeof t - strlen(t), "%sremovals off", t[0] ? ", " : "");
  adv_text(root, "tdfmm_adv_button_sum", t);
  void *lc = adv_combo(root, "tdfmm_load_type");
  if (lc) combo_show((uint8_t *)lc, main_index(f), MAIN_N);
}
/* the preset drop-down's entry for mod f: a class set is Custom; else the preset or the load type */
static int preset_index(const char *f) {
  adv_t *a = adv_of(f);
  if (!a || adv_classes_set(a)) return PRESET_CUSTOM;
  if (a->preset == 1) return 3;
  if (a->preset == 2) return 4;
  if (a->preset == 3) return PRESET_COMBINE;
  int m = mode_of(f);
  return m == 0 ? 1 : m == 1 ? 2 : 4;
}
/* the menu for mod f, as it is now */
static void adv_refresh(void *window) {
  if (g_off || !g_adv_open || window != g_adv_window || !g_adv_folder[0]) return;
  void *root = adv_root(window);
  if (!root) return;
  const char *f = g_adv_folder;
  adv_t *a = adv_of(f);
  if (!a) return;
  if (strcmp(g_counts_folder, f)) {
    g_counts_ok = tj_mod_class_counts(H->game_dir, f, g_counts) == 0;
    snprintf(g_counts_folder, sizeof g_counts_folder, "%s", f);
  }
  char t[256], name[128];
  if (!tj_mod_name(H->game_dir, f, name, sizeof name)) snprintf(name, sizeof name, "%s", f);
  snprintf(t, sizeof t, "ADVANCED - %s", name);
  for (char *p = t; *p; p++) if (*p >= 'a' && *p <= 'z') *p -= 32;
  adv_text(root, "tdfmm_adv_title", t);
  void *pc = adv_combo(root, "tdfmm_adv_preset");
  if (pc) combo_select((uint8_t *)pc, (size_t)preset_index(f));
  for (int r = 0; r <= TJ_CLASSES; r++) {
    char n[64];
    if (r < TJ_CLASSES) { snprintf(n, sizeof n, "tdfmm_adv_label_%d", r); adv_text(root, n, tj_class_name(r)); }
    if (g_counts_ok && g_counts[r]) snprintf(t, sizeof t, "%d", g_counts[r]); else snprintf(t, sizeof t, "-");
    snprintf(n, sizeof n, "tdfmm_adv_files_%d", r);
    adv_text(root, n, t);
    if (r == TJ_CLASSES) break;
    int m[TJ_MODES], k = tj_class_modes(r, m, TJ_MODES), cur = adv_class_mode(f, r);
    snprintf(n, sizeof n, "tdfmm_adv_class_%d", r);
    void *c = adv_combo(root, n);
    if (c) for (int j = 0; j < k; j++) if (m[j] == cur) combo_select((uint8_t *)c, (size_t)j);
    snprintf(n, sizeof n, "tdfmm_adv_note_%d", r);
    adv_text(root, n, cur >= 0 && cur < TJ_MODES ? class_mode_note(r, cur) : "");
  }
  check_set((uint8_t *)adv_w(root, "tdfmm_adv_remove"), a->rm != 0);
  for (int k = 0; k < TJ_RUN; k++) {
    char n[48];
    snprintf(n, sizeof n, "tdfmm_adv_run_%d", k);
    check_set((uint8_t *)adv_w(root, n), !(a->off & (1 << k)));
  }
  /* the checks (📄5.3m §2): what the choices may break */
  char ck[768] = "";
  int units = adv_class_mode(f, 2), weapons = adv_class_mode(f, 3), shops = adv_class_mode(f, 5);
  if (units != 3 && weapons == 3 && g_counts[3]) strcat(ck, "Units on, Weapons off: the mod's units may lose their weapons.\n\n");
  if (units == 3 && shops != 3 && g_counts[5]) strcat(ck, "Shops on, Units off: shops may offer units that aren't loaded.\n\n");
  if ((a->off & ((1 << TJ_RUN) - 1)) == (1 << TJ_RUN) - 1) strcat(ck, "No mode ticked: the mod won't run anywhere. Disable it instead.\n\n");
  if (adv_class_mode(f, 0) == 5 || adv_class_mode(f, 1) == 5)
    strcat(ck, "Combine is experimental: this mod's units are mixed into the first mod below it that isn't set to Combine (none: as Replace). The merge report lists what came from which mod.\n\n");
  if (a->rm == 0) strcat(ck, "Removals off: what the mod deletes on purpose comes back. Merged factions over 20 fall back to the top mod's.\n\n");
  if (!ck[0]) strcat(ck, "No problems found. The merge report lists anything missing after the restart.");
  adv_text(root, "tdfmm_adv_checks", ck);
}
static void on_selection(void *window);
static void adv_close(void *window, int keep) {
  void *root = adv_root(window);
  if (!g_adv_open || !root) return;
  if (!keep) { adv_t *a = adv_of(g_adv_folder); if (a) *a = g_adv_snap; set_mode(g_adv_folder, g_adv_snap_mode); }
  g_adv_open = 0;
  adv_ours(root, 0);
  adv_game(root, 0);
  logf_("advanced: menu closed (%s, %s)", g_adv_folder, keep ? "applied" : "put back");
  on_selection(window);   /* the drop-down, the row's label and the summary as they are now */
  void *row = selected_row(window);
  if (row) row_show(row);
}
static void adv_open(void *window) {
  void *root = adv_root(window);
  if (g_adv_open || !root || !adv_fill(window, root)) return;
  void *row = selected_row(window);
  char f[128] = "";
  if (row) folder_of(*(uint8_t **)((uint8_t *)row + 0x1a0), f, sizeof f);
  adv_t *a = adv_of(f);
  if (!has_type(f) || !a) return;
  snprintf(g_adv_folder, sizeof g_adv_folder, "%s", f);
  g_adv_snap = *a, g_adv_snap_mode = mode_of(f);
  g_adv_open = 1;
  adv_game(root, 1);
  adv_ours(root, 1);
  adv_refresh(window);
  logf_("advanced: menu opened (%s)", f);
}
/* the selection changed (or the window opened): the button for typed mods and its summary */
static void adv_selected(void *window, const char *f) {
  void *root = adv_root(window);
  if (!root || g_adv_open) return;
  void *b = adv_w(root, "tdfmm_adv_button");
  if (!b) return;
  int typed = f && f[0] && has_type(f);
  set_visible(b, typed);
  static const char *parts[] = {"tdfmm_adv_button_text", "tdfmm_adv_button_sum"};
  for (int k = 0; k < 2; k++) { void *w = adv_w(root, parts[k]); if (w) set_visible(w, typed); }
  if (typed) adv_summary(window, f);
}
/* a click on one of our buttons (window slot 22): 1 if it was ours */
static int adv_click(void *window, void *btn, void *back) {
  void *root = adv_root(window);
  if (!root || !btn) return 0;
  if (!g_adv_open) {
    if (btn == adv_w(root, "tdfmm_adv_button")) { adv_open(window); return 1; }
    return 0;
  }
  if (btn == back) { adv_close(window, 0); return 1; }   /* BACK: leave the menu, not the window */
  if (btn == adv_w(root, "tdfmm_adv_apply")) { adv_close(window, 1); return 1; }
  adv_t *a = adv_of(g_adv_folder);
  if (!a) return 0;
  if (btn == adv_w(root, "tdfmm_adv_reset")) {
    adv_keep(g_adv_folder, a);
    adv_clear(a);
    { int am = tj_author_mode(H->game_dir, g_adv_folder); set_mode(g_adv_folder, am >= 0 ? am : 2); }
    logf_("advanced: %s: reset to the mod's defaults", g_adv_folder);
    adv_refresh(window);
    return 1;
  }
  if (btn == adv_w(root, "tdfmm_adv_slots")) {   /* experimental (📄5.3n): add suggested lines to the mod's slot-type map */
    char msg[400];
    int n = tj_suggest_slots(H->game_dir, g_adv_folder, msg, sizeof msg);
    logf_("advanced: %s: slot links (%d): %s", g_adv_folder, n, msg);
    adv_text(root, "tdfmm_adv_hint", msg);
    return 1;
  }
  for (int k = 0; k < TJ_RUN; k++) {
    char n[48];
    snprintf(n, sizeof n, "tdfmm_adv_run_%d", k);
    uint8_t *cb = (uint8_t *)adv_w(root, n);
    if (!cb || btn != cb) continue;
    if (!check_ok(cb)) { mismatch("a Run in check button"); return 1; }
    if (cb[0x26c]) a->off &= ~(1 << k); else a->off |= 1 << k;   /* the game has flipped it already */
    logf_("advanced: %s: %s in %s", g_adv_folder, cb[0x26c] ? "runs" : "doesn't run", tj_run_name(k));
    adv_refresh(window);
    return 1;
  }
  uint8_t *rb = (uint8_t *)adv_w(root, "tdfmm_adv_remove");
  if (btn == rb) {
    if (!check_ok(rb)) { mismatch("the removals check button"); return 1; }
    a->rm = rb[0x26c] ? -1 : 0;   /* the game has flipped it already */
    logf_("advanced: %s: removals %s", g_adv_folder, a->rm == 0 ? "not allowed" : "allowed");
    adv_refresh(window);
    return 1;
  }
  return 0;
}
static void fa_call(fn_impl *self, void *a1, size_t *index) {
  (void)a1;
  uintptr_t tag = (uintptr_t)self->window;
  size_t i = index ? *index : 99;
  if (g_off || !g_adv_open || !g_adv_folder[0]) return;
  const char *f = g_adv_folder;
  adv_t *a = adv_of(f);
  if (!a) return;
  if (tag == 1000) {   /* a preset: a load type for every class (Custom: nothing to do) */
    if (i >= PRESET_N) return;
    if (i == PRESET_CUSTOM) {
      if (!adv_back_to_custom(f, a)) logf_("advanced: %s: no custom setup to go back to", f);
      adv_refresh(g_adv_window);
      return;
    }
    adv_keep(f, a);
    for (int k = 0; k < TJ_CLASSES; k++) a->cls[k] = -1;
    a->preset = -1;
    if (i == 0) { int am = tj_author_mode(H->game_dir, f); set_mode(f, am >= 0 ? am : 2); }   /* Mod default */
    else if (i == 3) a->preset = 1;                                                            /* Add new content */
    else if (i == PRESET_COMBINE) a->preset = 3;                                               /* Combine (experimental) */
    else set_mode(f, i == 1 ? 0 : i == 2 ? 1 : 2);                                             /* Merge, Add only, Replace */
    logf_("advanced: %s: preset %s", f, PRESET_NAMES[i]);
  } else if (tag >= 1100 && tag < 1100 + TJ_CLASSES) {
    int r = (int)(tag - 1100), m[TJ_MODES], k = tj_class_modes(r, m, TJ_MODES);
    if ((int)i >= k) return;
    a->cls[r] = m[i];
    logf_("advanced: %s: %s = %s", f, tj_class_name(r), class_mode_name(r, m[i]));
  } else return;
  adv_refresh(g_adv_window);
}

static int g_said_no_combo;
static void on_selection(void *window) {
  if (g_off) return;
  if (!is_obj(window, 0x180)) { mismatch("the MODS window"); return; }
  void *wroot = *(void **)((uint8_t *)window + 0x120);
  if (!is_obj(wroot, 0x160)) { mismatch("the MODS window's widgets"); return; }
  void *combo = find_child(wroot, "tdfmm_load_type");
  if (!combo || !is_class(combo, RVA_COMBO_VTABLE, 0x1e0)) {
    if (!g_said_no_combo++) logf_("drop-downs: no tdfmm_load_type drop-down in the MODS window (layout not loaded?)");
    return;
  }
  uint8_t *c = (uint8_t *)combo;
  uint8_t *clist = *(uint8_t **)(c + 0x1b0);
  if (clist && !is_obj(clist, 0x1d0)) { mismatch("the drop-down's list"); return; }
  if (clist && *(size_t *)(clist + 0x1c8) == 0) {  /* a new window: fill the drop-down and connect once */
    for (int i = 0; i < MAIN_N; i++) {
      msvc_string t;
      sso(&t, MAIN_NAMES[i]);
      ((combo_add_fn)(G + RVA_COMBO_ADD))(combo, &t);
    }
    struct { fn_impl impl; uint8_t pad[0x38 - sizeof(fn_impl)]; fn_impl *ptr; } fn;
    memset(&fn, 0, sizeof fn);
    fn.impl.vt = FI_VT, fn.impl.window = window, fn.ptr = &fn.impl;
    void *conn[2] = {0, 0};
    ((connect_fn)(G + RVA_COMBO_CONNECT))(c + 0x1d0, conn, &fn, NULL);
    if (g_nhandles < 256) { g_handles[g_nhandles][0] = conn[0]; g_handles[g_nhandles][1] = conn[1]; g_nhandles++; }
    logf_("drop-downs: MODS window %p: drop-down filled and connected", window);
  }
  void *row = selected_row(window);
  char f[128] = "";
  if (row) folder_of(*(uint8_t **)((uint8_t *)row + 0x1a0), f, sizeof f);
  if (!f[0]) return;
  set_visible(combo, has_type(f));
  adv_selected(window, f);
  if (!has_type(f)) return;
  combo_show(c, main_index(f), MAIN_N);
}

/* ---- the window */
typedef uintptr_t (*wslot_fn)(void *self, void *a, void *b, void *c);
static void *g_window;   /* the MODS window last opened */
static int g_asking;     /* the restart dialog is up: its answer decides the pending load types */

/* a load-type change needs a restart (the merge runs at the game's start). The window's slot 22 handles
   button clicks; for BACK it compares each mod record's enabled flag and list place with their values at opening
   (the offsets come from this very code, resolve.c; 1.09.1231: BACK window+0x130, enabled +0xa4, at opening +0xa5,
   place +0xa0) and, on any difference, asks "save changes and restart?"
   (string save_changes_restart_message; yes saves mods.json, 0xa6b30, and restarts). For a changed load type of an
   enabled mod we make the first record look changed for that one check, so the game asks and restarts itself. */
static wslot_fn g_wclick;
static int types_changed(uint8_t *w, char *first, size_t n) {
  uint8_t **rb = *(uint8_t ***)(w + OFF_RECS), **re = *(uint8_t ***)(w + OFF_RECS + 8);
  int k = 0;
  for (uint8_t **r = rb; rb && r < re; r += 2) {   /* shared pointers: 16 bytes each */
    if (!*r || !(*r)[OFF_ENABLED]) continue;        /* disabled mods: nothing to restart for */
    char f[128];
    folder_of(*r, f, sizeof f);
    int i = f[0] ? find_mode(f) : -1;
    if (i >= 0 && (g_modes[i].mode != g_modes[i].open_mode || adv_differs(&g_modes[i].adv, &g_modes[i].open_adv))) { if (!k++) snprintf(first, n, "%s", f); }
  }
  return k;
}
static int game_changes(uint8_t *w) {   /* the game's own test in 0xa3d10: a mod switched or moved */
  uint8_t **rb = *(uint8_t ***)(w + OFF_RECS), **re = *(uint8_t ***)(w + OFF_RECS + 8);
  for (uint8_t **r = rb; rb && r < re; r += 2)
    if (*r && ((*r)[OFF_ENABLED] != (*r)[OFF_ENABLED + 1] || (long long)((r - rb) / 2) != (long long)*(int32_t *)(*r + OFF_INDEX))) return 1;
  return 0;
}
static wslot_fn g_ask;  /* the dialog's answer handler (hooked below), NULL if not hooked */
static uintptr_t hook_wclick(void *self, void *a, void *b, void *c) {
  uint8_t *w = (uint8_t *)self;
  char f[128] = "";
  if (!g_off && self == g_window && a && adv_click(self, a, *(void **)(w + OFF_BACK))) return 0;   /* ours, not passed on */
  if (g_off || self != g_window || !a || a != *(void **)(w + OFF_BACK)) return g_wclick(self, a, b, c);
  int k = types_changed(w, f, sizeof f), g = game_changes(w);
  if (!k && !g) {   /* nothing to restart for: the window closes; keep the picks (e.g. disabled mods') */
    int n = types_commit();
    if (n) logf_("drop-downs: BACK: %d load type%s saved (no enabled mod affected: no restart)", n, n == 1 ? "" : "s");
    return g_wclick(self, a, b, c);
  }
  if (g_ask) g_asking = 1;
  else types_commit();   /* the dialog's answer can't be seen: save now (T5k behaviour) */
  uint8_t **rb = *(uint8_t ***)(w + OFF_RECS), **re = *(uint8_t ***)(w + OFF_RECS + 8);
  if (k && !g && rb && rb < re && rb[0]) {   /* only load types changed: make the game ask */
    uint8_t *r = rb[0], old = r[OFF_ENABLED + 1];
    r[OFF_ENABLED + 1] = (uint8_t)!r[OFF_ENABLED];
    logf_("drop-downs: BACK with %d enabled mod%s' load type changed (%s%s): the game asks to restart", k, k == 1 ? "" : "s", f, k > 1 ? ", ..." : "");
    uintptr_t res = g_wclick(self, a, b, c);
    r[OFF_ENABLED + 1] = old;
    return res;
  }
  if (k) logf_("drop-downs: BACK with mods switched or moved and %d load type%s changed: the game asks to restart", k, k == 1 ? "" : "s");
  return g_wclick(self, a, b, c);
}
/* the restart dialog's answer: its std::function (vtable 0x50da48), slot 2 = 0xa92b0(self, int *answer):
   1 = yes (save mods.json, restart), else close the window without saving */
static uintptr_t hook_ask(void *self, void *a, void *b, void *c) {
  if (g_asking) {
    int yes = a && *(int *)a == 1;
    g_asking = 0;
    if (yes) { int n = types_commit(); logf_("drop-downs: restart: yes (%d load type%s saved)", n, n == 1 ? "" : "s"); }
    else { int n = types_discard(); logf_("drop-downs: restart: no (%d load type%s put back)", n, n == 1 ? "" : "s"); }
  }
  return g_ask(self, a, b, c);
}

/* ADVANCED is a button of our own: the game's window constructor hands each of its buttons the window as a listener
   (0x2e9810: button+0xb0 -> a vector of listeners at +8..+0x10; only when button+0x5c is set), and a click goes to each
   listener's slot 22, where hook_wclick sees it. A button from the layout file has no listener until we add one. */
static void adv_wire1(void *window, void *root, const char *name) {
  uint8_t *btn = (uint8_t *)adv_w(root, name);
  if (!btn) { logf_("drop-downs: MODS window %p: no %s in its layout", window, name); return; }
  if (!btn[0x5c]) { logf_("drop-downs: MODS window %p: %s takes no listeners (+0x5c is 0)", window, name); return; }
  uint8_t *ls = *(uint8_t **)(btn + 0xb0);
  if (!ls) { logf_("drop-downs: MODS window %p: %s has no listener list", window, name); return; }
  void **b = *(void ***)(ls + 8), **e = *(void ***)(ls + 0x10);
  for (void **p = b; b && p < e; p++) if (*p == window) return;   /* already wired */
  ((add_listener_fn)(G + RVA_ADD_LISTENER))(btn, window);
}
static void adv_wire(void *window) {
  void *root = adv_root(window);
  if (!root) return;
  static const char *names[] = {"tdfmm_adv_button", "tdfmm_adv_apply", "tdfmm_adv_reset", "tdfmm_adv_slots", "tdfmm_adv_remove",
                                "tdfmm_adv_run_0", "tdfmm_adv_run_1", "tdfmm_adv_run_2", "tdfmm_adv_run_3"};
  for (size_t k = 0; k < sizeof names / sizeof *names; k++) adv_wire1(window, root, names[k]);
  logf_("drop-downs: MODS window %p: ADVANCED buttons wired", window);
}

/* the MODS window opened (its list built): a pick not saved when the last window went away is dropped, and the
   types now are what a restart is measured against */
static void window_opened(void *window) {
  if (g_window == window) return;
  g_window = window, g_asking = 0;
  g_adv_open = 0, g_adv_filled = 0, g_adv_window = NULL, g_adv_folder[0] = 0;
  { void *root = adv_root(window); if (root && adv_w(root, "tdfmm_adv_button")) adv_ours(root, 0); }
  adv_wire(window);
  int nd = types_discard();
  if (nd) logf_("drop-downs: %d load type%s not saved last time put back", nd, nd == 1 ? "" : "s");
  types_opened();
}

typedef void (*restore_fn)(void *window, void *a);
static void hook_restore(void *window, void *a) {
  ((restore_fn)(G + RVA_RESTORE_SEL))(window, a);
  if (g_off) return;
  window_opened(window);
  on_selection(window);
}

static sel_call_fn g_sel_orig;
static void hook_sel_call(void *self, void *a, void *b, void *c) {
  g_sel_orig(self, a, b, c);
  on_selection(*(void **)((uint8_t *)self + 8));
}

static void hook_row_update(void *row) {
  ((row_update_fn)(G + RVA_ROW_UPDATE))(row);
  row_show(row);
}

/* ---- installing the hooks: all of them or none (audit 1 Dec, item 6). Every change to the game's code or tables
   goes through poke(), which keeps the old bytes, so a failure part-way puts everything back. */
typedef struct { uint8_t *at; uint8_t old[8]; int n; } undo_t;
static undo_t g_undo[16];
static int g_nundo;
static int poke(void *at, const void *bytes, int n, int code) {
  DWORD old;
  if (g_nundo >= 16 || n > 8 || !VirtualProtect(at, (SIZE_T)n, code ? PAGE_EXECUTE_READWRITE : PAGE_READWRITE, &old)) return 0;
  undo_t *u = &g_undo[g_nundo++];
  u->at = (uint8_t *)at, u->n = n;
  memcpy(u->old, at, (size_t)n);
  memcpy(at, bytes, (size_t)n);
  VirtualProtect(at, (SIZE_T)n, old, &old);
  if (code) FlushInstructionCache(GetCurrentProcess(), at, (SIZE_T)n);
  return 1;
}
static void undo_from(int k) {   /* the changes made since g_nundo was k, put back */
  for (int i = g_nundo - 1; i >= k; i--) {
    DWORD old;
    if (VirtualProtect(g_undo[i].at, (SIZE_T)g_undo[i].n, PAGE_EXECUTE_READWRITE, &old)) {
      memcpy(g_undo[i].at, g_undo[i].old, (size_t)g_undo[i].n);
      VirtualProtect(g_undo[i].at, (SIZE_T)g_undo[i].n, old, &old);
      FlushInstructionCache(GetCurrentProcess(), g_undo[i].at, (SIZE_T)g_undo[i].n);
    }
  }
  g_nundo = k;
}
static void undo_all(void) { undo_from(0); }

/* one page within 2 GB of game.dll for the jump stubs, so a rel32 call can reach them (movabs rax, hook; jmp rax).
   Free regions are searched above the image first, then below (T4: game.dll can load as low as 0x07420000). The page
   is made execute-only-read once the stubs are written (no writable code left behind). */
static uint8_t *try_alloc(uintptr_t a) {
  MEMORY_BASIC_INFORMATION mi;
  if (!VirtualQuery((void *)a, &mi, sizeof mi) || mi.State != MEM_FREE) return NULL;
  return (uint8_t *)VirtualAlloc((void *)a, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
}
static uint8_t *near_page(void) {
  SYSTEM_INFO si;
  GetSystemInfo(&si);
  uintptr_t gran = si.dwAllocationGranularity, base = (uintptr_t)G;
  IMAGE_NT_HEADERS64 *nt = (IMAGE_NT_HEADERS64 *)(G + ((IMAGE_DOS_HEADER *)G)->e_lfanew);
  uintptr_t end = (base + nt->OptionalHeader.SizeOfImage + gran - 1) & ~(gran - 1);
  const uintptr_t RANGE = 0x70000000;
  uint8_t *p = NULL;
  for (uintptr_t a = end; !p && a < end + RANGE; a += gran) p = try_alloc(a);
  uintptr_t low = base > RANGE ? base - RANGE : gran;
  for (uintptr_t a = (base & ~(gran - 1)) - gran; !p && a >= low && a < base; a -= gran) p = try_alloc(a);
  return p;
}
static void put_stub(uint8_t *p, void *target) {
  p[0] = 0x48, p[1] = 0xb8;
  memcpy(p + 2, &target, 8);
  p[10] = 0xff, p[11] = 0xe0;
}
static int call_site_ok(uint32_t site_rva, uint32_t target_rva, const char *what) {
  uint8_t *cs = G + site_rva;
  if (cs[0] == 0xE8 && cs + 5 + *(int32_t *)(cs + 1) == G + target_rva) return 1;
  logf_("drop-downs: %s: call site not as expected: off", what);
  return 0;
}
static int patch_call(uint32_t site_rva, uint8_t *stub) {   /* the call's rel32 to the stub */
  uint8_t *cs = G + site_rva;
  int32_t rel = (int32_t)(stub - (cs + 5));
  return poke(cs + 1, &rel, 4, 1);
}
static int patch_slot(void **slot, void *hook, void *orig_out) {   /* a vtable slot: the old pointer to *orig_out */
  *(void **)orig_out = *slot;
  return poke(slot, &hook, 8, 0);
}


/* ---- mod settings (📄5.3o): a MODS tab in the game's settings window (MainOptionsMenu), a drop-down of the mods
   whose DLL registered a page, and an empty page area the picked mod draws into; the mod's own code does the rest.
   The tab is ours, not in the window's tab list: it is selected through the game's own select function with an entry
   of our own (button, a stand-in page whose vtable shows and hides ours, no control block), so the game unticks and
   hides the other tabs and, when a game tab is picked, calls our page's hide. Only the window's click, open and close
   handlers are hooked. */
typedef struct {
  char name[96];
  tdfmm_settings_page p;
} ms_mod;
static ms_mod g_ms[32];
static int g_nms;
static opt_addrs O;
static int g_ms_on;            /* the hooks are in */
static void *g_ms_window;      /* the settings window last opened */
static void *g_ms_entry[3];    /* our tab entry: button, page stand-in, no control block */
static int g_ms_active;        /* our tab is the window's current one */
static int g_ms_cur = -1;      /* the mod whose page is shown (or last shown) */
static int g_ms_opened = -1;   /* the mod whose open() was called and not yet its close() */
static int g_ms_filled;        /* the drop-down filled and connected in g_ms_window */
static wslot_fn g_ms_click, g_ms_open, g_ms_close;
static void *g_ms_listened[64];   /* buttons the open mod passed to tdfmm_settings_listen: only their clicks go to it */
static int g_nms_listened;
static void *ms_root_of(void *window) {   /* the settings window's root widget (+0x138 in 1.09.1231; not where the MODS window keeps it) */
  if (!window || !is_obj(window, O.cur_off + 0x18)) return NULL;
  void *r = *(void **)((uint8_t *)window + O.root_off);
  return is_obj(r, 0x160) ? r : NULL;
}
static void *ms_root(void) { return ms_root_of(g_ms_window); }
static void ms_ours(int v) {   /* the tab's widgets (not the tab) on or off */
  void *root = ms_root();
  if (!root) return;
  static const char *W[] = {"tdfmm_set_label", "tdfmm_set_mods", "tdfmm_set_page", "tdfmm_set_none"};
  for (size_t k = 0; k < 4; k++) {
    void *w = adv_w(root, W[k]);
    if (w) set_visible(w, v && (k < 3 ? g_nms > 0 : g_nms == 0));
  }
}
static void ms_call_close(void) {
  if (g_ms_opened < 0) return;
  ms_mod *m = &g_ms[g_ms_opened];
  g_ms_opened = -1, g_nms_listened = 0;
  logf_("settings: %s: close", m->name);
  if (m->p.close) m->p.close(m->p.ctx);
}
static void ms_call_open(int i) {
  void *root = ms_root(), *page = root ? adv_w(root, "tdfmm_set_page") : NULL;
  if (i < 0 || i >= g_nms || !page) return;
  ms_call_close();
  g_ms_cur = g_ms_opened = i;
  logf_("settings: %s: open", g_ms[i].name);
  if (g_ms[i].p.open) g_ms[i].p.open(g_ms[i].p.ctx, page, g_ms_window);
}
/* the stand-in page: the game calls its +0x40 to show it and +0x18 to hide it; every other slot does nothing */
static uintptr_t ms_nop(void *self, void *a, void *b, void *c) { (void)self, (void)a, (void)b, (void)c; return 0; }
static uintptr_t ms_hide(void *self) {
  (void)self;
  ms_call_close();
  ms_ours(0);
  g_ms_active = 0;
  return 0;
}
static uintptr_t ms_show(void *self) {
  (void)self;
  g_ms_active = 1;
  ms_ours(1);
  if (g_nms) ms_call_open(g_ms_cur >= 0 && g_ms_cur < g_nms ? g_ms_cur : 0);
  return 0;
}
static void *g_ms_vt[64];
static void *g_ms_page[2] = {g_ms_vt, NULL};
typedef void (*select_fn)(void *window, void *entry);
static void fs_call(fn_impl *self, void *a1, size_t *index);
static const void *fs_type(fn_impl *self) { (void)self; static const char ti[32] = "tdfmm_settings_handler"; return ti; }
static void *FS_VT[6] = {(void *)fi_copy, (void *)fi_copy, (void *)fs_call, (void *)fs_type, (void *)fi_delete, (void *)fi_get};
static void fs_call(fn_impl *self, void *a1, size_t *index) {   /* a mod picked in the drop-down */
  (void)self, (void)a1;
  size_t i = index ? *index : 999;
  if (i < (size_t)g_nms && g_ms_active && (int)i != g_ms_opened) ms_call_open((int)i);
}
static void ms_fill(void) {   /* once per window: the drop-down's entries and handler, the fixed texts */
  void *root = ms_root();
  if (!root || g_ms_filled) return;
  void *c = adv_combo(root, "tdfmm_set_mods");
  if (!c) return;
  for (int i = 0; i < g_nms; i++) adv_add(c, g_ms[i].name);
  struct { fn_impl impl; uint8_t pad[0x38 - sizeof(fn_impl)]; fn_impl *ptr; } fn;
  memset(&fn, 0, sizeof fn);
  fn.impl.vt = FS_VT, fn.impl.window = NULL, fn.ptr = &fn.impl;
  void *conn[2] = {0, 0};
  ((connect_fn)(G + RVA_COMBO_CONNECT))((uint8_t *)c + 0x1d0, conn, &fn, NULL);
  if (g_nhandles < 256) { g_handles[g_nhandles][0] = conn[0]; g_handles[g_nhandles][1] = conn[1]; g_nhandles++; }
  if (g_nms) combo_select((uint8_t *)c, (size_t)(g_ms_cur >= 0 && g_ms_cur < g_nms ? g_ms_cur : 0));
  adv_text(root, "tdfmm_set_label", "Mod");
  adv_text(root, "tdfmm_set_none", "No enabled mod has a settings page. Mods with code can add one (see MODDING.md in the manager's folder).");
  g_ms_filled = 1;
}
static void ms_tick(uint8_t *btn, int on) {   /* our tab ticked or not, as the game's select does it for its tabs */
  if (!btn || !readable(btn, 0x2d0)) return;
  if (btn[0x26c] != (on != 0)) { btn[0x26c] = (uint8_t)(on != 0); ((redraw_fn)(G + RVA_BUTTON_REDRAW))(btn, 0); }
  uint32_t col = *(uint32_t *)((uint8_t *)g_ms_window + O.cur_off - (on ? 0x20 : 0x1c));   /* +0x158 ticked, +0x15c not */
  *(uint32_t *)(btn + 0x2c8) = col;
  uint8_t *tx = *(uint8_t **)(btn + 0x278);
  if (tx && readable(tx, 0x1a8) && *(uint32_t *)(tx + 0x1a0) != col) *(uint32_t *)(tx + 0x1a0) = col, tx[0x188] = 1;
}
static void ms_init(void *self) {   /* a settings window seen: wire and fill our tab, hide our widgets */
  if (self != g_ms_window) g_ms_filled = 0, g_ms_opened = -1;
  g_ms_window = self, g_ms_active = 0;
  void *root = ms_root_of(self);
  uint8_t *tab = root ? (uint8_t *)adv_w(root, "tdfmm_set_tab") : NULL;
  static int said;
  if (!tab) {   /* the layout without our tab (not written, or a mod's copy): nothing of ours here */
    if (!said++) logf_("settings: the settings window opened without the MODS tab (%s)", root ? "not in its layout" : "no root widget");
    return;
  }
  if (!said++) logf_("settings: the settings window opened; MODS tab found");
  g_ms_entry[0] = tab, g_ms_entry[1] = g_ms_page, g_ms_entry[2] = NULL;
  if (tab[0x5c]) {
    uint8_t *ls = *(uint8_t **)(tab + 0xb0);
    int wired = 0;
    if (ls) { void **bb = *(void ***)(ls + 8), **e = *(void ***)(ls + 0x10); for (void **p = bb; bb && p < e; p++) if (*p == self) wired = 1; }
    if (!wired) ((add_listener_fn)(G + RVA_ADD_LISTENER))(tab, self);
  }
  ms_fill();
  ms_ours(0);
  ms_tick(tab, 0);
}
static uintptr_t ms_hook_open(void *self, void *a, void *b, void *c) {
  uintptr_t r = g_ms_open(self, a, b, c);
  ms_init(self);
  return r;
}
static uintptr_t ms_hook_click(void *self, void *a, void *b, void *c) {
  if (self != g_ms_window) ms_init(self);   /* opened without passing our open hook */
  if (self == g_ms_window && a && a == g_ms_entry[0]) {
    if (!g_ms_active) ((select_fn)(G + O.select))(self, g_ms_entry);
    return 0;
  }
  if (self == g_ms_window && g_ms_active && a && g_ms_opened >= 0 && g_ms[g_ms_opened].p.click)
    for (int k = 0; k < g_nms_listened; k++)
      if (g_ms_listened[k] == a) { g_ms[g_ms_opened].p.click(g_ms[g_ms_opened].p.ctx, a); break; }   /* the mod's own button */
  return g_ms_click(self, a, b, c);
}
static uintptr_t ms_hook_close(void *self, void *a, void *b, void *c) {
  uintptr_t r = g_ms_close(self, a, b, c);   /* hides the current page: ours too, through its stand-in */
  if (self == g_ms_window && g_ms_active) ms_hide(NULL);
  return r;
}
static void ms_start(void) {
  char why[256];
  if (!resolve_options(G, (uint64_t)(uintptr_t)G, &O, why, sizeof why)) { logf_("settings: no MODS tab for this game build: %s", why); return; }
  for (int k = 0; k < 64; k++) g_ms_vt[k] = (void *)ms_nop;
  g_ms_vt[0x18 / 8] = (void *)ms_hide, g_ms_vt[0x40 / 8] = (void *)ms_show;
  void **vt = (void **)(G + O.vt);
  int k0 = g_nundo;
  if (!patch_slot(vt + O.click_slot, (void *)ms_hook_click, &g_ms_click) || !patch_slot(vt + O.open_slot, (void *)ms_hook_open, &g_ms_open) ||
      !patch_slot(vt + O.close_slot, (void *)ms_hook_close, &g_ms_close)) {
    undo_from(k0);
    logf_("settings: couldn't hook the settings window (error %lu): no MODS tab", GetLastError());
    return;
  }
  g_ms_on = 1;
  logf_("settings: the MODS tab is on (settings window slots %d, %d, %d hooked)", O.click_slot, O.open_slot, O.close_slot);
}
int ui_settings_on(void) { return g_ms_on; }
/* the core's exports (core.cpp) */
int ui_settings_register(const tdfmm_settings_page *p) {
  if (!p || p->size < sizeof(tdfmm_settings_page) || !p->name || !p->name[0]) return 1;
  if (g_nms >= 32) { logf_("settings: more than 32 settings pages: %s left out", p->name); return 1; }
  for (int i = 0; i < g_nms; i++) if (!strcmp(g_ms[i].name, p->name)) { logf_("settings: %s registered twice: the first kept", p->name); return 1; }
  ms_mod *m = &g_ms[g_nms++];
  snprintf(m->name, sizeof m->name, "%s", p->name);
  m->p = *p;
  m->p.name = m->name;
  g_ms_filled = 0;   /* refill the drop-down at the next opening */
  logf_("settings: page registered: %s", m->name);
  return 0;
}
int ui_settings_listen(void *button) {   /* clicks on a mod's button reach its page's click() */
  uint8_t *btn = (uint8_t *)button;
  if (!g_ms_on || !g_ms_window || g_ms_opened < 0 || !btn || !is_obj(btn, 0x160) || !btn[0x5c] || g_nms_listened >= 64) return 1;
  ((add_listener_fn)(G + RVA_ADD_LISTENER))(btn, g_ms_window);
  g_ms_listened[g_nms_listened++] = btn;
  return 0;
}

/* called by the core at plugin load (game.dll loaded, main thread). 1: the drop-downs are on, so the core writes
   their layouts into the composite; 0: off for this session (logged), the MODS menu stays as the game has it. */
int ui_start(const tdfmm_host *host) {
  H = host;
  G = (uint8_t *)GetModuleHandleA("game.dll");
  if (!G) { logf_("drop-downs: game.dll not loaded: off"); return 0; }
  g_image_size = ((IMAGE_NT_HEADERS64 *)(G + ((IMAGE_DOS_HEADER *)G)->e_lfanew))->OptionalHeader.SizeOfImage;
  ui_addrs a;
  char why[256];
  ULONGLONG t0 = GetTickCount64();
  if (!resolve_ui(G, (uint64_t)(uintptr_t)G, &a, why, sizeof why)) {
    logf_("drop-downs: off for this game build (%u): %s. Merging is not affected.", pe_timestamp(G), why);
    return 0;
  }
  RVA_ROW_UPDATE = a.row_update, RVA_CALLSITE = a.row_callsite, RVA_FIND_CHILD = a.find_child, RVA_COMBO_ADD = a.combo_add;
  RVA_LIST_SELECT = a.list_select, RVA_LIST_TEXT = a.list_text, RVA_EDIT_SETTEXT = a.edit_settext;
  RVA_COMBO_CONNECT = a.combo_connect, RVA_COMBO_VTABLE = a.combo_vt, RVA_SET_TEXT = a.set_text, RVA_ROW_VTABLE = a.row_vt;
  RVA_ADD_LISTENER = a.add_listener, RVA_BUTTON_REDRAW = a.button_redraw;
  RVA_SEL_FUNCTOR_VT = a.sel_functor_vt, RVA_SEL_CALL = a.sel_call, RVA_RESTORE_SEL = a.restore_sel;
  RVA_RESTORE_CALLSITE = a.restore_callsite, RVA_WIN_CLICK = a.win_click, RVA_ASK_VTABLE = a.ask_vtable;
  RVA_ASK_CALL = a.ask_call, RVA_WINDOW_VTABLE = a.window_vt;
  OFF_BACK = a.back_off, OFF_RECS = a.rec_vec_off, OFF_ENABLED = a.rec_enabled_off, OFF_INDEX = a.rec_index_off, CLICK_SLOT = a.click_slot;
  logf_("drop-downs: game.dll build %u: all %d addresses and offsets found in %llu ms", pe_timestamp(G), 27, (unsigned long long)(GetTickCount64() - t0));
  {   /* the manager's own folder: the last part of its mod folder */
    char m[512];
    WideCharToMultiByte(CP_UTF8, 0, host->mod_dir, -1, m, sizeof m, NULL, NULL);
    char *b = m + strlen(m);
    while (b > m && b[-1] != '\\' && b[-1] != '/') b--;
    snprintf(g_manager_folder, sizeof g_manager_folder, "%s", b);
  }
  load_types();
  /* check first, then change: any failure below puts back what was changed and leaves the menu as the game has it */
  if (!call_site_ok(RVA_CALLSITE, RVA_ROW_UPDATE, "the MODS list's row update") ||
      !call_site_ok(RVA_RESTORE_CALLSITE, RVA_RESTORE_SEL, "the list rebuild's selection restore"))
    return 0;
  uint8_t *page = near_page();
  if (!page) { logf_("drop-downs: no memory near game.dll: off"); return 0; }
  put_stub(page, (void *)hook_row_update);
  put_stub(page + 16, (void *)hook_restore);
  DWORD old;
  if (!VirtualProtect(page, 4096, PAGE_EXECUTE_READ, &old)) { VirtualFree(page, 0, MEM_RELEASE); logf_("drop-downs: can't prepare the jump stubs: off"); return 0; }
  void **wvt = (void **)(G + RVA_WINDOW_VTABLE), **avt = (void **)(G + RVA_ASK_VTABLE);
  int ok = patch_call(RVA_CALLSITE, page) && patch_call(RVA_RESTORE_CALLSITE, page + 16) &&
           patch_slot(wvt + CLICK_SLOT, (void *)hook_wclick, &g_wclick) &&   /* resolve_ui found BACK's handler there */
           patch_slot((void **)(G + RVA_SEL_FUNCTOR_VT + 16), (void *)hook_sel_call, &g_sel_orig);
  if (!ok) {
    DWORD e = GetLastError();
    undo_all();
    VirtualFree(page, 0, MEM_RELEASE);
    g_wclick = NULL, g_sel_orig = NULL;
    logf_("drop-downs: couldn't change the game's code or tables (error %lu): everything put back, off", e);
    return 0;
  }
  /* the restart dialog's answer (resolve_ui checked the slot): optional; without it, picks are saved at BACK */
  if (!patch_slot(avt + 2, (void *)hook_ask, &g_ask)) {
    g_ask = NULL;
    logf_("drop-downs: can't hook the restart dialog: picks are saved at BACK");
  }
  logf_("drop-downs: on (the MODS list's rows and selection, BACK and the restart dialog hooked)");
  ms_start();
  return 1;
}
