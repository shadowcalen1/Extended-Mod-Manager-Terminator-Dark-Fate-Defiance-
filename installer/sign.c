/* sign.c - tdfmm_sign: Ed25519 keys and signatures for loader updates (docs/STEAM.md). AGPL-3.0.

     tdfmm_sign keygen <secret key file> <public key file>   a new key pair (hex text); keep the secret one OUTSIDE the
                                                              repository; the public one goes into
                                                              installer/signing_public_key.txt
     tdfmm_sign sign <secret key file> <file>...             writes <file>.sig (128 hex digits) for each file
     tdfmm_sign verify <public key file> <file>...           checks <file>.sig; exit 0 only if all are good

   Builds for Windows (with zig, beside the setup) and for Linux or macOS with any C compiler. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "monocypher/monocypher.h"
#include "monocypher/monocypher-ed25519.h"
#ifdef _WIN32
#include <windows.h>
#include <bcrypt.h>
static int random_bytes(uint8_t *b, size_t n) { return BCryptGenRandom(NULL, b, (ULONG)n, BCRYPT_USE_SYSTEM_PREFERRED_RNG) == 0; }
#else
static int random_bytes(uint8_t *b, size_t n) {
  FILE *f = fopen("/dev/urandom", "rb");
  int ok = f && fread(b, 1, n, f) == n;
  if (f) fclose(f);
  return ok;
}
#endif

static unsigned char *read_file(const char *p, size_t *n) {
  FILE *f = fopen(p, "rb");
  if (!f) return NULL;
  fseek(f, 0, SEEK_END);
  long l = ftell(f);
  fseek(f, 0, SEEK_SET);
  unsigned char *b = malloc((size_t)l + 1);
  if (!b || fread(b, 1, (size_t)l, f) != (size_t)l) { fclose(f); free(b); return NULL; }
  fclose(f);
  b[l] = 0;
  *n = (size_t)l;
  return b;
}
static int write_hex(const char *p, const uint8_t *b, size_t n) {
  FILE *f = fopen(p, "wb");
  if (!f) return 0;
  for (size_t i = 0; i < n; i++) fprintf(f, "%02x", b[i]);
  fputc('\n', f);
  return fclose(f) == 0;
}
static int read_hex(const char *p, uint8_t *b, size_t n) {   /* exactly n bytes of hex, whitespace ignored */
  size_t l;
  unsigned char *t = read_file(p, &l);
  if (!t) return 0;
  size_t k = 0;
  int hi = -1;
  for (size_t i = 0; i < l; i++) {
    int c = t[i], v = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
    if (v < 0) { if (c == ' ' || c == '\n' || c == '\r' || c == '\t') continue; free(t); return 0; }
    if (hi < 0) hi = v;
    else { if (k >= n) { free(t); return 0; } b[k++] = (uint8_t)(hi << 4 | v), hi = -1; }
  }
  free(t);
  return k == n && hi < 0;
}

int main(int argc, char **argv) {
  if (argc == 4 && !strcmp(argv[1], "keygen")) {
    uint8_t seed[32], sk[64], pk[32];
    if (!random_bytes(seed, 32)) { fprintf(stderr, "no random source\n"); return 1; }
    crypto_ed25519_key_pair(sk, pk, seed);   /* wipes seed; sk = seed + pk */
    if (!write_hex(argv[2], sk, 32) || !write_hex(argv[3], pk, 32)) { fprintf(stderr, "can't write the key files\n"); return 1; }
    crypto_wipe(sk, 64);
    printf("secret key: %s (keep it out of the repository)\npublic key: %s\n", argv[2], argv[3]);
    return 0;
  }
  if (argc >= 4 && !strcmp(argv[1], "sign")) {
    uint8_t seed[32], sk[64], pk[32];
    if (!read_hex(argv[2], seed, 32)) { fprintf(stderr, "%s isn't a secret key file\n", argv[2]); return 1; }
    crypto_ed25519_key_pair(sk, pk, seed);
    for (int i = 3; i < argc; i++) {
      size_t n;
      unsigned char *m = read_file(argv[i], &n);
      if (!m) { fprintf(stderr, "can't read %s\n", argv[i]); return 1; }
      uint8_t sig[64];
      crypto_ed25519_sign(sig, sk, m, n);
      free(m);
      char out[4096];
      snprintf(out, sizeof out, "%s.sig", argv[i]);
      if (!write_hex(out, sig, 64)) { fprintf(stderr, "can't write %s\n", out); return 1; }
      printf("signed: %s\n", out);
    }
    crypto_wipe(sk, 64);
    return 0;
  }
  if (argc >= 4 && !strcmp(argv[1], "verify")) {
    uint8_t pk[32];
    if (!read_hex(argv[2], pk, 32)) { fprintf(stderr, "%s isn't a public key file\n", argv[2]); return 1; }
    int bad = 0;
    for (int i = 3; i < argc; i++) {
      size_t n;
      unsigned char *m = read_file(argv[i], &n);
      char sp[4096];
      snprintf(sp, sizeof sp, "%s.sig", argv[i]);
      uint8_t sig[64];
      int ok = m && read_hex(sp, sig, 64) && crypto_ed25519_check(sig, pk, m, n) == 0;
      free(m);
      printf("%s: %s\n", argv[i], ok ? "good signature" : "NOT signed by this key");
      bad |= !ok;
    }
    return bad;
  }
  fprintf(stderr, "tdfmm_sign keygen <secret key file> <public key file>\n"
                  "tdfmm_sign sign <secret key file> <file>...\n"
                  "tdfmm_sign verify <public key file> <file>...\n");
  return 2;
}
