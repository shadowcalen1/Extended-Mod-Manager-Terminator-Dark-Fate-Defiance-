#include "util.hpp"
#include <fstream>
#include <sstream>
#if defined(_WIN32)
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <unistd.h>
#endif

namespace tdfmm {

fs::path rel_to(const fs::path &p, const fs::path &base) {
  fs::path b = base.lexically_normal();
  if (!b.has_filename() && b.has_parent_path() && b != b.root_path()) b = b.parent_path();   // "x/" -> "x"
  return p.lexically_normal().lexically_relative(b);
}

bool read_file(const fs::path &p, std::string &out) {
  // in one read of the whole size: the stream's own 4 KB reads made ~85,000 calls for one rebuild (mods ship mission
  // scripts as 1.3 MB copies; 2 Dec)
  std::ifstream f(p, std::ios::binary | std::ios::ate);
  if (!f) return false;
  std::streamoff n = f.tellg();
  if (n < 0) return false;
  out.resize((size_t)n);
  f.seekg(0);
  if (n > 0 && !f.read(&out[0], n)) return false;
  return true;
}

// a temp file beside the target, flushed to disk, then moved over it: a crash or power cut mid-write leaves the old
// file or the new one, never a cut-off one (the player's mods.json above all; audit 1 Dec, item 2)
bool write_file(const fs::path &p, const std::string &data) {
  std::error_code ec;
  if (p.has_parent_path()) fs::create_directories(p.parent_path(), ec);
  fs::path tmp = p;
  tmp += ".tdfmm_tmp";
#if defined(_WIN32)
  HANDLE h = CreateFileW(tmp.wstring().c_str(), GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
  if (h == INVALID_HANDLE_VALUE) return false;
  DWORD w = 0;
  bool ok = (data.empty() || (WriteFile(h, data.data(), (DWORD)data.size(), &w, NULL) && w == data.size())) && FlushFileBuffers(h);
  CloseHandle(h);
  if (ok) ok = MoveFileExW(tmp.wstring().c_str(), p.wstring().c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
  if (!ok) DeleteFileW(tmp.wstring().c_str());
  return ok;
#else
  FILE *f = fopen(tmp.c_str(), "wb");
  if (!f) return false;
  bool ok = fwrite(data.data(), 1, data.size(), f) == data.size() && fflush(f) == 0 && fsync(fileno(f)) == 0;
  ok = fclose(f) == 0 && ok;
  if (ok) fs::rename(tmp, p, ec), ok = !ec;
  if (!ok) fs::remove(tmp, ec);
  return ok;
#endif
}

bool valid_utf8(const std::string &s) {
  size_t i = 0, n = s.size();
  while (i < n) {
    unsigned char c = (unsigned char)s[i];
    if (c < 0x80) { i++; continue; }
    int k = (c >> 5) == 6 ? 1 : (c >> 4) == 14 ? 2 : (c >> 3) == 30 ? 3 : -1;
    if (k < 0 || i + k >= n) return false;
    for (int j = 1; j <= k; j++) if (((unsigned char)s[i + j] >> 6) != 2) return false;
    i += k + 1;
  }
  return true;
}

std::string shorten(const std::string &s, size_t n) {
  std::string o;
  for (char c : s) {
    if (c == '\r') continue;
    if (c == '\n' || c == '\t') { o += ' '; continue; }
    o += c;
  }
  if (o.size() > n) {
    size_t cut = n;
    while (cut > 0 && ((unsigned char)o[cut] >> 6) == 2) cut--;  // don't split a UTF-8 sequence
    o.resize(cut);
    o += "...";
  }
  return "\"" + o + "\"";
}

static bool gm(const char *p, const char *s) {
  for (;;) {
    if (!*p) return !*s;
    if (p[0] == '*' && p[1] == '*') {
      p += 2;
      if (*p == '/') p++;
      for (const char *t = s;; t++) {
        if (gm(p, t)) return true;
        if (!*t) return false;
      }
    }
    if (*p == '*') {
      p++;
      for (const char *t = s;; t++) {
        if (gm(p, t)) return true;
        if (!*t || *t == '/') return false;
      }
    }
    if (!*s || *p != *s) return false;
    p++, s++;
  }
}
bool glob_match(const std::string &pat, const std::string &path) { return gm(norm_path(pat).c_str(), path.c_str()); }

bool File64::open(const fs::path &p) {
#if defined(_WIN32)
  f = _wfopen(p.wstring().c_str(), L"rb");
#else
  f = fopen(p.c_str(), "rb");
#endif
  return f != nullptr;
}
bool File64::read_at(uint64_t off, void *buf, size_t n) {
#if defined(_WIN32)
  if (_fseeki64(f, (long long)off, SEEK_SET) != 0) return false;
#else
  if (fseeko(f, (off_t)off, SEEK_SET) != 0) return false;
#endif
  return fread(buf, 1, n, f) == n;
}
uint64_t File64::size() {
#if defined(_WIN32)
  _fseeki64(f, 0, SEEK_END);
  return (uint64_t)_ftelli64(f);
#else
  fseeko(f, 0, SEEK_END);
  return (uint64_t)ftello(f);
#endif
}
File64::~File64() { if (f) fclose(f); }

}  // namespace tdfmm
