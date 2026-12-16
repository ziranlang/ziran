#ifndef ZIRAN_ZX_SHA256_H
#define ZIRAN_ZX_SHA256_H

#include <stdint.h>
#include <stddef.h>
#include <string.h>

#include "../../modules/crypto/sha256.h"

#if defined(__x86_64__) && (defined(__GNUC__) || defined(__clang__))
#include <cpuid.h>
#include <immintrin.h>

static inline int zx_has_sha_ni(void) {
  unsigned a, b, c, d;
  return __get_cpuid(1, &a, &b, &c, &d) && (c & bit_SSSE3) &&
         __get_cpuid_count(7, 0, &a, &b, &c, &d) && (b & (1u << 29));
}

/* SHA256RNDS2 takes the working state in ABEF and CDGH order. Keep it in
   registers across blocks. Only the first 16 words need a byte swap. */
__attribute__((target("sha,ssse3"))) static void
zx_sha256_blocks_ni(uint32_t state[8], const unsigned char *bytes, size_t blocks) {
  const __m128i reverse =
      _mm_setr_epi8(3, 2, 1, 0, 7, 6, 5, 4, 11, 10, 9, 8, 15, 14, 13, 12);
  __m128i abcd = _mm_shuffle_epi32(_mm_loadu_si128((const __m128i *)state), 0x1b);
  __m128i efgh = _mm_shuffle_epi32(_mm_loadu_si128((const __m128i *)(state + 4)), 0x1b);
  __m128i abef = _mm_unpackhi_epi64(efgh, abcd);
  __m128i cdgh = _mm_unpacklo_epi64(efgh, abcd);
  for (; blocks; blocks--, bytes += 64) {
    __m128i first = abef, second = cdgh;
    __m128i w[4];
#if defined(__clang__)
#pragma clang loop unroll(full)
#elif __GNUC__ >= 8
#pragma GCC unroll 16
#endif
    for (unsigned i = 0; i < 16; i++) {
      unsigned j = i & 3;
      if (i < 4) {
        w[j] = _mm_shuffle_epi8(_mm_loadu_si128((const __m128i *)(bytes + 16 * j)),
                                reverse);
      } else {
        __m128i next = _mm_sha256msg1_epu32(w[j], w[(j + 1) & 3]);
        __m128i last = w[(j + 3) & 3];
        next = _mm_add_epi32(next, _mm_alignr_epi8(last, w[(j + 2) & 3], 4));
        w[j] = _mm_sha256msg2_epu32(next, last);
      }
      __m128i rounds =
          _mm_add_epi32(w[j], _mm_loadu_si128((const __m128i *)(zx_sha256_k + 4 * i)));
      cdgh = _mm_sha256rnds2_epu32(cdgh, abef, rounds);
      abef = _mm_sha256rnds2_epu32(abef, cdgh, _mm_shuffle_epi32(rounds, 0x0e));
    }
    abef = _mm_add_epi32(abef, first);
    cdgh = _mm_add_epi32(cdgh, second);
  }
  abcd = _mm_unpackhi_epi64(cdgh, abef);
  efgh = _mm_unpacklo_epi64(cdgh, abef);
  _mm_storeu_si128((__m128i *)state, _mm_shuffle_epi32(abcd, 0x1b));
  _mm_storeu_si128((__m128i *)(state + 4), _mm_shuffle_epi32(efgh, 0x1b));
}
#endif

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
#if defined(__x86_64__) && (defined(__GNUC__) || defined(__clang__))
  /* Avoid the CPU feature query for short names, headers and partial blocks. */
  if (length >= 1024 && zx_has_sha_ni()) {
    zx_sha256_blocks_ni(hash->state, bytes, length / 64);
    bytes += length - length % 64;
    length %= 64;
  }
#endif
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
