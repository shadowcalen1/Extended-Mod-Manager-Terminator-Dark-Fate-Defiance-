/* resolve.c - finds what the load-type code (ui.c) needs in a loaded game.dll, without fixed addresses or field
   offsets (📄5.3j). Plain C over the mapped image, no Windows calls, so tools/test_resolve.c runs it offline on any
   build. Checked on 1.09.1220 (Sept 2026) and the Workshop beta 1.09.1231; written to survive what changed between
   them (function prologues, the mod record's layout), since GOG builds can't be tested.

   - Small GUI functions (find a child, a drop-down's add/select, set a text, connect a signal) and the MODS list's
     selection restore: byte patterns (sigs.h, tools/make_sigs.py), each unique in every build checked.
   - Everything else by structure:
     - BACK's click handler: the function that loads the string "save_changes_restart_message"; its place in the
       MODS window's vtable (found through RTTI) is the slot to hook. Its first lines give the offsets the game itself
       uses: the BACK button (cmp rdx,[rcx+X]), the mod records (mov r,[rcx+X] / [rcx+X+8]), a record's enabled flag
       and its value at opening (cmp byte [r+E] vs movzx [r+E+1]) and its place (movsxd [r+P]).
     - The restart dialog's handler: the first lea of a std::function vtable in that click handler; slot 2.
     - The selection update: the restore's tail jump; the list's selection handler is the one
       "mov rcx,[rcx+8]; jmp <it>" stub, and its vtable the one .rdata slot pointing at that stub.
     - The row update: in the function that calls the restore (the list rebuild), the one called function that
       starts by reading the row's mod record ([rcx+0x1a0]) and a child pointer ([rcx+0x1d8]).
     - The class vtables (ModsManagerWindow, GuiComboWidget, ModListItem): through their RTTI names.
   Any miss, or more than one candidate: off for this build, with the reason; the merge is never affected. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "resolve.h"
#include "sigs.h"

typedef struct { uint32_t va, size; } sec_t;
static const uint8_t *nt(const uint8_t *img) { return img + *(const uint32_t *)(img + 0x3c); }
static int section(const uint8_t *img, const char *name, sec_t *out) {
  const uint8_t *pe = nt(img);
  if (memcmp(pe, "PE\0\0", 4)) return 0;
  uint16_t nsec = *(const uint16_t *)(pe + 6), opt = *(const uint16_t *)(pe + 20);
  const uint8_t *s = pe + 24 + opt;
  for (int i = 0; i < nsec; i++, s += 40)
    if (!strncmp((const char *)s, name, 8)) { out->size = *(const uint32_t *)(s + 8), out->va = *(const uint32_t *)(s + 12); return 1; }
  return 0;
}
uint32_t pe_timestamp(const uint8_t *img) { return *(const uint32_t *)(nt(img) + 8); }
static int in(sec_t s, uint64_t rva) { return rva >= s.va && rva < (uint64_t)s.va + s.size; }

/* the function containing `rva`, from .pdata (x64 unwind data), following chained entries to the function's start */
static int func_range(const uint8_t *img, uint32_t rva, uint32_t *begin, uint32_t *end) {
  const uint8_t *opt = nt(img) + 24;
  uint32_t dir = *(const uint32_t *)(opt + 112 + 3 * 8), dsz = *(const uint32_t *)(opt + 112 + 3 * 8 + 4);
  const uint32_t *rf = (const uint32_t *)(img + dir);
  size_t n = dsz / 12, lo = 0, hi = n;
  while (lo < hi) {
    size_t mid = (lo + hi) / 2;
    if (rf[mid * 3 + 1] <= rva) lo = mid + 1;
    else if (rf[mid * 3] > rva) hi = mid;
    else { lo = mid; break; }
  }
  if (lo >= n || rf[lo * 3] > rva || rf[lo * 3 + 1] <= rva) return 0;
  const uint32_t *e = rf + lo * 3;
  *end = e[1];
  for (int guard = 0; guard < 16; guard++) {
    const uint8_t *ui = img + (e[2] & ~1u);
    if (!((ui[0] >> 3) & 4)) break;   /* UNW_FLAG_CHAININFO: the primary entry follows the unwind codes */
    e = (const uint32_t *)(ui + 4 + ((ui[2] + 1) & ~1) * 2);
  }
  *begin = e[0];
  return 1;
}

