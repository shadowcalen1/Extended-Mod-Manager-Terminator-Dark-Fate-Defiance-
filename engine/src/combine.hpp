// combine.hpp - Combine (experimental, 📄5.3m §5): the units a trigger spawns, taken from every mod set to Combine
#pragma once
#include <string>
#include <vector>
#include "swt.hpp"

namespace tdfmm {

struct CombineStats {
  int triggers = 0;    // triggers whose spawned units were combined
  int added = 0;       // units taken from the lower mods
  int dropped = 0;     // the top mod's units left out for the others' share
  int duplicates = 0;  // the same spawn in two mods, kept once
  int skipped = 0;     // shared triggers left as the top mod has them (their structure differs)
};

// `docs`: the script combined into (the first mod below the Combine ones that isn't set to it, or else the lowest
// Combine mod), then the Combine mods' scripts, bottom first; `who` their names. The result is that first script, where
// every trigger the others share by name has, between each pair of its waits, jumps, labels and ends,
// the spawned units (a_spawnUnitGroupToZone) of all of them: duplicate spawns (the same parameters but the unit's
// name) once, then equal shares up to the mods' average count. Units whose name that script uses elsewhere stay,
// every group it spawns there keeps a unit, a unit whose name is already spawned isn't added. Nothing else
// in a trigger changes (user, 5 Dec).
SDoc combine_swt(const std::vector<const SDoc *> &docs, const std::vector<std::string> &who, std::vector<std::string> &lines,
                 CombineStats &st);

// A map's placed units (<map>.units.swp: u32 2, u32 count, then per unit u32 1, "CWP", 1, u32 property count and the
// properties, 📄2b). `files`: the copy combined into, then the Combine mods' copies, bottom first; `script`: the first
// one's script for the map (its words keep the units it names; empty: every named unit is kept). The same rule as for spawns: a unit the same type, team and
// place in two mods once, then equal shares up to the average count; a tractor and its trailer go together; a unit
// within 4 m of one kept, or with an entity id already used, isn't added. false: a copy doesn't read (nothing combined).
bool combine_units(const std::vector<std::string> &files, const std::vector<std::string> &who, const std::string &script,
                   std::string &out, std::vector<std::string> &lines, CombineStats &st);

}  // namespace tdfmm
