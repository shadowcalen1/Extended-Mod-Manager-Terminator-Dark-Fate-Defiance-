// ui_layouts.cpp - the MODS window's layout with the load-type drop-down under ENABLE/DISABLE (📄5.3j; design
// 📄5.3h), written by the core into the composite at each rebuild, from what the game would load (vanilla or a mod's
// copy), only while the code is on (ui.c). Ported from the T4 pack's build_t4.py (write_layouts); since 1 Dec the
// row layout is the game's own (its ENABLED label shows the load type, set by ui.c). Layout files: one widget per
// line at column 0 ("name<TAB>type<TAB> x1, y1, x2, y2<TAB>..."), its properties on lines starting with 5 tabs, CRLF.
#include <string>
#include <vector>
#include "ui_layouts.hpp"

namespace {

std::vector<std::string> split(const std::string &t) {
  std::vector<std::string> v;
  size_t a = 0;
  for (;;) {
    size_t b = t.find("\r\n", a);
    if (b == std::string::npos) { v.push_back(t.substr(a)); return v; }
    v.push_back(t.substr(a, b - a));
    a = b + 2;
  }
}
std::string join(const std::vector<std::string> &v) {
  std::string s;
  for (size_t i = 0; i < v.size(); i++) s += (i ? "\r\n" : "") + v[i];
  return s;
}
std::string first_field(const std::string &l) { return l.substr(0, l.find('\t')); }
// a widget's lines: [i, j)
bool block(const std::vector<std::string> &v, const std::string &name, size_t &i, size_t &j) {
  for (i = 0; i < v.size(); i++)
    if (first_field(v[i]) == name) {
      for (j = i + 1; j < v.size() && !v[j].empty() && v[j][0] == '\t'; j++) {}
      return true;
    }
  return false;
}
bool has_widget(const std::vector<std::string> &v, const std::string &name) {
  size_t i, j;
  return block(v, name, i, j);
}

// the options menu's DifficultyCombo (1.09.1231 mainoptions.txt) with its tooltip type set to simple
const char *COMBO_PROPS[] = {
    "tooltip_type\tsimple", "enabled\ttrue", "scaled\tnone", "image_type\tnormal",
    "indent_tb\tindent_top 0 indent_bottom 0", "indent_lr\tindent_left 0 indent_right 0", "is_interactable\ttrue",
    "align\thcenter|vcenter", "edit_client_pic\tmainmenu\\button_list_background.dds",
    "list_client_pic\tmainoptions\\list_background_normal.dds", "highlight_pic\tmainoptions\\list_background_over.dds",
    "select_pic\tmainoptions\\list_background_pressed.dds", "selector_pic\tmainoptions\\slider_vertical_button_4px_n.dds",
    "sound_selected\tui\\over.wav", "sound_pressed\tui\\click3.wav", "arrow_select\tui\\over", "arrow_click\tui\\click3",
    "item_click\tui\\click", "item_height\t0", "font\torbitron_16_o.fnt", "hl_font\torbitron_bold_18_o.fnt",
    "color\t0xff9FC0C0", "hl_color\t0xffF0FCFF", "thumb_color\t0xffF0FCFF"};

void add_combo(std::vector<std::string> &out, const std::string &name, int x1, int y1, int x2, int y2) {
  out.push_back(name + "\tcombobox\t " + std::to_string(x1) + ", " + std::to_string(y1) + ", " + std::to_string(x2) + ", " +
                std::to_string(y2) + "\t\t\t\t");
  for (auto *p : COMBO_PROPS) out.push_back(std::string("\t\t\t\t\t") + p);
}
// a text label, its text set by the core (no "text" key: empty until then)
void add_text(std::vector<std::string> &out, const std::string &name, int x1, int y1, int x2, int y2, const char *align,
              const char *font, const char *color, bool single_line = true) {
  out.push_back(name + "\ttext\t " + std::to_string(x1) + ", " + std::to_string(y1) + ", " + std::to_string(x2) + ", " +
                std::to_string(y2) + "\t\t\t\t");
  for (std::string p : {"tooltip_type\tsimple", "enabled\ttrue", "scaled\tnone", "image_type\tnormal",
                        "indent_tb\tindent_top 0 indent_bottom 0", "indent_lr\tindent_left 4 indent_right 4",
                        "is_interactable\tfalse"})
    out.push_back("\t\t\t\t\t" + p);
  out.push_back(std::string("\t\t\t\t\talign\t") + align);
  out.push_back(std::string("\t\t\t\t\tfont\t") + font);
  out.push_back(std::string("\t\t\t\t\tsingle_line\t") + (single_line ? "true" : "false"));
  out.push_back(std::string("\t\t\t\t\tcolor\t") + color);
}
// a plain button with the game's generic button look (the label is a text over it that takes no clicks)
void add_button(std::vector<std::string> &out, const std::string &name, int x1, int y1, int x2, int y2) {
  out.push_back(name + "\tbutton\t " + std::to_string(x1) + ", " + std::to_string(y1) + ", " + std::to_string(x2) + ", " +
                std::to_string(y2) + "\t\t\t\t");
  for (std::string p : {"tooltip_type\tsimple", "enabled\ttrue", "scaled\tnone", "image_type\tnine slice",
                        "indent_tb\tindent_top 8 indent_bottom 8", "indent_lr\tindent_left 8 indent_right 8",
                        "is_interactable\ttrue", "image_normal\tmain\\button_generic_n.dds",
                        "image_selected\tmain\\button_generic_o.dds", "image_pressed\tmain\\button_generic_p.dds",
                        "image_disabled\tmain\\button_generic_off.dds", "mode\tnormal"})
    out.push_back("\t\t\t\t\t" + p);
}
// the list's semi-transparent backing (frames_new\frame_grey_black_40op.dds) and its border (encyclopedia\frame_1.dds)
void add_panel(std::vector<std::string> &out, const std::string &name, int x1, int y1, int x2, int y2) {
  auto head = [&](const std::string &n, int a, int b, int c, int d) {
    out.push_back(n + "\twidget\t " + std::to_string(a) + ", " + std::to_string(b) + ", " + std::to_string(c) + ", " + std::to_string(d) + "\t\t\t\t");
  };
  head(name + "_bg", x1 + 4, y1 + 4, x2 - 4, y2 - 4);
  for (std::string p : {"tooltip_type\tsimple", "enabled\ttrue", "scaled\tnone", "image_type\tnormal",
                        "indent_tb\tindent_top 0 indent_bottom 0", "indent_lr\tindent_left 0 indent_right 0",
                        "is_interactable\tfalse", "image\tframes_new\\frame_grey_black_40op.dds"})
    out.push_back("\t\t\t\t\t" + p);
  head(name, x1, y1, x2, y2);
  for (std::string p : {"tooltip_type\tsimple", "enabled\ttrue", "scaled\tnone", "image_type\tnine slice",
                        "indent_tb\tindent_top 4 indent_bottom 4", "indent_lr\tindent_left 4 indent_right 4",
                        "is_interactable\tfalse", "image\tencyclopedia\\frame_1.dds"})
    out.push_back("\t\t\t\t\t" + p);
}
// a check button as the game's own (DifficultyCustomPanel.txt PauseDisabledCheckBox, 226 x 36): its state at +0x26c
void add_check(std::vector<std::string> &out, const std::string &name, int x1, int y1, int x2, int y2) {
  out.push_back(name + "\tbutton\t " + std::to_string(x1) + ", " + std::to_string(y1) + ", " + std::to_string(x2) + ", " +
                std::to_string(y2) + "\t\t\t\t");
  for (std::string p : {"tooltip_type\tsimple", "enabled\ttrue", "scaled\tnone", "image_type\tnormal",
                        "indent_tb\tindent_top 0 indent_bottom 0", "indent_lr\tindent_left 0 indent_right 0",
                        "is_interactable\ttrue", "image_normal\tmainoptions\\checker_off.dds",
                        "image_selected\tmainoptions\\checker_off_o.dds", "image_pressed\tmainoptions\\checker_on.dds",
                        "image_pressed_sel\tmainoptions\\checker_on_o.dds", "sound_selected\tui\\over.wav",
                        "sound_pressed\tui\\click3.wav", "mode\tcheck"})
    out.push_back("\t\t\t\t\t" + p);
}
void append_block(std::string &t, const std::vector<std::string> &lines) {
  while (!t.empty() && (t.back() == '\r' || t.back() == '\n')) t.pop_back();
  t += "\r\n" + join(lines) + "\r\n";
}

}  // namespace

