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
    RVA_EDIT_SETTEXT, RVA_COMBO_CONNECT, RVA_COMBO_VTABLE, RVA_SET_TEXT, RVA_ROW_VTABLE, RVA_SEL_FUNCTOR_VT,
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
typedef void (*sel_call_fn)(void *self, void *a, void *b, void *c);
typedef void *(*list_item_fn)(void *list, size_t i);

static const char *MODES[] = {"Merge", "Add only", "Replace"};
#define MODE_DEFAULT 2   /* Replace: as without the manager, until the player picks Merge or Add only (user, 2 Dec) */

/* ---- load types saved in <user data>\mods\tdfmm.json, the file the merge engine reads (📄5.3f):
   { "<mod folder>": { "mode": "merge" | "append" | "replace", ... }, ... }. A mod without an entry shows its author's
   default (its mod.json "tdfmm": { "mode": ... }), else Replace. Read and written through the engine's JSON code
   (types_json.cpp); a save keeps anything else in the file (e.g. per-file "files" overrides). */
#define MAXMODS 512
static struct { char folder[128]; int mode, open_mode, user; } g_modes[MAXMODS];
static int g_nmodes;
static void types_path(wchar_t *out, size_t n) { wfmt(out, n, L"%ls\\mods\\tdfmm.json", H->user_dir); }
static int find_mode(const char *f) {
  for (int i = 0; i < g_nmodes; i++) if (!strcmp(g_modes[i].folder, f)) return i;
  return -1;
}
static int add_mode(const char *f, int m, int user) {
  if (g_nmodes >= MAXMODS) return -1;
  snprintf(g_modes[g_nmodes].folder, 128, "%s", f);
  g_modes[g_nmodes].mode = g_modes[g_nmodes].open_mode = m, g_modes[g_nmodes].user = user;
  return g_nmodes++;
}
static void got_type(void *ctx, const char *f, int m) {
  int *count = (int *)ctx;
  if (find_mode(f) < 0 && add_mode(f, m, 1) >= 0) ++*count;
}
static void load_types(void) {   /* at plugin load: the player's saved picks */
  wchar_t p[1024];
  int count = 0;
  types_path(p, 1024);
  int r = tj_load(p, got_type, &count);
  if (r == -1) logf_("drop-downs: no tdfmm.json yet: every mod shows its author's load type, else Replace");
  else if (r == -2) logf_("drop-downs: tdfmm.json is not a JSON object: ignored (it will be kept as tdfmm.json.bad at the first save)");
  else logf_("drop-downs: tdfmm.json: %d saved load type%s", count, count == 1 ? "" : "s");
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
  for (int i = 0; i < g_nmodes; i++) g_modes[i].open_mode = g_modes[i].mode;
}
static int types_commit(void) {
  int k = 0;
  for (int i = 0; i < g_nmodes; i++)
    if (g_modes[i].mode != g_modes[i].open_mode) save_type(g_modes[i].folder, g_modes[i].mode), g_modes[i].open_mode = g_modes[i].mode, g_modes[i].user = 1, k++;
  return k;
}
static int types_discard(void) {
  int k = 0;
  for (int i = 0; i < g_nmodes; i++)
    if (g_modes[i].mode != g_modes[i].open_mode) {
      logf_("drop-downs: load type of %s back to %s (not saved)", g_modes[i].folder, tj_mode_key(g_modes[i].open_mode));
      g_modes[i].mode = g_modes[i].open_mode, k++;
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
  for (const char *q = g_folders; *q; q += strlen(q) + 1) if (!strcmp(q, f)) return 1;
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
  if (t && has_type(f) && !g_off) set_text(t, MODES[mode_of(f)]);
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

static void fi_call(fn_impl *self, void *a1, size_t *index) {
  (void)a1;
  size_t i = index ? *index : 99;
  void *row = selected_row(self->window);
  char f[128] = "";
  if (row) folder_of(*(uint8_t **)((uint8_t *)row + 0x1a0), f, sizeof f);
  if (!f[0] || i > 2) { logf_("drop-downs: drop-down changed to index %llu, but no mod is selected", (unsigned long long)i); return; }
  set_mode(f, (int)i);
  row_show(row);
  logf_("drop-downs: load type of %s set to %s", f, MODES[i]);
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
    for (int i = 0; i < 3; i++) {
      msvc_string t;
      sso(&t, MODES[i]);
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
  if (!has_type(f)) return;
  combo_select(c, (size_t)mode_of(f));
  logf_("drop-downs: selected %s: drop-down shows %s", f, MODES[mode_of(f)]);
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
    if (i >= 0 && g_modes[i].mode != g_modes[i].open_mode) { if (!k++) snprintf(first, n, "%s", f); }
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

/* the MODS window opened (its list built): a pick not saved when the last window went away is dropped, and the
   types now are what a restart is measured against */
static void window_opened(void *window) {
  if (g_window == window) return;
  g_window = window, g_asking = 0;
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
static undo_t g_undo[8];
static int g_nundo;
static int poke(void *at, const void *bytes, int n, int code) {
  DWORD old;
  if (g_nundo >= 8 || n > 8 || !VirtualProtect(at, (SIZE_T)n, code ? PAGE_EXECUTE_READWRITE : PAGE_READWRITE, &old)) return 0;
  undo_t *u = &g_undo[g_nundo++];
  u->at = (uint8_t *)at, u->n = n;
  memcpy(u->old, at, (size_t)n);
  memcpy(at, bytes, (size_t)n);
  VirtualProtect(at, (SIZE_T)n, old, &old);
  if (code) FlushInstructionCache(GetCurrentProcess(), at, (SIZE_T)n);
  return 1;
}
static void undo_all(void) {
  for (int i = g_nundo - 1; i >= 0; i--) {
    DWORD old;
    if (VirtualProtect(g_undo[i].at, (SIZE_T)g_undo[i].n, PAGE_EXECUTE_READWRITE, &old)) {
      memcpy(g_undo[i].at, g_undo[i].old, (size_t)g_undo[i].n);
      VirtualProtect(g_undo[i].at, (SIZE_T)g_undo[i].n, old, &old);
      FlushInstructionCache(GetCurrentProcess(), g_undo[i].at, (SIZE_T)g_undo[i].n);
    }
  }
  g_nundo = 0;
}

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
  RVA_SEL_FUNCTOR_VT = a.sel_functor_vt, RVA_SEL_CALL = a.sel_call, RVA_RESTORE_SEL = a.restore_sel;
  RVA_RESTORE_CALLSITE = a.restore_callsite, RVA_WIN_CLICK = a.win_click, RVA_ASK_VTABLE = a.ask_vtable;
  RVA_ASK_CALL = a.ask_call, RVA_WINDOW_VTABLE = a.window_vt;
  OFF_BACK = a.back_off, OFF_RECS = a.rec_vec_off, OFF_ENABLED = a.rec_enabled_off, OFF_INDEX = a.rec_index_off, CLICK_SLOT = a.click_slot;
  logf_("drop-downs: game.dll build %u: all %d addresses and offsets found in %llu ms", pe_timestamp(G), 25, (unsigned long long)(GetTickCount64() - t0));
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
  return 1;
}
