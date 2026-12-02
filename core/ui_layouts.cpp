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
  t = join(v);
  append_block(t, add);
  return true;
}

}  // namespace tdfmm
