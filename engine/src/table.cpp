#include "table.hpp"
#include <algorithm>
#include <set>
#include "util.hpp"
#include "xml.hpp"

namespace tdfmm {

bool is_table(const std::string &text) {
  std::string head = text.substr(0, 4096);
  return head.find("urn:schemas-microsoft-com:office:spreadsheet") != std::string::npos && text.find("<Workbook") != std::string::npos;
}

const XCell *XRow::cell(int col) const {
  for (auto &c : cells) if (c.col == col) return &c;
  return nullptr;
}

int XSheet::last_row(const std::string &key) const {
  if (!idx_ok_) {
    idx_.clear();
    for (int i = 1; i < (int)rows.size(); i++)
      if (!rows[i].deleted && !rows[i].key.empty()) idx_[rows[i].key] = i;   // later rows overwrite: the last wins
    idx_ok_ = true;
  }
  auto it = idx_.find(key);
  return it == idx_.end() ? -1 : it->second;
}
void XSheet::row_inserted(int at) {
  if (!idx_ok_) return;   // built fresh on the next lookup
  for (auto &kv : idx_) if (kv.second >= at) kv.second++;
  const std::string &k = rows[at].key;
  if (k.empty() || rows[at].deleted) return;
  auto it = idx_.find(k);
  if (it == idx_.end() || it->second < at) idx_[k] = at;   // the last live row with the key
}

void XSheet::remove_column(int col) {
  for (auto &r : rows) {
    bool touched = false;
    for (auto it = r.cells.begin(); it != r.cells.end();) {
      if (it->col == col && it->span == 1) { it = r.cells.erase(it), touched = true; continue; }
      if (it->col <= col && col < it->col + it->span) it->span--, touched = true;   // a merged cell across it
      else if (it->col > col) it->col--, touched = true;
      ++it;
    }
    if (touched) r.dirty = true;
  }
  cols_removed++;
  header_changed = true;
  index_header();
}

void XSheet::index_header() {
  colmap.clear(), colname.clear();
  max_col = 0;
  for (auto &r : rows)
    for (auto &c : r.cells) max_col = std::max(max_col, c.col + c.span - 1);
  if (rows.empty()) return;
  std::map<std::string, int> seen;
  for (auto &c : rows[0].cells) {
    std::string n = trim(c.value);
    if (n.empty()) n = "#" + std::to_string(c.col);
    if (int k = seen[n]++) n += "#" + std::to_string(k + 1);
    colmap[n] = c.col;
    colname[c.col] = n;
  }
}

static std::string remove_attr(const std::string &tag, const std::string &local) {
  std::string v;
  size_t at, len;
  if (!get_attr(tag, local, v, &at, &len)) return tag;
  return tag.substr(0, at) + tag.substr(at + len);
}

static bool parse_row(XRow &row, const XBook &book) {
  const std::string &s = row.text;
  Tag st;
  if (!next_tag(s, 0, st)) return false;
  row.start_tag = s.substr(0, st.end);
  std::string v;
  if (get_attr(row.start_tag, "Index", v)) row.orig_index = atoi(v.c_str());
  if (st.selfclose) return true;
  size_t pos = st.end, last = st.end;
  bool first = true;
  int next = 1;
  Tag c;
  while (next_tag(s, pos, c)) {
    if (c.close) {
      row.end_lead = s.substr(last, c.start - last);
      break;
    }
    size_t ce = elem_end(s, c);
    if (ce == std::string::npos) return false;
    if (c.name == "Cell") {
      if (first) row.cell_lead = s.substr(last, c.start - last);
      first = false;
      XCell x;
      std::string tag = s.substr(c.start, c.end - c.start);
      x.col = get_attr(tag, "Index", v) ? atoi(v.c_str()) : next;
      if (x.col < next) x.col = next;
      x.span = get_attr(tag, "MergeAcross", v) ? 1 + atoi(v.c_str()) : 1;
      std::string celltext = remove_attr(tag, "Index") + s.substr(c.end, ce - c.end);
      x.body = celltext.substr(1 + c.qname.size());
      // value: the Data child's content
      Tag d;
      size_t p2 = c.end;
      while (next_tag(s, p2, d) && d.start < ce) {
        if (!d.close && d.name == "Data") {
          if (!d.selfclose) {
            size_t de = elem_end(s, d);
            if (de == std::string::npos) return false;
            size_t cs = s.rfind("</", de - 1);
            x.value = decode_xml(s.substr(d.end, cs - d.end));
          }
          break;
        }
        p2 = d.end;
      }
      std::string f;
      if (get_attr(tag, "Formula", f)) x.value = "=" + f + "\x1f" + x.value;
      next = x.col + x.span;
      row.cells.push_back(std::move(x));
      last = ce;
    }
    pos = ce;
  }
  (void)book;
  for (auto &x : row.cells)
    if (x.col == 1) row.key = trim(x.value);
  return true;
}

static bool parse_sheet(const std::string &s, XSheet &sh, XBook &book, std::string &err) {
  Tag ws;
  next_tag(s, 0, ws);
  std::string nm;
  get_attr(s.substr(0, ws.end), "Name", nm);
  sh.name = nm;
  Tag t;
  size_t pos = ws.end;
  bool found = false;
  while (next_tag(s, pos, t)) {
    if (!t.close && t.name == "Table") { found = true; break; }
    pos = t.end;
  }
  if (!found || t.selfclose) { sh.head = s; return true; }
  sh.has_table = true;
  pos = t.end;
  size_t last = t.end;
  Tag c;
  while (next_tag(s, pos, c)) {
    if (c.close) break;  // </Table>
    size_t ce = elem_end(s, c);
    if (ce == std::string::npos) { err = "sheet '" + nm + "': unbalanced element at byte " + std::to_string(c.start); return false; }
    if (c.name == "Row") {
      if (book.row_q == "Row" && c.qname != "Row") book.row_q = c.qname;
      XRow r;
      if (sh.rows.empty()) sh.head = s.substr(0, last);
      r.lead = s.substr(last, c.start - last);
      r.text = s.substr(c.start, ce - c.start);
      if (!parse_row(r, book)) { err = "sheet '" + nm + "': bad row at byte " + std::to_string(c.start); return false; }
      sh.rows.push_back(std::move(r));
      last = ce;
    } else if (sh.rows.empty()) {
      last = ce;  // Column elements: part of the head
    }
    pos = ce;
  }
  if (sh.rows.empty()) { sh.head = s; return true; }
  sh.tail = s.substr(last);
  sh.index_header();
  return true;
}

bool XBook::parse(const std::string &text, std::string &err) {
  gaps.clear(), sheets.clear();
  if (text.find(" ss:") == std::string::npos && text.find("<ss:") == std::string::npos) ss = "";
  size_t cq = text.find(":Cell ");
  if (text.find("<Cell") == std::string::npos && cq != std::string::npos) {
    size_t lt = text.rfind('<', cq);
    cell_q = text.substr(lt + 1, cq - lt - 1) + ":Cell";
  }
  size_t pos = 0, last = 0;
  Tag t;
  while (next_tag(text, pos, t)) {
    if (!t.close && t.name == "Worksheet") {
      size_t e = elem_end(text, t);
      if (e == std::string::npos) { err = "unbalanced Worksheet"; return false; }
      gaps.push_back(text.substr(last, t.start - last));
      XSheet sh;
      if (!parse_sheet(text.substr(t.start, e - t.start), sh, *this, err)) return false;
      sheets.push_back(std::move(sh));
      last = pos = e;
      continue;
    }
    pos = t.end;
  }
  gaps.push_back(text.substr(last));
  if (sheets.empty()) { err = "no Worksheet"; return false; }
  return true;
}

XSheet *XBook::sheet(const std::string &name) {
  for (auto &s : sheets) if (s.name == name) return &s;
  return nullptr;
}
const XSheet *XBook::sheet(const std::string &name) const {
  for (auto &s : sheets) if (s.name == name) return &s;
  return nullptr;
}

static std::string set_index(const std::string &start_tag, const std::string &q, const std::string &ss, int idx) {
  std::string t = remove_attr(start_tag, "Index");
  if (idx > 0) t.insert(1 + q.size(), " " + ss + "Index=\"" + std::to_string(idx) + "\"");
  return t;
}

static std::string build_row(const XRow &r, const XBook &b, int idx) {
  std::string st = set_index(r.start_tag, b.row_q, b.ss, idx);
  bool sc = st.size() >= 2 && st[st.size() - 2] == '/';
  if (r.cells.empty()) return sc ? st : st + r.end_lead + "</" + b.row_q + ">";
  if (sc) {
    st.erase(st.size() - 2, 1);
    while (st.size() >= 2 && (st[st.size() - 2] == ' ')) st.erase(st.size() - 2, 1);
  }
  std::vector<const XCell *> cs;
  for (auto &c : r.cells) cs.push_back(&c);
  std::stable_sort(cs.begin(), cs.end(), [](const XCell *a, const XCell *b2) { return a->col < b2->col; });
  std::string o = st;
  int expected = 1;
  for (auto *c : cs) {
    o += r.cell_lead + "<" + b.cell_q;
    if (c->col != expected) o += " " + b.ss + "Index=\"" + std::to_string(c->col) + "\"";
    o += c->body;
    expected = c->col + c->span;
  }
  return o + r.end_lead + "</" + b.row_q + ">";
}

static void patch_count(std::string &head, const std::string &attr, int value) {
  Tag t;
  size_t pos = 0;
  while (next_tag(head, pos, t)) {
    if (!t.close && t.name == "Table") {
      std::string tag = head.substr(t.start, t.end - t.start);
      size_t a = tag.find(attr + "=\"");
      if (a == std::string::npos) return;
      size_t v0 = a + attr.size() + 2, v1 = tag.find('"', v0);
      tag.replace(v0, v1 - v0, std::to_string(value));
      head.replace(t.start, t.end - t.start, tag);
      return;
    }
    pos = t.end;
  }
}
static int read_count(const std::string &head, const std::string &attr) {
  Tag t;
  size_t pos = 0;
  while (next_tag(head, pos, t)) {
    if (!t.close && t.name == "Table") {
      std::string v;
      return get_attr(head.substr(t.start, t.end - t.start), attr, v) ? atoi(v.c_str()) : -1;
    }
    pos = t.end;
  }
  return -1;
}

static std::string write_sheet(const XSheet &sh, const XBook &b) {
  if (sh.rows.empty()) return sh.head + sh.tail;
  std::string body;
  int cur = 0, net = 0;
  bool structural = false;
  for (auto &r : sh.rows) {
    if (r.deleted) {
      if (!r.inserted) net--;
      structural = true;
      continue;
    }
    if (r.inserted) {
      net++, cur++, structural = true;
      body += r.lead + build_row(r, b, 0);
      continue;
    }
    int desired = r.orig_index ? r.orig_index + net : 0, idx = 0;
    if (desired > cur) idx = desired, cur = desired;
    else cur++;
    if (!r.dirty && idx == r.orig_index) body += r.lead + r.text;
    else if (!r.dirty) body += r.lead + set_index(r.start_tag, b.row_q, b.ss, idx) + r.text.substr(r.start_tag.size());
    else body += r.lead + build_row(r, b, idx);
  }
  std::string head = sh.head;
  if (structural) {
    int erc = read_count(head, "ExpandedRowCount");
    if (erc >= 0) patch_count(head, "ss:ExpandedRowCount", std::max(erc + net, cur));
  }
  int ecc = read_count(head, "ExpandedColumnCount");
  if (ecc >= 0 && sh.max_col > ecc) patch_count(head, "ss:ExpandedColumnCount", sh.max_col);
  else if (ecc >= 0 && sh.cols_removed) patch_count(head, "ss:ExpandedColumnCount", std::max(sh.max_col, ecc - sh.cols_removed));
  return head + body + sh.tail;
}

std::string XBook::write() const {
  std::string o = gaps.empty() ? "" : gaps[0];
  for (size_t i = 0; i < sheets.size(); i++) o += write_sheet(sheets[i], *this) + (i + 1 < gaps.size() ? gaps[i + 1] : "");
  return o;
}

void dirty_all(XBook &b) {
  for (auto &s : b.sheets)
    for (auto &r : s.rows) r.dirty = true;
}

// ---------------------------------------------------------------- merging

static std::set<std::string> style_ids(const XBook &b) {
  std::set<std::string> ids;
  const std::string &g = b.gaps.empty() ? std::string() : b.gaps[0];
  size_t p = 0;
  while ((p = g.find("ID=\"", p)) != std::string::npos) {
    size_t e = g.find('"', p + 4);
    ids.insert(g.substr(p + 4, e - p - 4));
    p = e;
  }
  return ids;
}
// a cell or row copied from another workbook keeps its style only if this workbook defines it
static std::string fix_style(const std::string &tagbody, const std::set<std::string> &ids) {
  size_t gt = tagbody.find('>');
  std::string tag = "<x" + tagbody.substr(0, gt == std::string::npos ? tagbody.size() : gt + 1);
  std::string v;
  if (get_attr(tag, "StyleID", v) && !ids.count(v)) return remove_attr(tag, "StyleID").substr(2) + (gt == std::string::npos ? "" : tagbody.substr(gt + 1));
  return tagbody;
}

static bool truthy(const std::string &v) {
  std::string t = lower(trim(v));
  return !t.empty() && t != "0" && t != "false" && t != "no";
}

// Add new items: a list cell ("a:3,b,c:2") takes the mod's items that are new content and not in it yet
static std::vector<std::string> list_items(const std::string &v) {
  std::vector<std::string> out;
  size_t a = 0;
  while (a <= v.size()) {
    size_t b = v.find(',', a);
    std::string it = trim(v.substr(a, b == std::string::npos ? std::string::npos : b - a));
    if (!it.empty()) out.push_back(it);
    if (b == std::string::npos) break;
    a = b + 1;
  }
  return out;
}
static std::string item_name(const std::string &it) { return trim(it.substr(0, it.find(':'))); }
// The content one list entry names, lower case: "a;b@preset:2" is a pick from a and b (b with a loadout), 2 of them
static bool item_is_new(const std::string &it, const std::set<std::string> &nc) {
  std::string n = item_name(it);
  size_t a = 0;
  while (a <= n.size()) {
    size_t b = n.find(';', a);
    std::string alt = n.substr(a, b == std::string::npos ? std::string::npos : b - a);
    if (nc.count(lower(trim(alt.substr(0, alt.find('@')))))) return true;
    if (b == std::string::npos) break;
    a = b + 1;
  }
  return false;
}
static std::string xml_text(const std::string &s) {
  std::string o;
  for (char c : s) o += c == '&' ? "&amp;" : c == '<' ? "&lt;" : c == '>' ? "&gt;" : std::string(1, c);
  return o;
}
// the cell body with its Data text set to v (false if there is no Data element to set)
static bool set_cell_text(XCell &c, const std::string &v) {
  size_t d = c.body.find("Data");
  if (d == std::string::npos) return false;
  size_t gt = c.body.find('>', d), end = gt == std::string::npos ? gt : c.body.find("</", gt);
  if (gt == std::string::npos || end == std::string::npos) return false;
  c.body = c.body.substr(0, gt + 1) + xml_text(v) + c.body.substr(end);
  c.value = v;
  return true;
}

int map_slot_types(XBook &b, const std::map<std::string, std::string> &m) {
  int n = 0;
  for (auto &sh : b.sheets) {
    int col = -1;
    for (auto &kv : sh.colname) if (trim(kv.second) == "slot_type") col = kv.first;
    if (col < 0) continue;
    for (size_t j = 1; j < sh.rows.size(); j++) {
      XRow &r = sh.rows[j];
      XCell *c = nullptr;
      for (auto &x : r.cells) if (x.col == col) c = &x;
      if (!c || c->value.empty()) continue;
      std::vector<std::string> parts, names;
      size_t a = 0;
      while (true) {
        size_t k = c->value.find(',', a);
        parts.push_back(c->value.substr(a, k == std::string::npos ? std::string::npos : k - a));
        if (k == std::string::npos) break;
        a = k + 1;
      }
      bool changed = false, first = true;
      std::string out;
      std::set<std::string> kept;   // names listed so far; a repeat (from the replacement) is dropped
      for (auto &p : parts) {
        std::string t = trim(p), q = p;
        auto it = m.find(t);
        if (it != m.end()) {
          size_t at = p.find(t);
          q = p.substr(0, at) + it->second + p.substr(at + t.size());
          t = it->second, changed = true;
        }
        if (!t.empty() && kept.count(t)) { changed = true; continue; }
        kept.insert(t);
        out += (first ? "" : ",") + q, first = false;
      }
      if (!changed) continue;
      if (set_cell_text(*c, out)) r.dirty = true, n++;
    }
  }
  return n;
}

MergeStats merge_table(XBook &R, const XBook &M, const std::vector<const XBook *> &H, Mode mode,
                       const std::string &who, std::vector<std::string> &lines, const MergeOpts &opt) {
  MergeStats st;
  auto ids = style_ids(R);
  std::vector<std::string> ignored_keys;
  for (auto &ms : M.sheets) {
    if (ms.rows.empty()) continue;
    XSheet *rs = R.sheet(ms.name);
    bool in_vanilla = false;
    for (auto *h : H) if (h->sheet(ms.name)) in_vanilla = true;
    if (!rs) {
      if (in_vanilla && adds_only(mode)) continue;
      R.sheets.push_back(ms);
      R.gaps.insert(R.gaps.end() - 1, R.gaps.size() >= 2 ? R.gaps[R.gaps.size() - 2] : std::string("\n "));
      lines.push_back("  " + who + ": sheet '" + ms.name + "' added");
      st.added += (int)ms.rows.size() - 1;
      continue;
    }
    if (rs->rows.empty()) {  // an empty sheet in the result: take the mod's
      *rs = ms;
      lines.push_back("  " + who + ": sheet '" + ms.name + "' was empty, the mod's rows used");
      st.added += (int)ms.rows.size() - 1;
      continue;
    }
    // columns: the mod's header names -> the result's columns (new ones are added at the end)
    std::map<int, int> colto;  // mod column -> result column
    int delcol = 0;
    for (auto &kv : ms.colname) {
      int mc = kv.first;
      const std::string &n = kv.second;
      if (mc == 1) { colto[1] = 1; continue; }
      if (n == "$delete") { delcol = mc; continue; }
      auto it = rs->colmap.find(n);
      if (it != rs->colmap.end()) { colto[mc] = it->second; continue; }
      int nc = rs->max_col + 1;
      const XCell *hc = ms.rows[0].cell(mc);
      XCell x;
      x.col = nc, x.span = 1, x.value = n;
      x.body = hc ? fix_style(hc->body, ids) : ("><Data " + R.ss + "Type=\"String\">" + n + "</Data></" + R.cell_q + ">");
      rs->rows[0].cells.push_back(x);
      rs->rows[0].dirty = true;
      rs->colmap[n] = nc, rs->colname[nc] = n, rs->max_col = nc;
      rs->header_changed = true;
      colto[mc] = nc;
      lines.push_back("  " + who + ": sheet '" + ms.name + "': new column '" + n + "'");
    }
    std::vector<const XSheet *> hs;
    for (auto *h : H) if (auto *x = h->sheet(ms.name)) hs.push_back(x);
    const XSheet *vcur = hs.empty() ? nullptr : hs.back();
    std::map<std::string, int> mlast;
    for (int i = 1; i < (int)ms.rows.size(); i++)
      if (!ms.rows[i].key.empty()) mlast[ms.rows[i].key] = i;
    std::string prev_key;  // anchor for new rows: the previous keyed row of the mod's file
    for (int i = 1; i < (int)ms.rows.size(); i++) {
      const XRow &mr = ms.rows[i];
      if (mr.key.empty()) continue;
      if (mlast[mr.key] != i) continue;
      const std::string &k = mr.key;
      std::string anchor = prev_key;
      prev_key = k;
      if (delcol && truthy(mr.value(delcol))) {
        if (adds_only(mode) || !opt.allow_remove) { st.ignored++; ignored_keys.push_back(k); continue; }
        int n = 0;
        for (int j = 1; j < (int)rs->rows.size(); j++)
          if (!rs->rows[j].deleted && rs->rows[j].key == k) rs->rows[j].deleted = true, n++;
        if (n) rs->rows_changed();
        if (n) st.deleted++, lines.push_back("  " + who + ": '" + k + "' deleted ($delete)");
        continue;
      }
      // per column: is the mod's value a change against every vanilla version?
      auto mvalue = [&](int mc) {
        std::string v = mr.value(mc);
        return trim(v) == "$empty" ? std::string() : v;
      };
      // a value equal to any vanilla version of the cell is not a change (old copies keep old text, 📄5.3f);
      // a column a vanilla version lacks counts as empty there
      auto changed = [&](const std::string &n, const std::string &mv) {
        for (auto *h : hs) {
          int hr = h->last_row(k);
          if (hr < 0) continue;
          auto it = h->colmap.find(n);
          std::string hv = it == h->colmap.end() ? std::string() : h->rows[hr].value(it->second);
          if (hv == mv) return false;
        }
        return true;
      };
      int ri = rs->last_row(k);
      if (ri < 0) {
        bool real = false, in_h = false;
        for (auto *h : hs) if (h->last_row(k) >= 0) in_h = true;
        if (in_h) {
          for (auto &kv : colto)
            if (kv.first != 1 && changed(ms.colname.at(kv.first), mvalue(kv.first))) real = true;
          if (!real) { st.old_vanilla++; continue; }  // an old vanilla row the game has since removed
        }
        // a new row, placed after the mod's previous row
        XRow nr;
        nr.start_tag = fix_style(mr.start_tag.substr(1 + M.row_q.size()), ids);
        nr.start_tag = "<" + R.row_q + remove_attr("<x" + nr.start_tag, "Index").substr(2);
        nr.cell_lead = mr.cell_lead, nr.end_lead = mr.end_lead;
        for (auto &c : mr.cells) {
          auto it = colto.find(c.col);
          if (it == colto.end()) continue;
          XCell x = c;
          x.col = it->second;
          if (trim(x.value) == "$empty") continue;
          x.body = fix_style(x.body, ids);
          nr.cells.push_back(x);
        }
        nr.key = k, nr.inserted = nr.dirty = true;
        int at = anchor.empty() ? -1 : rs->last_row(anchor);
        if (at < 0) at = (int)rs->rows.size() - 1;
        nr.lead = rs->rows[at].lead;
        if (nr.lead.empty()) nr.lead = "\n   ";
        rs->rows.insert(rs->rows.begin() + at + 1, std::move(nr));
        rs->row_inserted(at + 1);
        st.added++;
        continue;
      }
      XRow &rr = rs->rows[ri];
      int vr = vcur ? vcur->last_row(k) : -1;
      bool row_changed = false, row_ignored = false;
      for (auto &kv : colto) {
        int mc = kv.first, rc = kv.second;
        if (mc == 1) continue;
        const std::string &n = ms.colname.at(mc);
        std::string mv = mvalue(mc), rv = rr.value(rc);
        if (mv == rv) continue;
        if (!changed(n, mv)) { st.old_vanilla++; continue; }
        if (mode == Mode::AddNew && opt.new_content) {   // only new content into the list, nothing else
          std::vector<std::string> have = list_items(rv), add;
          std::set<std::string> names;
          for (auto &x : have) names.insert(lower(item_name(x)));
          for (auto &x : list_items(mv))
            if (!names.count(lower(item_name(x))) && item_is_new(x, *opt.new_content)) add.push_back(x), names.insert(lower(item_name(x)));
          if (add.empty()) { row_ignored = true; continue; }
          std::string nv = rv;
          for (auto &x : add) nv += (nv.empty() ? "" : ",") + x;
          XCell *rcell = nullptr;
          for (auto &c : rr.cells) if (c.col == rc) rcell = &c;
          bool ok = false;
          if (rcell) ok = set_cell_text(*rcell, nv);
          else if (const XCell *mcell = mr.cell(mc)) {
            XCell x = *mcell;
            x.col = rc;
            x.body = fix_style(x.body, ids);
            ok = set_cell_text(x, nv);
            if (ok) rr.cells.push_back(x);
          }
          if (!ok) { row_ignored = true; continue; }
          rr.dirty = row_changed = true;
          std::string list;
          for (auto &x : add) list += (list.empty() ? "" : ", ") + item_name(x);
          lines.push_back("  " + who + ": [" + ms.name + "] '" + k + "' " + n + ": new items added: " + list);
          continue;
        }
        if (adds_only(mode)) { row_ignored = true; continue; }
        // conflict: a lower mod already changed this cell (or added this row)
        std::string vv;
        bool has_v = false;
        if (vr >= 0) {
          auto it = vcur->colmap.find(n);
          vv = it == vcur->colmap.end() ? std::string() : vcur->rows[vr].value(it->second);
          has_v = true;
        }
        if (!has_v || rv != vv) {
          st.conflicts++;
          lines.push_back("  conflict: [" + ms.name + "] '" + k + "' " + n + ": " + shorten(rv) + " -> " + who + "'s " + shorten(mv) + " (" + who + " wins: higher in the list)");
        }
        rr.cells.erase(std::remove_if(rr.cells.begin(), rr.cells.end(), [&](const XCell &c) { return c.col == rc; }), rr.cells.end());
        if (!mv.empty()) {
          const XCell *mcell = mr.cell(mc);
          XCell x = *mcell;
          x.col = rc;
          x.body = fix_style(x.body, ids);
          rr.cells.push_back(x);
        }
        rr.dirty = row_changed = true;
      }
      if (row_changed) st.changed++;
      if (row_ignored) st.ignored++, ignored_keys.push_back(k);
    }
    // a full copy's removals: vanilla rows and columns it leaves out (Uprising Sandbox drops the `civilian` force
    // from forces.xml and forces_relations.xml; keeping it gave 21 forces and crashed Uprising's first battle, 2 Dec).
    // Only what every vanilla version has, so a copy made before a patch added something doesn't remove it.
    if (mode == Mode::Merge && opt.allow_remove && !hs.empty()) {
      std::vector<std::string> stable;
      for (int j = 1; j < (int)vcur->rows.size(); j++) {
        const std::string &k = vcur->rows[j].key;
        if (k.empty() || vcur->rows[j].deleted || vcur->last_row(k) != j) continue;
        bool all = true;
        for (auto *h : hs) if (h->last_row(k) < 0) { all = false; break; }
        if (all) stable.push_back(k);
      }
      size_t have = 0;
      for (auto &k : stable) have += mlast.count(k);
      if (!stable.empty() && have * 100 >= stable.size() * FULL_COPY_PERCENT && have < stable.size()) {
        for (auto &k : stable) {
          if (mlast.count(k)) continue;
          int ri = rs->last_row(k);
          if (ri < 0) continue;   // a lower mod removed it already
          int vr = vcur->last_row(k);
          bool lower_changed = false;
          for (auto &kv : rs->colname) {
            auto it = vcur->colmap.find(kv.second);
            std::string vv = it == vcur->colmap.end() ? std::string() : vcur->rows[vr].value(it->second);
            if (rs->rows[ri].value(kv.first) != vv) { lower_changed = true; break; }
          }
          if (lower_changed) {
            st.conflicts++;
            lines.push_back("  conflict: [" + ms.name + "] '" + k + "': " + who + " removes it (higher in the list); a lower mod's change is dropped");
          }
          for (int j = 1; j < (int)rs->rows.size(); j++)
            if (!rs->rows[j].deleted && rs->rows[j].key == k) rs->rows[j].deleted = true;
          rs->rows_changed();
          st.deleted++;
          lines.push_back("  " + who + ": [" + ms.name + "] '" + k + "' removed (not in its copy)");
        }
      }
      // columns, by the same rule (the header row is the mod's whole list of columns)
      std::vector<std::string> scols;
      for (auto &kv : vcur->colname) {
        if (kv.first == 1 || kv.second.empty() || kv.second[0] == '#') continue;
        bool all = true;
        for (auto *h : hs) if (!h->colmap.count(kv.second)) { all = false; break; }
        if (all) scols.push_back(kv.second);
      }
      size_t chave = 0;
      for (auto &n : scols) chave += ms.colmap.count(n);
      if (!scols.empty() && chave * 100 >= scols.size() * FULL_COPY_PERCENT && chave < scols.size()) {
        for (auto &n : scols) {
          if (ms.colmap.count(n)) continue;
          auto it = rs->colmap.find(n);
          if (it == rs->colmap.end()) continue;
          rs->remove_column(it->second);
          lines.push_back("  " + who + ": sheet '" + ms.name + "': column '" + n + "' removed (not in its copy)");
        }
      }
    }
  }
  if (!ignored_keys.empty()) {
    std::string l = "  " + who + " (append): changes to existing keys ignored: ";
    for (size_t i = 0; i < ignored_keys.size() && i < 12; i++) l += (i ? ", " : "") + ignored_keys[i];
    if (ignored_keys.size() > 12) l += ", ... (" + std::to_string(ignored_keys.size()) + ")";
    lines.push_back(l);
  }
  return st;
}

}  // namespace tdfmm
