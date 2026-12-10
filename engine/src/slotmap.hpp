// slotmap.hpp - suggesting a mod's slot-type map (📄5.3n); the map itself is read and applied in stack.cpp
#pragma once
#include <string>
#include <vector>
#include "stack.hpp"

namespace tdfmm {

struct SlotSuggestion {
  std::string from, to;             // the mod's slot type, the game's
  int items = 0, of = 0;            // how many of the mod's new items paired them, out of all pairings of `from`
  std::vector<std::string> examples;  // "mod item ~ game item", a few
};

// trace the mod's new infantry items to the game's and pair the mod's own slot types with the game's (only pairs
// that most of its items agree on); vehicle weapons are left out until tested in game
bool suggest_slot_map(const Game &g, const fs::path &mod_dir, std::vector<SlotSuggestion> &out, std::string &err);
// add the suggestions whose slot type the mod's file doesn't list yet (never changes a line that is there);
// creates EMM Files\slot_types.txt if needed
bool add_slot_suggestions(const fs::path &mod_dir, const std::vector<SlotSuggestion> &s, std::vector<SlotSuggestion> &added, std::string &err);

}  // namespace tdfmm
