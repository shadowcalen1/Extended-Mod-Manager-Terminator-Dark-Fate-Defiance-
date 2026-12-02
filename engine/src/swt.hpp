// swt.hpp - .swt trigger scripts: <Root> of <Variable name=...> and <Trigger>...<Name>n</Name>...</Trigger>;
// merged by variable name and trigger name, each element kept as its own text
#pragma once
#include <string>
#include "util.hpp"
#include <vector>
#include "table.hpp"  // MergeStats

namespace tdfmm {

struct SItem {
  std::string lead, text, key;  // key "Variable:<name>" / "Trigger:<name>"; empty for anything else
  bool inserted = false, deleted = false;
};

struct SDoc {
  std::string head, tail;
  std::vector<SItem> items;
  bool parse(const std::string &text, std::string &err);
  std::string write() const;
  int find(const std::string &key) const;  // last live item with the key, -1 if none
};

bool is_swt(const std::string &key, const std::string &text);

MergeStats merge_swt(SDoc &R, const SDoc &M, const std::vector<const SDoc *> &H, Mode mode,
                     const std::string &who, std::vector<std::string> &lines);

}  // namespace tdfmm
