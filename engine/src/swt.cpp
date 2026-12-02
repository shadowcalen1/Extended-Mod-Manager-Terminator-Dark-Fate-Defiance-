#include "swt.hpp"
#include <map>
#include "util.hpp"
#include "xml.hpp"

namespace tdfmm {

bool is_swt(const std::string &key, const std::string &text) {
  return ext_of(key) == "swt" && text.find("<Root") != std::string::npos;
}

static std::string norm(const std::string &s) {  // compare ignoring line endings and outer whitespace
  std::string o;
  for (char c : s) if (c != '\r') o += c;
  return trim(o);
}

bool SDoc::parse(const std::string &s, std::string &err) {
  items.clear();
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
  for (int i = (int)items.size() - 1; i >= 0; i--)
    if (!items[i].deleted && items[i].key == key) return i;
  return -1;
}

MergeStats merge_swt(SDoc &R, const SDoc &M, const std::vector<const SDoc *> &H, Mode mode,
                     const std::string &who, std::vector<std::string> &lines) {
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
      if (norm(h->items[j].text) == norm(mi.text)) old = true;
    }
    int ri = R.find(k);
    if (ri >= 0 && norm(R.items[ri].text) == norm(mi.text)) continue;
    if (old) { st.old_vanilla++; continue; }  // the same as some vanilla version: not a change
    if (ri < 0) {
      if (!in_h || mode == Mode::Merge || mode == Mode::Append) {
        SItem n = mi;
        n.inserted = true;
        int at = anchor.empty() ? -1 : R.find(anchor);
        if (at < 0) at = (int)R.items.size() - 1;
        if (at >= 0) n.lead = R.items[at].lead;
        R.items.insert(R.items.begin() + (at + 1), n);
        st.added++;
      }
      continue;
    }
    if (mode == Mode::Append) { st.ignored++, ignored.push_back(k); continue; }
    // conflict: a lower mod already changed this element
    int vj = H.empty() ? -1 : H.back()->find(k);
    if (vj < 0 || norm(H.back()->items[vj].text) != norm(R.items[ri].text)) {
      st.conflicts++;
      lines.push_back("  conflict: " + k + ": " + who + "'s version wins (higher in the list)");
    }
    R.items[ri].text = mi.text;
    st.changed++;
  }
  if (!ignored.empty()) {
    std::string l = "  " + who + " (append): changes to existing elements ignored: ";
    for (size_t i = 0; i < ignored.size() && i < 12; i++) l += (i ? ", " : "") + ignored[i];
    lines.push_back(l);
  }
  return st;
}

}  // namespace tdfmm
