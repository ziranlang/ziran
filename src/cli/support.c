#define _GNU_SOURCE

#include <ctype.h>
#include <errno.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include "cli.h"

void bundle_fatal(const char *fmt, ...) {
  va_list ap;
  fputs("zi: ", stderr);
  va_start(ap, fmt);
  vfprintf(stderr, fmt, ap);
  va_end(ap);
  fputc('\n', stderr);
  exit(1);
}

/* ---- growing text buffer ---- */

static void buf_grow(Buf *b, size_t extra) {
  if (b->len + extra + 1 <= b->cap) {
    return;
  }
  while (b->cap < b->len + extra + 1) {
    b->cap = b->cap ? b->cap * 2 : 4096;
  }
  b->data = realloc(b->data, b->cap);
  if (!b->data) {
    bundle_fatal("out of memory");
  }
}

void buf_add(Buf *b, const char *text, size_t len) {
  buf_grow(b, len);
  memcpy(b->data + b->len, text, len);
  b->len += len;
  b->data[b->len] = 0;
}

void buf_puts(Buf *b, const char *text) {
  buf_add(b, text, strlen(text));
}

void buf_printf(Buf *b, const char *fmt, ...) {
  va_list ap;
  char stack[1024];
  va_start(ap, fmt);
  int n = vsnprintf(stack, sizeof stack, fmt, ap);
  va_end(ap);
  if (n < 0) {
    bundle_fatal("format error");
  }
  if ((size_t)n < sizeof stack) {
    buf_add(b, stack, (size_t)n);
    return;
  }
  char *heap = malloc((size_t)n + 1);
  if (!heap) {
    bundle_fatal("out of memory");
  }
  va_start(ap, fmt);
  vsnprintf(heap, (size_t)n + 1, fmt, ap);
  va_end(ap);
  buf_add(b, heap, (size_t)n);
  free(heap);
}

/* ---- SHA-256 (cache identity) ---- */

typedef struct {
  uint32_t state[8];
  unsigned long long bits;
  unsigned char block[64];
  size_t used;
} Sha256;

static uint32_t sha_ror(uint32_t x, int n) {
  return (x >> n) | (x << (32 - n));
}

static void sha_compress(Sha256 *s, const unsigned char *p) {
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
    w[i] = ((unsigned long)p[i * 4] << 24) | (p[i * 4 + 1] << 16) |
           (p[i * 4 + 2] << 8) | p[i * 4 + 3];
  }
  for (int i = 16; i < 64; i++) {
    unsigned long s0 =
        sha_ror(w[i - 15], 7) ^ sha_ror(w[i - 15], 18) ^ (w[i - 15] >> 3);
    unsigned long s1 = sha_ror(w[i - 2], 17) ^ sha_ror(w[i - 2], 19) ^ (w[i - 2] >> 10);
    w[i] = w[i - 16] + s0 + w[i - 7] + s1;
  }
  uint32_t a = s->state[0], b = s->state[1], c = s->state[2], d = s->state[3];
  uint32_t e = s->state[4], f = s->state[5], g = s->state[6], h = s->state[7];
  for (int i = 0; i < 64; i++) {
    unsigned long s1 = sha_ror(e, 6) ^ sha_ror(e, 11) ^ sha_ror(e, 25);
    unsigned long ch = (e & f) ^ (~e & g);
    unsigned long t1 = h + s1 + ch + k[i] + w[i];
    unsigned long s0 = sha_ror(a, 2) ^ sha_ror(a, 13) ^ sha_ror(a, 22);
    unsigned long maj = (a & b) ^ (a & c) ^ (b & c);
    unsigned long t2 = s0 + maj;
    h = g;
    g = f;
    f = e;
    e = d + t1;
    d = c;
    c = b;
    b = a;
    a = t1 + t2;
  }
  s->state[0] += a;
  s->state[1] += b;
  s->state[2] += c;
  s->state[3] += d;
  s->state[4] += e;
  s->state[5] += f;
  s->state[6] += g;
  s->state[7] += h;
}

