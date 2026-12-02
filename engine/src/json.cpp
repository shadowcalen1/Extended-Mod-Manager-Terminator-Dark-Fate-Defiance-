#include "json.hpp"
#include <cstdio>
#include <cstdlib>

namespace tdfmm {

namespace {
struct P {
  const std::string &t;
  size_t i = 0;
  std::string err;
  void ws() {
    while (i < t.size() && (t[i] == ' ' || t[i] == '\t' || t[i] == '\n' || t[i] == '\r')) i++;
  }
  bool fail(const char *m) {
    if (err.empty()) err = std::string(m) + " at byte " + std::to_string(i);
    return false;
  }
  static void utf8(std::string &o, unsigned cp) {
    if (cp < 0x80) o += char(cp);
    else if (cp < 0x800) o += char(0xC0 | (cp >> 6)), o += char(0x80 | (cp & 63));
    else if (cp < 0x10000) o += char(0xE0 | (cp >> 12)), o += char(0x80 | ((cp >> 6) & 63)), o += char(0x80 | (cp & 63));
    else o += char(0xF0 | (cp >> 18)), o += char(0x80 | ((cp >> 12) & 63)), o += char(0x80 | ((cp >> 6) & 63)), o += char(0x80 | (cp & 63));
  }
  bool hex4(unsigned &v) {
    if (i + 4 > t.size()) return false;
    v = 0;
    for (int k = 0; k < 4; k++) {
      char c = t[i++];
      v <<= 4;
      if (c >= '0' && c <= '9') v |= unsigned(c - '0');
      else if (c >= 'a' && c <= 'f') v |= unsigned(c - 'a' + 10);
      else if (c >= 'A' && c <= 'F') v |= unsigned(c - 'A' + 10);
      else return false;
    }
    return true;
  }
  bool str(std::string &o) {
    if (t[i] != '"') return fail("expected string");
    i++;
    while (i < t.size() && t[i] != '"') {
      char c = t[i++];
      if (c != '\\') { o += c; continue; }
      if (i >= t.size()) return fail("bad escape");
      char e = t[i++];
      switch (e) {
        case 'n': o += '\n'; break;
        case 't': o += '\t'; break;
        case 'r': o += '\r'; break;
        case 'b': o += '\b'; break;
        case 'f': o += '\f'; break;
        case 'u': {
          unsigned v;
          if (!hex4(v)) return fail("bad \\u");
          if (v >= 0xD800 && v < 0xDC00 && i + 6 <= t.size() && t[i] == '\\' && t[i + 1] == 'u') {
            i += 2;
            unsigned lo;
            if (!hex4(lo)) return fail("bad \\u");
            v = 0x10000 + ((v - 0xD800) << 10) + (lo - 0xDC00);
          }
          utf8(o, v);
          break;
        }
        default: o += e;
      }
    }
    if (i >= t.size()) return fail("unterminated string");
    i++;
    return true;
  }
  bool val(Json &v, int depth) {
    if (depth > 64) return fail("too deep");
    ws();
    if (i >= t.size()) return fail("unexpected end");
    char c = t[i];
    if (c == '{') {
      v.type = Json::Obj;
      i++;
      ws();
      if (i < t.size() && t[i] == '}') { i++; return true; }
      for (;;) {
        ws();
        std::string k;
        if (i >= t.size() || !str(k)) return fail("expected key");
        ws();
        if (i >= t.size() || t[i] != ':') return fail("expected ':'");
        i++;
        Json x;
        if (!val(x, depth + 1)) return false;
        v.o.emplace_back(std::move(k), std::move(x));
        ws();
        if (i < t.size() && t[i] == ',') { i++; continue; }
        if (i < t.size() && t[i] == '}') { i++; return true; }
        return fail("expected ',' or '}'");
      }
    }
    if (c == '[') {
      v.type = Json::Arr;
      i++;
      ws();
      if (i < t.size() && t[i] == ']') { i++; return true; }
      for (;;) {
        Json x;
        if (!val(x, depth + 1)) return false;
        v.a.push_back(std::move(x));
        ws();
        if (i < t.size() && t[i] == ',') { i++; continue; }
        if (i < t.size() && t[i] == ']') { i++; return true; }
        return fail("expected ',' or ']'");
      }
    }
    if (c == '"') { v.type = Json::Str; return str(v.s); }
    if (t.compare(i, 4, "true") == 0) { v.type = Json::Bool, v.b = true, i += 4; return true; }
    if (t.compare(i, 5, "false") == 0) { v.type = Json::Bool, v.b = false, i += 5; return true; }
    if (t.compare(i, 4, "null") == 0) { v.type = Json::Null, i += 4; return true; }
    if (c == '-' || (c >= '0' && c <= '9')) {
      const char *s = t.c_str() + i;
      char *e;
      v.type = Json::Num, v.n = strtod(s, &e);
      i += size_t(e - s);
      return true;
    }
    return fail("unexpected character");
  }
};
}  // namespace

bool json_parse(const std::string &text, Json &out, std::string &err) {
  P p{text, 0, std::string()};
  if (text.size() >= 3 && (unsigned char)text[0] == 0xEF && (unsigned char)text[1] == 0xBB && (unsigned char)text[2] == 0xBF) p.i = 3;
  out = Json();
  if (!p.val(out, 0)) { err = p.err; return false; }
  return true;
}

std::string json_quote(const std::string &s) {
  std::string o = "\"";
  for (unsigned char c : s) {
    if (c == '"' || c == '\\') o += '\\', o += char(c);
    else if (c == '\n') o += "\\n";
    else if (c == '\r') o += "\\r";
    else if (c == '\t') o += "\\t";
    else if (c < 0x20) { char b[8]; snprintf(b, sizeof b, "\\u%04x", c); o += b; }
    else o += char(c);
  }
  return o + "\"";
}

std::string json_write(const Json &v, int ind) {
  std::string pad(ind * 4, ' '), pad1((ind + 1) * 4, ' ');
  switch (v.type) {
    case Json::Null: return "null";
    case Json::Bool: return v.b ? "true" : "false";
    case Json::Num: {
      char b[40];
      snprintf(b, sizeof b, "%.15g", v.n);
      return b;
    }
    case Json::Str: return json_quote(v.s);
    case Json::Arr: {
      if (v.a.empty()) return "[]";
      std::string o = "[\n";
      for (size_t i = 0; i < v.a.size(); i++) o += pad1 + json_write(v.a[i], ind + 1) + (i + 1 < v.a.size() ? ",\n" : "\n");
      return o + pad + "]";
    }
    case Json::Obj: {
      if (v.o.empty()) return "{}";
      std::string o = "{\n";
      for (size_t i = 0; i < v.o.size(); i++) o += pad1 + json_quote(v.o[i].first) + ": " + json_write(v.o[i].second, ind + 1) + (i + 1 < v.o.size() ? ",\n" : "\n");
      return o + pad + "}";
    }
  }
  return "null";
}

}  // namespace tdfmm
