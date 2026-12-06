#include "swt.hpp"
#include <map>
#include "util.hpp"
#include "xml.hpp"

namespace tdfmm {

bool is_swt(const std::string &key, const std::string &text) {
  return ext_of(key) == "swt" && text.find("<Root") != std::string::npos;
}

static std::string norm_text(const std::string &s) {  // compare ignoring line endings and outer whitespace
  std::string o;
  for (char c : s) if (c != '\r') o += c;
  return trim(o);
}

bool SDoc::parse(const std::string &s, std::string &err) {
  items.clear();
  idx_ok_ = false;
  Tag root;
  size_t pos = 0;
  bool found = false;
  while (next_tag(s, pos, root)) {
    if (!root.close && root.name == "Root") { found = true; break; }
    pos = root.end;
  }
  if (!found) { err = "no <Root>"; return false; }
  if (root.selfclose) { head = s; tail.clear(); return true; }
  size_t last = root.end;
  head = s.substr(0, root.end);
  pos = root.end;
  Tag c;
  std::map<std::string, int> seen;
  while (next_tag(s, pos, c)) {
    if (c.close) break;  // </Root>
    size_t e = elem_end(s, c);
    if (e == std::string::npos) { err = "unbalanced <" + c.qname + "> at byte " + std::to_string(c.start); return false; }
    SItem it;
    it.lead = s.substr(last, c.start - last);
    it.text = s.substr(c.start, e - c.start);
    std::string v;
    if (c.name == "Variable" && get_attr(s.substr(c.start, c.end - c.start), "name", v)) it.key = "Variable:" + v;
    else if (c.name == "Trigger") {
      Tag n;
      size_t p2 = c.end;
      if (next_tag(s, p2, n) && n.start < e && n.name == "Name" && !n.close) {
        size_t ne = s.find("</", n.end);
        it.key = "Trigger:" + decode_xml(s.substr(n.end, ne - n.end));
      } else if (get_attr(s.substr(c.start, c.end - c.start), "guid", v)) it.key = "Trigger#" + v;
    }
    items.push_back(std::move(it));
    last = pos = e;
  }
  tail = s.substr(last);
  return true;
}

std::string SDoc::write() const {
  std::string o = head;
  for (auto &i : items)
    if (!i.deleted) o += i.lead + i.text;
  return o + tail;
}

int SDoc::find(const std::string &key) const {
  if (!idx_ok_) {
    idx_.clear();
    for (int i = 0; i < (int)items.size(); i++)
      if (!items[i].deleted && !items[i].key.empty()) idx_[items[i].key] = i;   // later items overwrite: the last wins
    idx_ok_ = true;
  }
  auto it = idx_.find(key);
  return it == idx_.end() ? -1 : it->second;
}
const std::string &SItem::norm() const {
  if (!normed_ok) normed = norm_text(text), normed_ok = true;
  return normed;
}

MergeStats merge_swt(SDoc &R, const SDoc &M, const std::vector<const SDoc *> &H, Mode mode,
                     const std::string &who, std::vector<std::string> &lines, bool allow_remove) {
  MergeStats st;
  std::string prev;
  std::vector<std::string> ignored;
  for (auto &mi : M.items) {
    if (mi.key.empty()) continue;
    const std::string &k = mi.key;
    std::string anchor = prev;
    prev = k;
    bool in_h = false, old = false;
    for (auto *h : H) {
      int j = h->find(k);
      if (j < 0) continue;
      in_h = true;
      if (h->items[j].norm() == mi.norm()) old = true;
    }
    int ri = R.find(k);
    if (ri >= 0 && R.items[ri].norm() == mi.norm()) continue;
    if (old) { st.old_vanilla++; continue; }  // the same as some vanilla version: not a change
    if (ri < 0) {
      if (!in_h || mode == Mode::Merge || adds_only(mode)) {
        SItem n = mi;
        n.inserted = true;
        int at = anchor.empty() ? -1 : R.find(anchor);
        if (at < 0) at = (int)R.items.size() - 1;
        if (at >= 0) n.lead = R.items[at].lead;
        R.items.insert(R.items.begin() + (at + 1), n);
        R.items_changed();
        st.added++;
      }
      continue;
    }
    if (adds_only(mode)) { st.ignored++, ignored.push_back(k); continue; }
    // conflict: a lower mod already changed this element
    int vj = H.empty() ? -1 : H.back()->find(k);
    if (vj < 0 || H.back()->items[vj].norm() != R.items[ri].norm()) {
      st.conflicts++;
      lines.push_back("  conflict: " + k + ": " + who + "'s version wins (higher in the list)");
    }
    R.items[ri].set_text(mi.text);
    st.changed++;
  }
  // A .swt in a mod is a whole copy of the script, so a vanilla trigger or variable missing from it was removed by the
  // author (Uprising Sandbox drops sector_shaffle, 2 Dec; keeping it made the merged map run the vanilla sector shuffle
  // on top of the mod's own). Only for elements every vanilla version has, so a mod made before a patch added
  // something doesn't remove it. Append mode only adds.
  // Only for a full copy (FULL_COPY_PERCENT, table.hpp): a partial script made for the manager only adds and changes.
  if (mode == Mode::Merge && allow_remove && !H.empty()) {
    const SDoc &V = *H.back();
    std::vector<const SItem *> stable;
    size_t have = 0;
    for (auto &vi : V.items) {
      if (vi.key.empty() || vi.deleted || V.find(vi.key) != (int)(&vi - &V.items[0])) continue;
      bool everywhere = true;
      for (auto *h : H) if (h->find(vi.key) < 0) { everywhere = false; break; }
      if (!everywhere) continue;
      stable.push_back(&vi);
      if (M.find(vi.key) >= 0) have++;
    }
    bool full = !stable.empty() && have * 100 >= stable.size() * FULL_COPY_PERCENT;
    for (const SItem *vp : full ? stable : std::vector<const SItem *>()) {
      const SItem &vi = *vp;
      if (M.find(vi.key) >= 0) continue;
      int ri = R.find(vi.key);
      if (ri < 0) continue;  // a lower mod removed it already
      if (R.items[ri].norm() != vi.norm()) {
        st.conflicts++;
        lines.push_back("  conflict: " + vi.key + ": " + who + " removes it (higher in the list); a lower mod's change is dropped");
      }
      R.items[ri].deleted = true;
      R.items_changed();
      st.deleted++;
      lines.push_back("  " + who + ": " + vi.key + " removed (not in its copy)");
    }
  }
  if (!ignored.empty()) {
    std::string l = "  " + who + " (append): changes to existing elements ignored: ";
    for (size_t i = 0; i < ignored.size() && i < 12; i++) l += (i ? ", " : "") + ignored[i];
    lines.push_back(l);
  }
  return st;
}

}  // namespace tdfmm