namespace tdfmm {

// the window: the drop-down under ENABLE/DISABLE (1102,737-1494,789), in the free space below it
bool edit_mods_manager_window(std::string &t, std::string &note) {
  auto v = split(t);
  if (has_widget(v, "tdfmm_load_type")) { note = "already has the drop-down (a mod's copy)"; return false; }
  size_t i, j;
  if (!block(v, "change_mod_status_enable", i, j) || v[i].find(" 1102, 737, 1494, 789") == std::string::npos) {
    note = "the ENABLE button isn't at 1102, 737, 1494, 789";
    return false;
  }
  std::vector<std::string> add;
  add_combo(add, "tdfmm_load_type", 1102, 797, 1494, 833);
  // the advanced mode (0.3, 📄5.3m §7, the design canvas of 4 Dec): ADVANCED... under the drop-down; the menu itself
  // fills the list and description area (426,116-1494,1010) and is shown by the core in their place: on the left a
  // table (class, files, load type, what you get) under the preset, on the right removals, checks and the load types,
  // under both a hint, RESET TO MOD DEFAULTS and APPLY. Our title covers the window's (Text1).
  if (block(v, "description_panel", i, j) && v[i].find(" 1106, 120, 1490, 730") != std::string::npos) {
    const char *LBL = "0xff9FC0C0", *HEAD = "0xffB4D9D9", *WARN = "0xffE0A43A", *DIM = "0x999CA4AA";
    const char *DIN = "DINPro_normal_18.fnt", *O16 = "orbitron_16_o.fnt", *O18 = "orbitron_18_o.fnt";
    add_button(add, "tdfmm_adv_button", 1102, 841, 1494, 889);
    add_text(add, "tdfmm_adv_button_text", 1116, 841, 1300, 889, "left|vcenter", O18, HEAD);
    add_text(add, "tdfmm_adv_button_sum", 1290, 841, 1482, 889, "right|vcenter", DIN, WARN);
    add_text(add, "tdfmm_adv_title", 80, 60, 1843, 96, "hcenter|vcenter", "uav_18_o.fnt", "0x809CA4AA");
    // full width, as the canvas (user, 5 Dec: "the boxes using the full width"): the window's title bar spans 80-1843
    add_panel(add, "tdfmm_adv_frame_l", 80, 116, 1190, 950);
    add_panel(add, "tdfmm_adv_frame_r", 1206, 116, 1840, 950);
    // the preset, above the load-type column; then class, files, load type, what you get
    add_text(add, "tdfmm_adv_preset_label", 100, 128, 390, 166, "left|vcenter", O16, DIM);
    add_combo(add, "tdfmm_adv_preset", 400, 130, 680, 164);
    add_text(add, "tdfmm_adv_preset_hint", 700, 122, 1176, 172, "left|vcenter", DIN, DIM);
    add_text(add, "tdfmm_adv_head_0", 100, 176, 300, 200, "left|vcenter", O16, DIM);
    add_text(add, "tdfmm_adv_head_1", 310, 176, 390, 200, "left|vcenter", O16, DIM);
    add_text(add, "tdfmm_adv_head_2", 400, 176, 680, 200, "left|vcenter", O16, DIM);
    add_text(add, "tdfmm_adv_head_3", 700, 176, 1176, 200, "left|vcenter", O16, DIM);
    for (int r = 0; r <= 12; r++) {   // the 12 classes, then Others (always loaded: no drop-down)
      int y = 206 + 54 * r;
      std::string n = std::to_string(r);
      add_text(add, "tdfmm_adv_label_" + n, 100, y, 300, y + 44, "left|vcenter", O18, HEAD);
      add_text(add, "tdfmm_adv_files_" + n, 310, y, 390, y + 44, "left|vcenter", DIN, LBL);
      if (r < 12) add_combo(add, "tdfmm_adv_class_" + n, 400, y + 4, 680, y + 40);
      else add_text(add, "tdfmm_adv_fixed_" + n, 400, y, 680, y + 44, "left|vcenter", DIN, LBL);
      add_text(add, "tdfmm_adv_note_" + n, 700, y, 1176, y + 44, "left|vcenter", DIN, LBL);
    }
    // Run in (a row per mode, its note beside), removals (the note beside), checks, the load types
    add_text(add, "tdfmm_adv_run_head", 1222, 124, 1824, 152, "left|vcenter", O16, DIM);
    for (int k = 0; k < 4; k++) {
      int y = 158 + 40 * k;
      add_text(add, "tdfmm_adv_run_label_" + std::to_string(k), 1222, y, 1370, y + 36, "left|vcenter", O18, HEAD);
      add_check(add, "tdfmm_adv_run_" + std::to_string(k), 1376, y, 1602, y + 36);
    }
    add_text(add, "tdfmm_adv_run_note", 1618, 158, 1824, 314, "left|vcenter", DIN, DIM, false);
    add_text(add, "tdfmm_adv_remove_label", 1222, 330, 1824, 358, "left|vcenter", O16, HEAD);
    add_check(add, "tdfmm_adv_remove", 1376, 366, 1602, 402);
    add_text(add, "tdfmm_adv_remove_note", 1222, 408, 1824, 470, "left|top", DIN, DIM, false);
    add_text(add, "tdfmm_adv_checks_head", 1222, 482, 1824, 508, "left|vcenter", O16, DIM);
    add_text(add, "tdfmm_adv_checks", 1222, 512, 1824, 650, "left|top", DIN, WARN, false);
    add_text(add, "tdfmm_adv_types_head", 1222, 662, 1824, 688, "left|vcenter", O16, DIM);
    add_text(add, "tdfmm_adv_types", 1222, 692, 1824, 940, "left|top", DIN, LBL, false);
    // under both
    add_text(add, "tdfmm_adv_hint", 84, 958, 996, 1006, "left|vcenter", DIN, DIM, false);   // two lines: slot links say what they added
    add_button(add, "tdfmm_adv_slots", 1006, 958, 1290, 1006);   // experimental: suggest slot links (📄5.3n)
    add_text(add, "tdfmm_adv_slots_text", 1006, 958, 1290, 1006, "hcenter|vcenter", O16, HEAD);
    add_button(add, "tdfmm_adv_reset", 1306, 958, 1590, 1006);
    add_text(add, "tdfmm_adv_reset_text", 1306, 958, 1590, 1006, "hcenter|vcenter", O16, HEAD);
    add_button(add, "tdfmm_adv_apply", 1606, 958, 1840, 1006);
    add_text(add, "tdfmm_adv_apply_text", 1606, 958, 1840, 1006, "hcenter|vcenter", O18, HEAD);
  } else note = "no description panel at 1106, 120, 1490, 730: no advanced panel";
  t = join(v);
  append_block(t, add);
  return true;
}


// the game's settings window (scripts/ui/MainOptionsTab.txt, 📄5.3o): a fifth tab, MODS, after the four the game has
// (narrowed to fit), and under it a drop-down of the mods that registered a settings page and the empty page area the
// picked mod draws into. Hidden until the tab is picked (modset.c).
bool edit_options_window(std::string &t, std::string &note) {
  auto v = split(t);
  if (has_widget(v, "tdfmm_set_tab")) { note = "already has the MODS tab (a mod's copy)"; return false; }
  // the four tabs as 1.09.1231 has them, and where they go
  struct Tab { const char *name, *at; int x1, x2; } tabs[] = {{"GameOptionsButton", " 366, 116, 660, 164", 366, 600},
                                                             {"VideoOptionsButton", " 664, 116, 958, 164", 604, 838},
                                                             {"AudioOptionsButton", " 962, 116, 1256, 164", 842, 1076},
                                                             {"ControlsOptionsButton", " 1260, 116, 1554, 164", 1080, 1314}};
  size_t i, j;
  for (auto &tb : tabs)
    if (!block(v, tb.name, i, j) || v[i].find(tb.at) == std::string::npos) {
      note = std::string(tb.name) + " isn't at" + tb.at;
      return false;
    }
  std::vector<std::string> tab_props;   // the MODS tab: the CONTROLS tab's look, the game's "MODS" text
  block(v, "ControlsOptionsButton", i, j);
  for (size_t k = i + 1; k < j; k++) {
    std::string l = v[k];
    if (l.find("\ttext\t") != std::string::npos) l = "\t\t\t\t\ttext\tmods_manager";
    tab_props.push_back(l);
  }
  for (auto &tb : tabs) {
    block(v, tb.name, i, j);
    size_t a = v[i].find(tb.at);
    v[i].replace(a, std::string(tb.at).size(), " " + std::to_string(tb.x1) + ", 116, " + std::to_string(tb.x2) + ", 164");
  }
  std::vector<std::string> add;
  add.push_back("tdfmm_set_tab\ttext_button\t 1318, 116, 1554, 164\t\t\t\t");
  for (auto &l : tab_props) add.push_back(l);
  const char *LBL = "0x809FC0C0", *DIM = "0x999CA4AA", *DIN = "DINPro_normal_18.fnt";
  add_text(add, "tdfmm_set_label", 400, 190, 650, 215, "left|vcenter", DIN, LBL);
  add_combo(add, "tdfmm_set_mods", 656, 186, 1230, 222);
  add_text(add, "tdfmm_set_none", 400, 240, 1520, 300, "left|vcenter", DIN, DIM, false);
  // the page area a mod draws into: an empty widget (the window's frame is behind it)
  add.push_back("tdfmm_set_page\twidget\t 366, 236, 1554, 890\t\t\t\t");
  for (std::string p : {"tooltip_type\tsimple", "enabled\ttrue", "scaled\tnone", "image_type\tnormal",
                        "indent_tb\tindent_top 0 indent_bottom 0", "indent_lr\tindent_left 0 indent_right 0", "is_interactable\ttrue"})
    add.push_back("\t\t\t\t\t" + p);
  // after the last tab, so they are drawn above the page background
  block(v, "ControlsOptionsButton", i, j);
  v.insert(v.begin() + (long)j, add.begin(), add.end());
  t = join(v);
  return true;
}

}  // namespace tdfmm

