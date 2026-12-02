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
  return !(ok && t == e && !twice);
}