/* every match of a masked pattern in a section; returns how many (stops counting at 2) */
static int find_sig(const uint8_t *img, sec_t t, const sig_t *s, uint32_t *at) {
  int a = 0;
  while (a < s->n && !s->m[a]) a++;
  int hits = 0;
  const uint8_t *p = img + t.va, *end = img + t.va + t.size - s->n;
  for (const uint8_t *q = p; q <= end; q++) {
    q = memchr(q + a, s->b[a], (size_t)(end - q) + 1);
    if (!q) break;
    q -= a;
    int k = 0;
    while (k < s->n && (!s->m[k] || q[k] == s->b[k])) k++;
    if (k == s->n) { if (hits++ == 0) *at = (uint32_t)(q - img); if (hits > 1) break; }
  }
  return hits;
}
/* the one E8 call to `target` in .text, or 0 (none or several) */
static uint32_t only_call_to(const uint8_t *img, sec_t t, uint32_t target, int *count) {
  uint32_t hit = 0;
  *count = 0;
  for (uint32_t i = t.va; i + 5 <= t.va + t.size; i++)
    if (img[i] == 0xe8 && i + 5 + *(const int32_t *)(img + i + 1) == target) { hit = i; ++*count; }
  return *count == 1 ? hit : 0;
}
/* the vtable of a class, by its RTTI name (".?AVName@Ns@@"): type descriptor -> complete object locator -> the
   .rdata slot pointing at it -> the vtable right after (x64: COL fields are image-relative) */
static uint32_t vtable_of(const uint8_t *img, uint64_t base, sec_t rd, sec_t dt, const char *rtti) {
  size_t n = strlen(rtti) + 1;
  uint32_t td = 0;
  for (uint32_t i = dt.va; i + n <= dt.va + dt.size; i++)
    if (img[i] == '.' && !memcmp(img + i, rtti, n)) { td = i - 16; break; }
  if (!td) return 0;
  for (uint32_t c = rd.va; c + 24 <= rd.va + rd.size; c += 4) {
    const uint32_t *col = (const uint32_t *)(img + c);
    if (col[0] != 1 || col[1] != 0 || col[3] != td || col[5] != c) continue;
    uint64_t want = base + c;
    for (uint32_t v = rd.va; v + 8 <= rd.va + rd.size; v += 8)
      if (*(const uint64_t *)(img + v) == want) return v + 8;
  }
  return 0;
}
/* a C string in .rdata, NUL before and after */
static uint32_t rdata_string(const uint8_t *img, sec_t rd, const char *s) {
  size_t n = strlen(s) + 1;
  for (uint32_t i = rd.va + 1; i + n <= rd.va + rd.size; i++)
    if (img[i] == (uint8_t)s[0] && img[i - 1] == 0 && !memcmp(img + i, s, n)) return i;
  return 0;
}
/* the one function loading `target` with a rip-relative lea; 0 if none or several */
static uint32_t only_func_loading(const uint8_t *img, sec_t t, uint32_t target, uint32_t *site) {
  uint32_t found = 0, b, e;
  for (uint32_t i = t.va; i + 7 <= t.va + t.size; i++)
    if ((img[i] & 0xf0) == 0x40 && img[i + 1] == 0x8d && (img[i + 2] & 0xc7) == 0x05 &&
        i + 7 + *(const int32_t *)(img + i + 3) == target) {
      if (!func_range(img, i, &b, &e)) return 0;
      if (found && found != b) return 0;
      found = b, *site = i;
    }
  return found;
}
/* a std::function vtable: six slots, all code */
static int code_vtable(const uint8_t *img, uint64_t base, sec_t t, sec_t rd, uint32_t v) {
  if (!in(rd, v) || !in(rd, (uint64_t)v + 48)) return 0;
  for (int k = 0; k < 6; k++) {
    uint64_t p = *(const uint64_t *)(img + v + 8 * k);
    if (p < base || !in(t, p - base)) return 0;
  }
  return 1;
}

