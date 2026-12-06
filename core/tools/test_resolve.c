/* test_resolve.c - runs resolve.c on a mapped game.dll image dumped to a file (tools/dump_image.py) and prints
   what it found, for comparing with the known RVAs of a build (📄5.3j). */
#include <stdio.h>
#include <stdlib.h>
#include "../resolve.h"
int main(int argc, char **argv) {
  if (argc < 3) { fprintf(stderr, "test_resolve <mapped image> <image base hex>\n"); return 2; }
  FILE *f = fopen(argv[1], "rb");
  if (!f) return 2;
  fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
  uint8_t *img = malloc(n);
  if (fread(img, 1, n, f) != (size_t)n) return 2;
  fclose(f);
  ui_addrs a; char why[256];
  int ok = resolve_ui(img, strtoull(argv[2], 0, 16), &a, why, sizeof why);
  printf("build %u: %s %s\n", pe_timestamp(img), ok ? "resolved" : "NOT resolved:", why);
#define P(x) printf("%-18s 0x%x\n", #x, a.x)
  P(find_child); P(combo_add); P(list_select); P(list_text); P(edit_settext); P(combo_connect); P(set_text); P(add_listener); P(button_redraw);
  P(row_update); P(row_callsite); P(restore_sel); P(restore_callsite); P(sel_call); P(sel_functor_vt);
  P(win_click); P(ask_call); P(ask_vtable); P(window_vt); P(combo_vt); P(row_vt); P(back_off); P(rec_vec_off); P(rec_enabled_off); P(rec_index_off);
  printf("%-18s %d\n", "click_slot", a.click_slot);
  return !ok;
}
