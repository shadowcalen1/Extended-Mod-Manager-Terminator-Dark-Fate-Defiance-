#include "xml.hpp"
#include <cstdlib>
#include <cstring>

namespace tdfmm {

static bool is_name(char c) { return c && !strchr(" \t\r\n/>=\"'", c); }

bool next_tag(const std::string &s, size_t pos, Tag &t) {
  for (;;) {
    size_t lt = s.find('<', pos);
    if (lt == std::string::npos) return false;
    if (s.compare(lt, 4, "<!--") == 0) {
      size_t e = s.find("-->", lt + 4);
      if (e == std::string::npos) return false;
      pos = e + 3;
      continue;
    }
    if (s.compare(lt, 9, "<![CDATA[") == 0) {
      size_t e = s.find("]]>", lt + 9);
      if (e == std::string::npos) return false;
      pos = e + 3;
      continue;
    }
    if (s.compare(lt, 2, "<?") == 0) {
      size_t e = s.find("?>", lt + 2);
      if (e == std::string::npos) return false;
      pos = e + 2;
      continue;
    }
    if (s.compare(lt, 2, "<!") == 0) {
      size_t e = s.find('>', lt + 2);
      if (e == std::string::npos) return false;
      pos = e + 1;
      continue;
    }
    t = Tag();
    t.start = lt;
    size_t i = lt + 1;
    if (i < s.size() && s[i] == '/') t.close = true, i++;
    size_t n0 = i;
    while (i < s.size() && is_name(s[i])) i++;
    if (i == n0) { pos = lt + 1; continue; }  // a stray '<' in text
    t.qname = s.substr(n0, i - n0);
    size_t colon = t.qname.find(':');
    t.name = colon == std::string::npos ? t.qname : t.qname.substr(colon + 1);
    char q = 0;
    for (; i < s.size(); i++) {
      char c = s[i];
      if (q) { if (c == q) q = 0; continue; }
      if (c == '"' || c == '\'') { q = c; continue; }
      if (c == '>') break;
    }
    if (i >= s.size()) return false;
    t.selfclose = !t.close && i > lt && s[i - 1] == '/';
    t.end = i + 1;
    return true;
  }
}

size_t elem_end(const std::string &s, const Tag &open) {
  if (open.selfclose) return open.end;
  int depth = 1;
  size_t pos = open.end;
  Tag t;
  while (next_tag(s, pos, t)) {
    pos = t.end;
    if (t.selfclose) continue;
    if (t.close) {
      if (--depth == 0) return t.qname == open.qname ? t.end : std::string::npos;
    } else depth++;
  }
  return std::string::npos;
}

bool get_attr(const std::string &tag, const std::string &local, std::string &value, size_t *at, size_t *len) {
  size_t i = 1;
  while (i < tag.size() && is_name(tag[i])) i++;  // element name
  while (i < tag.size()) {
    size_t ws = i;
    while (i < tag.size() && strchr(" \t\r\n", tag[i])) i++;
    size_t n0 = i;
    while (i < tag.size() && is_name(tag[i])) i++;
    if (i == n0) return false;
    std::string q = tag.substr(n0, i - n0);
    while (i < tag.size() && strchr(" \t\r\n", tag[i])) i++;
    if (i >= tag.size() || tag[i] != '=') continue;
    i++;
    while (i < tag.size() && strchr(" \t\r\n", tag[i])) i++;
    if (i >= tag.size() || (tag[i] != '"' && tag[i] != '\'')) return false;
    char qc = tag[i];
    size_t v0 = ++i;
    while (i < tag.size() && tag[i] != qc) i++;
    std::string v = tag.substr(v0, i - v0);
    i++;
    size_t colon = q.find(':');
    std::string ln = colon == std::string::npos ? q : q.substr(colon + 1);
    if (ln == local) {
      value = decode_xml(v);
      if (at) *at = ws;  // includes the whitespace before the attribute
      if (len) *len = i - ws;
      return true;
    }
  }
  return false;
}

static void put_utf8(std::string &o, unsigned long cp) {
  if (cp < 0x80) o += char(cp);
  else if (cp < 0x800) o += char(0xC0 | (cp >> 6)), o += char(0x80 | (cp & 63));
  else if (cp < 0x10000) o += char(0xE0 | (cp >> 12)), o += char(0x80 | ((cp >> 6) & 63)), o += char(0x80 | (cp & 63));
  else o += char(0xF0 | (cp >> 18)), o += char(0x80 | ((cp >> 12) & 63)), o += char(0x80 | ((cp >> 6) & 63)), o += char(0x80 | (cp & 63));
}

std::string decode_xml(const std::string &s) {
  std::string o;
  o.reserve(s.size());
  for (size_t i = 0; i < s.size(); i++) {
    char c = s[i];
    if (c == '\r') {
      if (i + 1 < s.size() && s[i + 1] == '\n') continue;
      o += '\n';
      continue;
    }
    if (c != '&') { o += c; continue; }
    size_t e = s.find(';', i);
    if (e == std::string::npos || e - i > 12) { o += c; continue; }
    std::string ent = s.substr(i + 1, e - i - 1);
    if (ent == "lt") o += '<';
    else if (ent == "gt") o += '>';
    else if (ent == "amp") o += '&';
    else if (ent == "quot") o += '"';
    else if (ent == "apos") o += '\'';
    else if (!ent.empty() && ent[0] == '#') {
      unsigned long cp = ent.size() > 1 && (ent[1] == 'x' || ent[1] == 'X') ? strtoul(ent.c_str() + 2, nullptr, 16) : strtoul(ent.c_str() + 1, nullptr, 10);
      if (cp == '\r') cp = '\n';
      put_utf8(o, cp);
    } else { o += c; continue; }
    i = e;
  }
  return o;
}

std::string trim(const std::string &s) {
  size_t a = 0, b = s.size();
  while (a < b && strchr(" \t\r\n", s[a])) a++;
  while (b > a && strchr(" \t\r\n", s[b - 1])) b--;
  return s.substr(a, b - a);
}

}  // namespace tdfmm