static void sha256_init(Sha256 *s) {
  static const uint32_t iv[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
                                 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
  memcpy(s->state, iv, sizeof iv);
  s->bits = 0;
  s->used = 0;
}

static void sha256_update(Sha256 *s, const unsigned char *data, size_t len) {
  s->bits += (unsigned long long)len * 8;
  while (len) {
    size_t take = 64 - s->used;
    if (take > len) {
      take = len;
    }
    memcpy(s->block + s->used, data, take);
    s->used += take;
    data += take;
    len -= take;
    if (s->used == 64) {
      sha_compress(s, s->block);
      s->used = 0;
    }
  }
}

static void sha256_final(Sha256 *s, unsigned char out[32]) {
  unsigned long long bits = s->bits;
  unsigned char pad = 0x80;
  sha256_update(s, &pad, 1);
  s->bits = bits;
  unsigned char zero = 0;
  while (s->used != 56) {
    sha256_update(s, &zero, 1);
  }
  unsigned char tail[8];
  for (int i = 0; i < 8; i++) {
    tail[i] = (unsigned char)(bits >> (56 - i * 8));
  }
  sha256_update(s, tail, 8);
  for (int i = 0; i < 8; i++) {
    out[i * 4] = (unsigned char)(s->state[i] >> 24);
    out[i * 4 + 1] = (unsigned char)(s->state[i] >> 16);
    out[i * 4 + 2] = (unsigned char)(s->state[i] >> 8);
    out[i * 4 + 3] = (unsigned char)s->state[i];
  }
}

void sha256_hex(const unsigned char *data, size_t len, char out[65]) {
  Sha256 s;
  sha256_init(&s);
  sha256_update(&s, data, len);
  unsigned char digest[32];
  sha256_final(&s, digest);
  for (int i = 0; i < 32; i++) {
    sprintf(out + i * 2, "%02x", digest[i]);
  }
}

/* ---- module IDs and shared image prefixes ---- */

void check_module_id(const char *id) {
  const char *segment = id;
  int chars = 0;
  for (const char *p = id;; p++) {
    if (*p == '/' || !*p) {
      if (!chars || (chars == 1 && segment[0] == '.') ||
          (chars == 2 && segment[0] == '.' && segment[1] == '.')) {
        bundle_fatal("invalid module ID: %s", id);
      }
      if (!*p) {
        break;
      }
      segment = p + 1;
      chars = 0;
      continue;
    }
    if (!(isalnum((unsigned char)*p) || *p == '_' || *p == '.' || *p == '-')) {
      bundle_fatal("invalid module ID: %s", id);
    }
    chars++;
  }
}

static const unsigned char *take_bytes(const unsigned char **at,
                                       const unsigned char *end, size_t count,
                                       const char *expected) {
  if ((size_t)(end - *at) < count) {
    bundle_fatal("%s: truncated image", expected);
  }
  const unsigned char *value = *at;
  *at += count;
  return value;
}

static void take_string(const unsigned char **at, const unsigned char *end,
                        const char *expected, char *out, size_t cap) {
  const unsigned char *len = take_bytes(at, end, 2, expected);
  size_t n = (size_t)len[0] | ((size_t)len[1] << 8);
  const unsigned char *raw = take_bytes(at, end, n, expected);
  if (n >= cap) {
    bundle_fatal("%s: image string is too long", expected);
  }
  memcpy(out, raw, n);
  out[n] = 0;
  check_module_id(out);
}

/* Read only the shared image metadata prefix; native hosts decode views. */
int parse_image_prefix(const unsigned char *data, size_t len, const char *expected,
                       int want_app, Dependency *deps, int *ndeps) {
  const unsigned char header_app[8] = {'Z', 'X', '0', '1', ZX_APP_VERSION, 0, 0, 0};
  const unsigned char header_lib[8] = {'Z', 'X', 'L', '1', ZX_LIBRARY_VERSION, 0, 0, 0};
  if (len > IMAGE_LIMIT) {
    bundle_fatal("%s: image exceeds the 16 MiB registry limit", expected);
  }
  if (len < 8 || memcmp(data, want_app ? header_app : header_lib, 8)) {
    bundle_fatal("%s: unsupported %s image", expected, want_app ? "app" : "library");
  }
  const unsigned char *at = data + 8, *end = data + len;
  if (*take_bytes(&at, end, 1, expected) != 0x0b) {
    bundle_fatal("%s: image identity mismatch", expected);
  }
  char identity[BUNDLE_MAX_APP_ID];
  take_string(&at, end, expected, identity, sizeof identity);
  if (strcmp(identity, expected)) {
    bundle_fatal("%s: image identity mismatch", expected);
  }
  *ndeps = 0;
  while (at < end && (*at == 0x0c || *at == 0x0d)) {
    int tag = *take_bytes(&at, end, 1, expected);
    if (tag == 0x0c) {
      char alias[BUNDLE_MAX_APP_ID], ref[BUNDLE_MAX_APP_ID];
      take_string(&at, end, expected, alias, sizeof alias);
      take_string(&at, end, expected, ref, sizeof ref);
      /* `ziran` is the runtime-provided built-in namespace. */
      if (!strcmp(ref, "ziran")) {
        continue;
      }
      for (int i = 0; i < *ndeps; i++) {
        if (!strcmp(deps[i].id, alias)) {
          bundle_fatal("%s: invalid import", expected);
        }
      }
      if (*ndeps >= MAX_DEPS) {
        bundle_fatal("%s: too many imports", expected);
      }
      snprintf(deps[*ndeps].id, sizeof deps[*ndeps].id, "%s", ref);
      deps[*ndeps].app = 2;
      (*ndeps)++;
    } else {
      char name[BUNDLE_MAX_APP_ID];
      take_string(&at, end, expected, name, sizeof name);
      int kind = *take_bytes(&at, end, 1, expected);
      if (kind > 2) {
        bundle_fatal("%s: invalid export", expected);
      }
      int params = *take_bytes(&at, end, 1, expected);
      if (params > 15) {
        bundle_fatal("%s: invalid export", expected);
      }
      int nargs = *take_bytes(&at, end, 1, expected);
      if (nargs > 4 || (params >> nargs)) {
        bundle_fatal("%s: invalid export signature", expected);
      }
      const unsigned char *len = take_bytes(&at, end, 2, expected);
      size_t code = (size_t)len[0] | ((size_t)len[1] << 8);
      take_bytes(&at, end, code, expected);
    }
  }
  if (!want_app && at < end && at[0] == 0x11) {
    const unsigned char *rec = take_bytes(&at, end, 3, expected);
    int count = rec[1] | (rec[2] << 8);
    for (int i = 0; i < count; i++) {
      const unsigned char *slen = take_bytes(&at, end, 2, expected);
      size_t sl = (size_t)slen[0] | ((size_t)slen[1] << 8);
      take_bytes(&at, end, sl, expected);
    }
  }
  if (at >= end) {
    bundle_fatal("%s: invalid image body", expected);
  }

  if (!want_app && !(end - at == 1 && at[0] == 0xff)) {
    bundle_fatal("%s: invalid image body", expected);
  }
  return 0;
}

unsigned char *read_file(const char *path, size_t *len_out) {
  FILE *file = fopen(path, "rb");
  if (!file) {
    bundle_fatal("%s: %s", path, strerror(errno));
  }
  size_t cap = 1 << 20, len = 0;
  unsigned char *data = malloc(cap);
  if (!data) {
    bundle_fatal("out of memory");
  }
  for (;;) {
    if (len == cap) {
      cap *= 2;
      data = realloc(data, cap);
      if (!data) {
        bundle_fatal("out of memory");
      }
    }
    size_t got = fread(data + len, 1, cap - len, file);
    len += got;
    if (got == 0) {
      break;
    }
  }
  int bad = ferror(file);
  fclose(file);
  if (bad) {
    bundle_fatal("%s: read error", path);
  }
  if (len > IMAGE_LIMIT) {
    bundle_fatal("%s: image exceeds the 16 MiB registry limit", path);
  }
  *len_out = len;
  return data;
}

void atomic_write(const char *path, const unsigned char *data, size_t len) {
  char dir[4096], base[4096];
  const char *slash = strrchr(path, '/');
  if (!slash) {
    snprintf(dir, sizeof dir, ".");
    snprintf(base, sizeof base, "%s", path);
  } else {
    snprintf(dir, sizeof dir, "%.*s", (int)(slash - path), path);
    snprintf(base, sizeof base, "%s", slash + 1);
  }
  pkg_mkdir_p(dir);
  char pattern[4200];
  snprintf(pattern, sizeof pattern, "%s/.%s.tmpXXXXXX", dir, base);
  int fd = mkstemp(pattern);
  if (fd < 0) {
    bundle_fatal("cannot create %s: %s", path, strerror(errno));
  }
  size_t written = 0;
  while (written < len) {
    ssize_t n = write(fd, data + written, len - written);
    if (n < 0) {
      bundle_fatal("cannot write %s: %s", path, strerror(errno));
    }
    written += (size_t)n;
  }
  close(fd);
  if (rename(pattern, path)) {
    bundle_fatal("cannot finalize %s: %s", path, strerror(errno));
  }
}

void trim_whitespace(char *text) {
  size_t n = strlen(text);
  while (n && (text[n - 1] == ' ' || text[n - 1] == '\t' || text[n - 1] == '\r' ||
               text[n - 1] == '\n')) {
    text[--n] = 0;
  }
  char *start = text;
  while (*start == ' ' || *start == '\t') {
    start++;
  }
  if (start != text) {
    memmove(text, start, strlen(start) + 1);
  }
}
