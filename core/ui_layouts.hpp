// ui_layouts.hpp - the MODS window's layout with the load-type drop-down (📄5.3j)
#pragma once
#include <string>
namespace tdfmm {
// false (with a note) when the file isn't the one expected: then it's left alone and the drop-downs have no widgets
bool edit_mods_manager_window(std::string &text, std::string &note);  // scripts/ui/ModsManager/ModsManagerWindow.txt
bool edit_options_window(std::string &text, std::string &note);       // scripts/ui/MainOptionsTab.txt (📄5.3o)
}  // namespace tdfmm
