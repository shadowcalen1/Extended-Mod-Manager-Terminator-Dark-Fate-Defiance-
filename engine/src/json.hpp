// json.hpp - a minimal JSON reader (mods.json, mod.json, tdfmm.json)
#pragma once
#include <map>
#include <memory>
#include <algorithm>
#include <string>
#include <vector>

namespace tdfmm {

struct Json {
  enum Type { Null, Bool, Num, Str, Arr, Obj } type = Null;
  bool b = false;
  double n = 0;
  std::string s;
  std::vector<Json> a;
  std::vector<std::pair<std::string, Json>> o;  // keeps order

  const Json *get(const std::string &k) const {
    for (auto &kv : o) if (kv.first == k) return &kv.second;
    return nullptr;
  }
  // a key matched without regard to ASCII case: mod folders as keys (Windows folder names; the game's mods.json can
  // spell one differently from tdfmm.json, 4 Dec)
  const Json *get_ci(const std::string &k) const {
    if (auto *v = get(k)) return v;
    for (auto &kv : o)
      if (kv.first.size() == k.size() &&
          std::equal(kv.first.begin(), kv.first.end(), k.begin(), [](char a, char b) {
            return (a >= 'A' && a <= 'Z' ? a + 32 : a) == (b >= 'A' && b <= 'Z' ? b + 32 : b);
          }))
        return &kv.second;
    return nullptr;
  }
  std::string str(const std::string &k, const std::string &def = "") const {
    auto *v = get(k);
    return v && v->type == Str ? v->s : def;
  }
  bool boolean(const std::string &k, bool def = false) const {
    auto *v = get(k);
    return v && v->type == Bool ? v->b : def;
  }
};

bool json_parse(const std::string &text, Json &out, std::string &err);
std::string json_quote(const std::string &s);
// as the game writes its JSON files: 4-space indents, keys in their order
std::string json_write(const Json &v, int indent = 0);

}  // namespace tdfmm
