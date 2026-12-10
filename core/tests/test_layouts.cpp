// test_layouts.cpp: the window layout edit on 1.09.1231's file against the expected result (vanilla + the T4 pack's
// tdfmm_load_type block; 📄5.3j)
#include <cstdio>
#include <fstream>
#include <sstream>
#include "../ui_layouts.hpp"
static std::string rd(const char *p) { std::ifstream f(p, std::ios::binary); std::stringstream s; s << f.rdbuf(); return s.str(); }
int main() {
  std::string t = rd("tests/vanilla_1.09.1231/ModsManagerWindow.txt"), e = rd("tests/expected_window.txt"), note;
  bool ok = tdfmm::edit_mods_manager_window(t, note);
  printf("window: %s%s; %s\n", ok ? "edited" : "NOT edited: ", note.c_str(), t == e ? "as expected" : "DIFFERS");
  std::string again = t, n2;
  bool twice = tdfmm::edit_mods_manager_window(again, n2);
  printf("again: %s (%s)\n", twice ? "EDITED TWICE" : "left alone", n2.c_str());
  // the settings window's MODS tab (📄5.3o)
  std::string o = rd("tests/vanilla_1.09.1231/MainOptionsTab.txt"), oe = rd("tests/expected_options.txt"), n3;
  bool ok2 = tdfmm::edit_options_window(o, n3);
  printf("options: %s%s; %s\n", ok2 ? "edited" : "NOT edited: ", n3.c_str(), o == oe ? "as expected" : "DIFFERS");
  std::string o2 = o, n4;
  bool twice2 = tdfmm::edit_options_window(o2, n4);
  printf("again: %s (%s)\n", twice2 ? "EDITED TWICE" : "left alone", n4.c_str());
  return !(ok && t == e && !twice && ok2 && o == oe && !twice2);
}
