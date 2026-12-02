#include "pak.hpp"
#include <algorithm>
#include <cstring>
#include "../third_party/miniz/miniz_tinfl.h"

namespace tdfmm {

const char *PAK_PASSWORD = "oKoo$]bnGTKJLMNBA9A";

static uint32_t g_crc_table[256];
static bool g_crc_ready = false;
static void crc_init() {
  for (uint32_t i = 0; i < 256; i++) {
    uint32_t c = i;
    for (int k = 0; k < 8; k++) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
    g_crc_table[i] = c;
  }
  g_crc_ready = true;
}
static inline uint32_t crc_byte(uint32_t crc, uint8_t b) { return g_crc_table[(crc ^ b) & 0xff] ^ (crc >> 8); }
uint32_t crc32_update(uint32_t crc, const void *p, size_t n) {
  if (!g_crc_ready) crc_init();
  crc = ~crc;
  const uint8_t *q = (const uint8_t *)p;
  for (size_t i = 0; i < n; i++) crc = crc_byte(crc, q[i]);
  return ~crc;
}

static inline uint16_t rd16(const uint8_t *p) { return uint16_t(p[0] | (p[1] << 8)); }
static inline uint32_t rd32(const uint8_t *p) { return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24); }
static inline uint64_t rd64(const uint8_t *p) { return uint64_t(rd32(p)) | (uint64_t(rd32(p + 4)) << 32); }

bool Pak::open(const fs::path &p, std::string &err) {
  if (!g_crc_ready) crc_init();
  path_ = p;
  if (!f_.open(p)) { err = "can't open"; return false; }
  uint64_t size = f_.size();
  if (size < 22) { err = "too small"; return false; }
  size_t tail = (size_t)std::min<uint64_t>(size, 65557 + 20);
  std::vector<uint8_t> t(tail);
  if (!f_.read_at(size - tail, t.data(), tail)) { err = "read error"; return false; }
  long eocd = -1;
  for (long i = (long)tail - 22; i >= 0; i--)
    if (rd32(&t[i]) == 0x06054b50) { eocd = i; break; }
  if (eocd < 0) { err = "no end of central directory"; return false; }
  uint64_t cd_count = rd16(&t[eocd + 10]), cd_size = rd32(&t[eocd + 12]), cd_off = rd32(&t[eocd + 16]);
  if (cd_count == 0xffff || cd_size == 0xffffffffu || cd_off == 0xffffffffu) {  // ZIP64
    if (eocd < 20 || rd32(&t[eocd - 20]) != 0x07064b50) { err = "ZIP64 locator missing"; return false; }
    uint64_t z64 = rd64(&t[eocd - 20 + 8]);
    uint8_t h[56];
    if (!f_.read_at(z64, h, 56) || rd32(h) != 0x06064b50) { err = "ZIP64 record missing"; return false; }
    cd_count = rd64(h + 32), cd_size = rd64(h + 40), cd_off = rd64(h + 48);
  }
  std::vector<uint8_t> cd((size_t)cd_size);
  if (!f_.read_at(cd_off, cd.data(), cd.size())) { err = "can't read central directory"; return false; }
  size_t pos = 0;
  for (uint64_t n = 0; n < cd_count; n++) {
    if (pos + 46 > cd.size() || rd32(&cd[pos]) != 0x02014b50) { err = "bad central directory"; return false; }
    const uint8_t *h = &cd[pos];
    PakEntry e;
    e.flags = rd16(h + 8), e.method = rd16(h + 10), e.dostime = rd32(h + 12), e.crc = rd32(h + 16);
    e.csize = rd32(h + 20), e.usize = rd32(h + 24);
    uint16_t nl = rd16(h + 28), xl = rd16(h + 30), cl = rd16(h + 32);
    e.local_off = rd32(h + 42);
    if (pos + 46 + nl + xl + cl > cd.size()) { err = "bad central directory"; return false; }
    e.name.assign((const char *)h + 46, nl);
    const uint8_t *x = h + 46 + nl, *xe = x + xl;
    while (x + 4 <= xe) {
      uint16_t id = rd16(x), sz = rd16(x + 2);
      if (id == 1) {
        const uint8_t *q = x + 4;
        if (e.usize == 0xffffffffu && q + 8 <= x + 4 + sz) e.usize = rd64(q), q += 8;
        if (e.csize == 0xffffffffu && q + 8 <= x + 4 + sz) e.csize = rd64(q), q += 8;
        if (e.local_off == 0xffffffffu && q + 8 <= x + 4 + sz) e.local_off = rd64(q), q += 8;
      }
      x += 4 + sz;
    }
    pos += 46 + nl + xl + cl;
    if (e.name.empty() || e.name.back() == '/') continue;
    if (!valid_utf8(e.name)) { skipped_++; continue; }  // the game skips these too (game.log: "Skipped 96 archive entries")
    entries_[norm_path(e.name)] = e;
  }
  return true;
}

bool Pak::read(const PakEntry &e, std::string &out, std::string &err) {
  uint8_t lh[30];
  if (!f_.read_at(e.local_off, lh, 30) || rd32(lh) != 0x04034b50) { err = "bad local header"; return false; }
  uint64_t data = e.local_off + 30 + rd16(lh + 26) + rd16(lh + 28);
  std::vector<uint8_t> buf((size_t)e.csize);
  if (e.csize && !f_.read_at(data, buf.data(), buf.size())) { err = "read error"; return false; }
  size_t start = 0;
  if (e.flags & 1) {  // ZipCrypto
    uint32_t k0 = 0x12345678, k1 = 0x23456789, k2 = 0x34567890;
    auto upd = [&](uint8_t c) {
      k0 = crc_byte(k0, c);
      k1 = (k1 + (k0 & 0xff)) * 134775813u + 1;
      k2 = crc_byte(k2, uint8_t(k1 >> 24));
    };
    for (const char *p = PAK_PASSWORD; *p; p++) upd((uint8_t)*p);
    for (auto &c : buf) {
      uint16_t t = uint16_t(k2 | 2);
      c ^= uint8_t((t * (t ^ 1)) >> 8);
      upd(c);
    }
    if (buf.size() < 12) { err = "short encrypted entry"; return false; }
    start = 12;
  }
  out.clear();
  if (e.method == 0) {
    out.assign((const char *)buf.data() + start, buf.size() - start);
  } else if (e.method == 8) {
    out.resize((size_t)e.usize);
    size_t got = tinfl_decompress_mem_to_mem(out.empty() ? nullptr : &out[0], out.size(), buf.data() + start, buf.size() - start, 0);
    if (got == TINFL_DECOMPRESS_MEM_TO_MEM_FAILED || got != e.usize) { err = "inflate failed"; return false; }
  } else {
    err = "unknown method " + std::to_string(e.method);
    return false;
  }
  if (crc32_update(0, out.data(), out.size()) != e.crc) { err = "CRC mismatch (wrong password?)"; return false; }
  return true;
}

}  // namespace tdfmm
