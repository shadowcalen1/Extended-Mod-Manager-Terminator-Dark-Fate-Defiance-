// table.hpp - Excel 2003 XML tables (scripts/species/*.xml, locale/*.xml): parse into sheets, rows and cells
// as byte spans; merge by sheet name, row key (first column) and column header; write back with only the
// changed rows re-emitted (📄5.3f)
#pragma once
#include <set>
#include <map>
#include <unordered_map>
#include <string>
#include "util.hpp"
#include <vector>

namespace tdfmm {

struct XCell {
  int col = 0, span = 1;
  std::string body;   // the cell's text after "<Cell", with its Index attribute removed
  std::string value;  // decoded Data content (with formula), for comparing
};

struct XRow {
  std::string lead;       // text before the row (whitespace)
  std::string text;       // verbatim
  std::string start_tag;  // "<Row ...>" or "<Row .../>"
  std::string cell_lead = "\n    ", end_lead = "\n   ";
  std::vector<XCell> cells;
  std::string key;
  int orig_index = 0;     // ss:Index of the row, 0 if none
  bool inserted = false, dirty = false, deleted = false;
  const XCell *cell(int col) const;
  std::string value(int col) const { auto *c = cell(col); return c ? c->value : std::string(); }
};

struct XSheet {
  std::string name;
  std::string head, tail;  // text before the first row's lead, and after the last row
  std::vector<XRow> rows;  // rows[0] is the header
  std::map<std::string, int> colmap;    // header name -> column
  std::map<int, std::string> colname;   // column -> header name
  int max_col = 0;
  bool header_changed = false, has_table = false;
  int cols_removed = 0;  // columns taken out by a merge (the Table's column count goes down by as many)
  int last_row(const std::string &key) const;  // last live row with that key, -1 if none (the game uses the last)
  void rows_changed() { idx_ok_ = false; }      // call after marking rows deleted
  void row_inserted(int at);                     // call after inserting a live row at rows[at] (keeps the index)
 private:
  // key -> last live row, built on first use (audit 1 Dec: a scan per lookup made merging quadratic in the rows)
  mutable std::unordered_map<std::string, int> idx_;
  mutable bool idx_ok_ = false;
 public:
  void index_header();
  void remove_column(int col);  // drops the column from every row and moves the ones after it left
};

// a mod's copy of a file counts as a full copy (so what it leaves out was removed by its author, as when the game
// loads it alone) when it has at least this share of the elements every vanilla version has; a smaller file is a
// partial one, which only adds and changes (MODDING.md "ship only what you change")
constexpr int FULL_COPY_PERCENT = 80;

struct XBook {
  std::vector<std::string> gaps;  // gaps[i] precedes sheets[i]; gaps.back() follows the last sheet
  std::vector<XSheet> sheets;
  std::string cell_q = "Cell", row_q = "Row", ss = "ss:";  // qualified names as the file writes them
  bool parse(const std::string &text, std::string &err);
  std::string write() const;
  XSheet *sheet(const std::string &name);
  const XSheet *sheet(const std::string &name) const;
};

bool is_table(const std::string &text);

struct MergeStats {
  int changed = 0, added = 0, deleted = 0, old_vanilla = 0, ignored = 0, conflicts = 0;
};

// apply one mod's table M onto the result R. H: every vanilla version, oldest first (may be empty).
// mode: merge | append. Conflicts and notes are appended to `lines`.
// options beyond the load type (0.3, 📄5.3m): the mod's "Allow mod to remove content", and for Add new items the
// names of new content (rows the game doesn't have in any table), which shop lists may take
struct MergeOpts {
  bool allow_remove = true;
  const std::set<std::string> *new_content = nullptr;
};

MergeStats merge_table(XBook &R, const XBook &M, const std::vector<const XBook *> &H, Mode mode,
                       const std::string &who, std::vector<std::string> &lines, const MergeOpts &opt = MergeOpts());

// slot-type maps (📄5.3n): in every sheet's "slot_type" column, replace each listed name (whole names in the comma
// list; a name the replacement would repeat is dropped). Returns the cells changed.
int map_slot_types(XBook &b, const std::map<std::string, std::string> &m);

// testing aid: mark every row dirty so the writer rebuilds them all
void dirty_all(XBook &b);

}  // namespace tdfmm
