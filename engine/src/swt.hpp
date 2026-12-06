// swt.hpp - .swt trigger scripts: <Root> of <Variable name=...> and <Trigger>...<Name>n</Name>...</Trigger>;
// merged by variable name and trigger name, each element kept as its own text
#pragma once
#include <string>
#include <unordered_map>
#include "util.hpp"
#include <vector>
#include "table.hpp"  // MergeStats

namespace tdfmm {

struct SItem {
  std::string lead, text, key;  // key "Variable:<name>" / "Trigger:<name>"; empty for anything else
  bool inserted = false, deleted = false;
  // the text without line endings and outer whitespace, for comparing; made on first use (audit, 2 Dec: recomputing
  // it per comparison made a mission script take ~80 ms per mod). Reset it whenever `text` changes.
  mutable std::string normed;
  mutable bool normed_ok = false;
  const std::string &norm() const;
  void set_text(const std::string &t) { text = t, normed_ok = false; }
};

struct SDoc {
  std::string head, tail;
  std::vector<SItem> items;
  bool parse(const std::string &text, std::string &err);
  std::string write() const;
  int find(const std::string &key) const;  // last live item with the key, -1 if none
  void items_changed() { idx_ok_ = false; }   // after inserting items or marking one deleted
 private:
  mutable std::unordered_map<std::string, int> idx_;   // key -> last live item, built on first use
  mutable bool idx_ok_ = false;
 public:
};

bool is_swt(const std::string &key, const std::string &text);

MergeStats merge_swt(SDoc &R, const SDoc &M, const std::vector<const SDoc *> &H, Mode mode,
                     const std::string &who, std::vector<std::string> &lines, bool allow_remove = true);

}  // namespace tdfmm