int resolve_ui(const uint8_t *img, uint64_t base, ui_addrs *a, char *why, size_t whyn) {
  sec_t t, rd, dt;
  memset(a, 0, sizeof *a);
  why[0] = 0;
#define FAIL(...) do { snprintf(why, whyn, __VA_ARGS__); return 0; } while (0)
  if (!section(img, ".text", &t) || !section(img, ".rdata", &rd) || !section(img, ".data", &dt)) FAIL("game.dll has no .text/.rdata/.data");
  uint32_t got[NSIGS];
  for (int i = 0; i < NSIGS; i++) {
    uint32_t at = 0;
    int h = find_sig(img, t, &SIGS[i], &at);
    if (h != 1) FAIL("%s: %s", SIGS[i].name, h ? "matches more than once" : "not found");
    if (SIGS[i].ref_kind == 1) at = at + SIGS[i].ref_at + 5 + *(const int32_t *)(img + at + SIGS[i].ref_at + 1);
    else if (SIGS[i].ref_kind == 2) at = at + SIGS[i].ref_at + 7 + *(const int32_t *)(img + at + SIGS[i].ref_at + 3);
    got[i] = at;
  }
  a->find_child = got[S_FIND_CHILD], a->combo_add = got[S_COMBO_ADD], a->list_select = got[S_LIST_SELECT];
  a->list_text = got[S_LIST_TEXT], a->edit_settext = got[S_EDIT_SETTEXT], a->combo_connect = got[S_COMBO_CONNECT];
  a->set_text = got[S_SET_TEXT], a->restore_sel = got[S_RESTORE_SEL], a->add_listener = got[S_ADD_LISTENER], a->button_redraw = got[S_BUTTON_REDRAW];
  int n;
  uint32_t b, e;

  /* classes */
  if (!(a->window_vt = vtable_of(img, base, rd, dt, ".?AVModsManagerWindow@Leonardo@@"))) FAIL("ModsManagerWindow's vtable not found");
  if (!(a->combo_vt = vtable_of(img, base, rd, dt, ".?AVGuiComboWidget@Leonardo@@"))) FAIL("GuiComboWidget's vtable not found");
  if (!(a->row_vt = vtable_of(img, base, rd, dt, ".?AVModListItem@Leonardo@@"))) FAIL("ModListItem's vtable not found");

  /* BACK's click handler, its vtable slot, and the offsets it uses */
  uint32_t str = rdata_string(img, rd, "save_changes_restart_message"), site = 0;
  if (!str) FAIL("the string save_changes_restart_message not found");
  if (!(a->win_click = only_func_loading(img, t, str, &site))) FAIL("the function asking to restart not found (or several)");
  a->click_slot = -1;
  for (int k = 0; k < 64; k++)
    if (*(const uint64_t *)(img + a->window_vt + 8 * k) == base + a->win_click) { a->click_slot = k; break; }
  if (a->click_slot < 0) FAIL("the restart function isn't in ModsManagerWindow's vtable");
  {
    const uint8_t *c = img + a->win_click;
    int movs = 0, movzx = -1, cmp8 = -1;
    a->back_off = 0, a->rec_vec_off = 0, a->rec_enabled_off = 0, a->rec_index_off = 0;
    for (int i = 0; i + 7 < 0x80; i++) {
      int32_t d3 = *(const int32_t *)(c + i + 3), d2 = *(const int32_t *)(c + i + 2);
      if (!a->back_off && c[i] == 0x48 && c[i + 1] == 0x3b && (c[i + 2] & 0xc7) == 0x81 && ((c[i + 2] >> 3) & 7) == 2) a->back_off = (uint32_t)d3;  /* cmp rdx,[rcx+X] */
      else if ((c[i] == 0x48 || c[i] == 0x4c) && c[i + 1] == 0x8b && (c[i + 2] & 0xc7) == 0x81 && movs < 2) {  /* mov r,[rcx+X] */
        if (movs == 0) a->rec_vec_off = (uint32_t)d3, movs = 1;
        else if ((uint32_t)d3 == a->rec_vec_off + 8) movs = 2;
      } else if (c[i] == 0x0f && c[i + 1] == 0xb6 && (c[i + 2] >> 6) == 2 && (c[i + 2] & 7) != 4 && movzx < 0) movzx = *(const int32_t *)(c + i + 3);
      else if (c[i] == 0x38 && (c[i + 1] >> 6) == 2 && (c[i + 1] & 7) != 4 && cmp8 < 0) cmp8 = d2;
      else if ((c[i] & 0xf8) == 0x48 && c[i + 1] == 0x63 && (c[i + 2] >> 6) == 2 && (c[i + 2] & 7) != 4 && !a->rec_index_off) a->rec_index_off = (uint32_t)d3;
    }
    if (!a->back_off || movs != 2 || cmp8 < 0 || movzx != cmp8 + 1 || !a->rec_index_off)
      FAIL("the restart function's checks aren't as expected (BACK %#x, records %#x/%d, enabled %#x/%#x, place %#x)",
           a->back_off, a->rec_vec_off, movs, cmp8, movzx, a->rec_index_off);
    a->rec_enabled_off = (uint32_t)cmp8;
  }
  /* the restart dialog's handler: the first lea of a std::function vtable in the click handler */
  if (!func_range(img, a->win_click, &b, &e)) FAIL("no unwind data for the restart function");
  for (uint32_t i = b; i + 7 <= e && !a->ask_vtable; i++)
    if (img[i] == 0x48 && img[i + 1] == 0x8d && (img[i + 2] & 0xc7) == 0x05) {
      uint32_t v = i + 7 + *(const int32_t *)(img + i + 3);
      if (code_vtable(img, base, t, rd, v)) a->ask_vtable = v;
    }
  if (!a->ask_vtable) FAIL("the restart dialog's handler not found");
  a->ask_call = (uint32_t)(*(const uint64_t *)(img + a->ask_vtable + 16) - base);

  /* the selection: the restore's tail jump, the stub jumping there, and that stub's vtable */
  if (!func_range(img, a->restore_sel, &b, &e)) FAIL("no unwind data for the selection restore");
  uint32_t sel_upd = 0;
  for (uint32_t i = b; i + 5 <= e; i++)
    if (img[i] == 0xe9) {
      uint32_t tgt = i + 5 + *(const int32_t *)(img + i + 1), fb, fe;
      if ((tgt < b || tgt >= e) && in(t, tgt) && func_range(img, tgt, &fb, &fe) && fb == tgt) sel_upd = tgt;
    }
  if (!sel_upd) FAIL("the selection update (the restore's tail jump) not found");
  n = 0;
  for (uint32_t i = t.va; i + 9 <= t.va + t.size; i++)
    if (img[i] == 0x48 && img[i + 1] == 0x8b && img[i + 2] == 0x49 && img[i + 3] == 0x08 && img[i + 4] == 0xe9 &&
        i + 9 + *(const int32_t *)(img + i + 5) == sel_upd) a->sel_call = i, n++;
  if (n != 1) FAIL("selection handler stubs: %d, not 1", n);
  n = 0;
  for (uint32_t v = rd.va; v + 8 <= rd.va + rd.size; v += 8)
    if (*(const uint64_t *)(img + v) == base + a->sel_call) a->sel_functor_vt = v - 16, n++;
  if (n != 1) FAIL("selection handler vtables: %d, not 1", n);

  /* the row update: called by the list rebuild (the restore's caller), reads the row's record and a child first */
  if (!(a->restore_callsite = only_call_to(img, t, a->restore_sel, &n))) FAIL("calls to the selection restore: %d, not 1", n);
  if (!func_range(img, a->restore_callsite, &b, &e)) FAIL("no unwind data for the list rebuild");
  n = 0;
  for (uint32_t i = b; i + 5 <= e; i++) {
    if (img[i] != 0xe8) continue;
    uint32_t tgt = i + 5 + *(const int32_t *)(img + i + 1);
    if (!in(t, tgt) || tgt == a->row_update) continue;
    int rec = 0, child = 0;
    for (uint32_t k = tgt; k + 7 <= tgt + 0x40; k++) {
      if ((img[k] & 0xf0) == 0x40 && img[k + 1] == 0x8b && (img[k + 2] & 0xc7) == 0x81) {
        uint32_t d = *(const uint32_t *)(img + k + 3);
        if (d == 0x1a0) rec = 1;
        if (d == 0x1d8 && rec) child = 1;
      }
    }
    if (rec && child) { if (!n || a->row_update != tgt) n++; a->row_update = tgt; }
  }
  if (n != 1) FAIL("row update candidates in the list rebuild: %d, not 1", n);
  if (!(a->row_callsite = only_call_to(img, t, a->row_update, &n))) FAIL("calls to the row update: %d, not 1", n);
  return 1;
#undef FAIL
}

