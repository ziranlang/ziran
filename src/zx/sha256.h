#ifndef ZIRAN_ZX_SHA256_H
#define ZIRAN_ZX_SHA256_H

#include <stdint.h>
#include <stddef.h>
#include <string.h>

/* Portable SHA-256 for package and installed-image identity checks. */
static inline uint32_t zx_sha256_rotate(uint32_t x, int n) {
  return (x >> n) | (x << (32 - n));
}

static inline void zx_sha256_compress(uint32_t state[8], const unsigned char *block) {
  static const uint32_t k[64] = {
      0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1,
      0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3,
      0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174, 0xe49b69c1, 0xefbe4786,
      0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
      0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147,
      0x06ca6351, 0x14292967, 0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13,
      0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85, 0xa2bfe8a1, 0xa81a664b,
      0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
      0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a,
      0x5b9cca4f, 0x682e6ff3, 0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208,
      0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
  uint32_t w[64];
  for (int i = 0; i < 16; i++) {
    w[i] = ((uint32_t)block[i * 4] << 24) | ((uint32_t)block[i * 4 + 1] << 16) |
           ((uint32_t)block[i * 4 + 2] << 8) | (uint32_t)block[i * 4 + 3];
  }
  for (int i = 16; i < 64; i++) {
    uint32_t s0 = zx_sha256_rotate(w[i - 15], 7) ^ zx_sha256_rotate(w[i - 15], 18) ^
                  (w[i - 15] >> 3);
    uint32_t s1 = zx_sha256_rotate(w[i - 2], 17) ^ zx_sha256_rotate(w[i - 2], 19) ^
                  (w[i - 2] >> 10);
    w[i] = w[i - 16] + s0 + w[i - 7] + s1;
  }
  uint32_t a = state[0];
  uint32_t b = state[1];
  uint32_t c = state[2];
  uint32_t d = state[3];
  uint32_t e = state[4];
  uint32_t f = state[5];
  uint32_t g = state[6];
  uint32_t h = state[7];
  for (int i = 0; i < 64; i++) {
    uint32_t t1 =
        h +
        (zx_sha256_rotate(e, 6) ^ zx_sha256_rotate(e, 11) ^ zx_sha256_rotate(e, 25)) +
        ((e & f) ^ (~e & g)) + k[i] + w[i];
    uint32_t t2 =
        (zx_sha256_rotate(a, 2) ^ zx_sha256_rotate(a, 13) ^ zx_sha256_rotate(a, 22)) +
        ((a & b) ^ (a & c) ^ (b & c));
    h = g;
    g = f;
    f = e;
    e = d + t1;
    d = c;
    c = b;
    b = a;
    a = t1 + t2;
  }
  state[0] += a;
  state[1] += b;
  state[2] += c;
  state[3] += d;
  state[4] += e;
  state[5] += f;
  state[6] += g;
  state[7] += h;
}

typedef struct {
  uint32_t state[8];
  uint64_t length;
  unsigned char block[64];
} ZxSha256;

static inline ZxSha256 zx_sha256_begin(void) {
  return (ZxSha256){.state = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
                              0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19}};
}

static inline void zx_sha256_update(ZxSha256 *hash, const void *data, size_t length) {
  const unsigned char *bytes = data;
  size_t used = hash->length % 64;
  hash->length += length;
  if (used && length) {
    size_t fill = length < 64 - used ? length : 64 - used;
    memcpy(hash->block + used, bytes, fill);
    bytes += fill;
    length -= fill;
    if (used + fill == 64) {
      zx_sha256_compress(hash->state, hash->block);
    }
  }
  while (length >= 64) {
    zx_sha256_compress(hash->state, bytes);
    bytes += 64;
    length -= 64;
  }
  if (length) {
    memcpy(hash->block, bytes, length);
  }
}

/* Finalize a snapshot without modifying the accumulated state. */
static inline void zx_sha256_finish(ZxSha256 hash, char out[65]) {
  static const char hex[] = "0123456789abcdef";
  uint64_t bits = hash.length * 8;
  unsigned char tail[128];
  size_t rest = hash.length % 64;
  memcpy(tail, hash.block, rest);
  tail[rest++] = 0x80;
  size_t padded = rest <= 56 ? 64 : 128;
  memset(tail + rest, 0, padded - rest);
  for (int i = 0; i < 8; i++) {
    tail[padded - 1 - i] = (unsigned char)(bits >> (i * 8));
  }
  zx_sha256_compress(hash.state, tail);
  if (padded == 128) {
    zx_sha256_compress(hash.state, tail + 64);
  }
  for (int i = 0; i < 8; i++) {
    for (int j = 0; j < 4; j++) {
      out[i * 8 + j * 2] = hex[(hash.state[i] >> (28 - j * 8)) & 15];
      out[i * 8 + j * 2 + 1] = hex[(hash.state[i] >> (24 - j * 8)) & 15];
    }
  }
  out[64] = 0;
}

static inline void zx_sha256_hex(const char *data, size_t length, char out[65]) {
  ZxSha256 hash = zx_sha256_begin();
  zx_sha256_update(&hash, data, length);
  zx_sha256_finish(hash, out);
}

#endif
