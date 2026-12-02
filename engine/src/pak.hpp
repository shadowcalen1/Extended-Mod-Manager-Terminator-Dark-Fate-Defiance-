// pak.hpp - reader for the game's .pak files: zip archives, ZipCrypto with one password, stored or deflated, ZIP64
#pragma once
#include <map>
#include <memory>
#include "util.hpp"

namespace tdfmm {

extern const char *PAK_PASSWORD;

struct PakEntry {
  std::string name;  // as stored (UTF-8)
  uint64_t csize = 0, usize = 0, local_off = 0;
  uint16_t method = 0, flags = 0;
  uint32_t crc = 0, dostime = 0;
};

class Pak {
 public:
  bool open(const fs::path &p, std::string &err);
  const std::map<std::string, PakEntry> &entries() const { return entries_; }  // key: norm_path(name)
  bool read(const PakEntry &e, std::string &out, std::string &err);
  const fs::path &path() const { return path_; }
  size_t skipped_names() const { return skipped_; }

 private:
  fs::path path_;
  File64 f_;
  std::map<std::string, PakEntry> entries_;
  size_t skipped_ = 0;
};

uint32_t crc32_update(uint32_t crc, const void *p, size_t n);

}  // namespace tdfmm
