/* resolve.h - what the drop-down code needs from game.dll, as RVAs (📄5.3j) */
#ifndef TDFMM_RESOLVE_H
#define TDFMM_RESOLVE_H
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct {
  uint32_t find_child, combo_add, list_select, list_text, edit_settext, combo_connect, set_text, add_listener, button_redraw;
  uint32_t row_update, row_callsite, restore_sel, restore_callsite, sel_call, sel_functor_vt;
  uint32_t win_click, ask_call, ask_vtable;
  uint32_t window_vt, combo_vt, row_vt;
  int click_slot;                 /* BACK's handler: its slot in ModsManagerWindow's vtable */
  uint32_t back_off;              /* window: the BACK button */
  uint32_t rec_vec_off;           /* window: the mod records (shared pointers, 16 bytes each), end at +8 */
  uint32_t rec_enabled_off;       /* record: enabled now (byte); +1: enabled when the window opened */
  uint32_t rec_index_off;         /* record: its place in the list when the window opened (int32) */
} ui_addrs;
/* img: game.dll as mapped (the module base, or a mapped copy); base: the image's load address (for absolute
   pointers in .rdata). Returns 1 with every field set, or 0 with `why` saying what wasn't found. */
int resolve_ui(const uint8_t *img, uint64_t base, ui_addrs *a, char *why, size_t whyn);
uint32_t pe_timestamp(const uint8_t *img);

/* the game's settings window, for the MODS tab (📄5.3o "R1 findings"); separate, so a miss only turns that tab off */
typedef struct {
  uint32_t vt;                    /* Leonardo::MainOptionsMenu's vtable */
  int click_slot, open_slot, close_slot;   /* button clicks; opening (ticks the saved tab); closing (hides the page) */
  uint32_t select;                /* select(window, entry): untick the current tab and hide its page, show entry's */
  uint32_t tabs_off;              /* window: the tab entries (button, page, page's control block; 0x18 each), end at +8 */
  uint32_t cur_off;               /* window: the current entry's button; +8 its page, +0x10 its control block */
  uint32_t root_off;              /* window: its root widget (the game finds its tabs under it) */
} opt_addrs;
int resolve_options(const uint8_t *img, uint64_t base, opt_addrs *o, char *why, size_t whyn);
#ifdef __cplusplus
}
#endif
#endif
