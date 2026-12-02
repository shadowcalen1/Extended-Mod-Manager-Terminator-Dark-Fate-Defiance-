// xml.hpp - a span scanner for XML: finds elements and their byte ranges so files can be edited
// without re-serializing (unchanged parts stay byte-identical)
#pragma once
#include <string>

namespace tdfmm {

struct Tag {
  size_t start = 0, end = 0;  // [start, end) of the tag text
  bool close = false, selfclose = false;
  std::string qname;          // as written, e.g. "ss:Data"
  std::string name;           // local name, e.g. "Data"
};

// next start or end tag at or after pos (comments, CDATA, PIs and DOCTYPE are skipped); false at the end or on bad XML
bool next_tag(const std::string &s, size_t pos, Tag &t);
// end of the element opened by `open` (one past its end tag); npos when unbalanced
size_t elem_end(const std::string &s, const Tag &open);
// attribute by local name (any prefix) inside a start tag's text; false when absent
bool get_attr(const std::string &tag_text, const std::string &local, std::string &value, size_t *at = nullptr, size_t *len = nullptr);
std::string decode_xml(const std::string &s);  // entities and character references; CRLF -> LF
std::string trim(const std::string &s);

}  // namespace tdfmm
