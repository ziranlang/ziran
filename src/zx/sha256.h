#ifndef ZIRAN_ZX_SHA256_H
#define ZIRAN_ZX_SHA256_H

#include <stdint.h>
#include <stddef.h>
#include <string.h>

#include "../../modules/crypto/sha256.h"

typedef struct {
  uint32_t state[8];
  uint64_t length;
  unsigned char block[64];
} ZxSha256;

static inline ZxSha256 zx_sha256_begin(void) {
  ZxSha256 hash = {0};
  memcpy(hash.state, zx_sha256_initial, sizeof hash.state);
  return hash;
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