/* ---- the settings window (📄5.3o "R1 findings", 1.09.1231): its click handler walks the tab entries
   (mov rax,[rdi+tabs]; cmp r15,[rsi+rax]; ...; call select); select starts mov rcx,[rcx+cur]; ...; mov rax,[rbx+cur+8];
   opening calls select for the saved tab after walking the entries (mov rbx,[rcx+tabs]); closing starts
   cmp qword [rcx+cur],0 */
static int find_bytes(const uint8_t *img, uint32_t from, uint32_t to, const uint8_t *b, size_t n, uint32_t *at) {
  for (uint32_t i = from; i + n <= to; i++) if (!memcmp(img + i, b, n)) { *at = i; return 1; }
  return 0;
}
static int calls(const uint8_t *img, uint32_t from, uint32_t to, uint32_t target) {
  for (uint32_t i = from; i + 5 <= to; i++) if (img[i] == 0xe8 && i + 5 + *(const int32_t *)(img + i + 1) == target) return 1;
  return 0;
}
int resolve_options(const uint8_t *img, uint64_t base, opt_addrs *o, char *why, size_t whyn) {
#define FAIL(...) do { snprintf(why, whyn, __VA_ARGS__); return 0; } while (0)
  sec_t t, rd, dt;
  memset(o, 0, sizeof *o);
  why[0] = 0;
  if (!section(img, ".text", &t) || !section(img, ".rdata", &rd) || !section(img, ".data", &dt)) FAIL("game.dll has no .text/.rdata/.data");
  if (!(o->vt = vtable_of(img, base, rd, dt, ".?AVMainOptionsMenu@Leonardo@@"))) FAIL("MainOptionsMenu's vtable not found");
  int nslots = 0;
  uint32_t fn[64];
  for (; nslots < 64; nslots++) {
    uint64_t p = *(const uint64_t *)(img + o->vt + 8 * nslots);
    if (p < base || !in(t, p - base)) break;
    fn[nslots] = (uint32_t)(p - base);
  }
  /* the click handler: the slot with the tab loop */
  static const uint8_t LOOP[] = {0x4c, 0x3b, 0x3c, 0x06};   /* cmp r15,[rsi+rax] */
  o->click_slot = -1;
  for (int k = 0; k < nslots && o->click_slot < 0; k++) {
    uint32_t b, e, at;
    if (!func_range(img, fn[k], &b, &e) || b != fn[k]) continue;
    if (!find_bytes(img, b, e, LOOP, sizeof LOOP, &at)) continue;
    if (at < b + 7 || img[at - 7] != 0x48 || img[at - 6] != 0x8b || img[at - 5] != 0x87) continue;   /* mov rax,[rdi+tabs] */
    o->tabs_off = *(const uint32_t *)(img + at - 4);
    for (uint32_t i = at; i + 5 <= at + 24 && i + 5 <= e; i++)
      if (img[i] == 0xe8) { o->select = i + 5 + *(const int32_t *)(img + i + 1); break; }
    if (o->select) o->click_slot = k;
  }
  if (o->click_slot < 0) FAIL("the settings window's tab handler not found");
  /* select: mov rcx,[rcx+cur] early, then mov rax,[rbx+cur+8] */
  {
    uint32_t b, e, at;
    static const uint8_t MOVRCX[] = {0x48, 0x8b, 0x89};
    if (!func_range(img, o->select, &b, &e) || b != o->select || !find_bytes(img, b, b + 0x20, MOVRCX, 3, &at)) FAIL("the tab select function isn't as expected");
    o->cur_off = *(const uint32_t *)(img + at + 3);
    uint8_t want[7] = {0x48, 0x8b, 0x83};
    uint32_t page = o->cur_off + 8;
    memcpy(want + 3, &page, 4);
    if (!find_bytes(img, at, at + 0x20, want, 7, &at)) FAIL("the tab select function: no current page at +%x", page);
  }
  /* opening: walks the entries (mov rbx,[rcx+tabs]) and calls select; closing: cmp qword [rcx+cur],0 first */
  o->open_slot = o->close_slot = -1;
  for (int k = 0; k < nslots; k++) {
    uint32_t b, e, at;
    if (!func_range(img, fn[k], &b, &e) || b != fn[k] || k == o->click_slot) continue;
    uint8_t w1[7] = {0x48, 0x8b, 0x99};
    memcpy(w1 + 3, &o->tabs_off, 4);
    if (o->open_slot < 0 && find_bytes(img, b, b + 0x40, w1, 7, &at) && calls(img, b, e, o->select)) o->open_slot = k;
    uint8_t w2[8] = {0x48, 0x83, 0xb9};
    memcpy(w2 + 3, &o->cur_off, 4);
    w2[7] = 0;
    if (o->close_slot < 0 && find_bytes(img, b, b + 0x10, w2, 8, &at)) o->close_slot = k;
  }
  if (o->open_slot < 0 || o->close_slot < 0) FAIL("the settings window's open (%d) or close (%d) handler not found", o->open_slot, o->close_slot);
  /* the root widget: where the window's set-up looks for "ControlsOptionsButton" (lea rdx,name ... mov rcx,[reg+root]) */
  {
    uint32_t s = rdata_string(img, rd, "ControlsOptionsButton"), site = 0;
    if (!s || !only_func_loading(img, t, s, &site)) FAIL("the settings window's set-up not found");
    for (uint32_t i = site + 7; i + 7 <= site + 0x30; i++)
      if ((img[i] == 0x48 || img[i] == 0x49) && img[i + 1] == 0x8b && (img[i + 2] & 0xf8) == 0x88) { o->root_off = *(const uint32_t *)(img + i + 3); break; }
    if (!o->root_off || o->root_off > 0x1000) FAIL("the settings window's root widget not found");
  }
  return 1;
#undef FAIL
}
