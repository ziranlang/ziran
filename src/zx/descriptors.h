#ifndef ZIRAN_ZX_DESCRIPTORS_H
#define ZIRAN_ZX_DESCRIPTORS_H

/* Pure C99 descriptor wire reader. Bytes stay borrowed; only the sorted
 * record-start index is owned. Dispose the index on success and failure. */
#include "wire.h"
#include <stdlib.h>

typedef struct {
  const unsigned char *data;
  size_t length, at, begin;
  uint32_t count, words, *starts;
  const char *error;
} ZxDescriptors;

static inline void zx_descriptors_require(ZxDescriptors *d, int ok, const char *error) {
  if (!ok && !d->error) {
    d->error = error;
  }
}

static inline uint32_t zx_descriptors_word(ZxDescriptors *d) {
  if (d->error) {
    return 0;
  }
  if (d->at > d->length || d->length - d->at < 4) {
    d->error = "truncated descriptor";
    return 0;
  }
  uint32_t w = zx_image_word(d->data + d->at);
  d->at += 4;
  return w;
}

/* During decoding, count includes only completed, earlier records. */
static inline int zx_descriptors_has(const ZxDescriptors *d, uint32_t offset) {
  uint32_t lo = 0, hi = d->count;
  while (lo < hi) {
    uint32_t mid = lo + (hi - lo) / 2;
    if (d->starts[mid] < offset) {
      lo = mid + 1;
    } else {
      hi = mid;
    }
  }
  return lo < d->count && d->starts[lo] == offset;
}

static inline void zx_descriptors_ref(ZxDescriptors *d, const char *error) {
  uint32_t ref = zx_descriptors_word(d);
  zx_descriptors_require(d, zx_descriptors_has(d, ref), error);
}

static inline int zx_descriptors_export(const ZxDescriptors *d, uint32_t revision,
                                        uint32_t offset) {
  return offset == UINT32_MAX ||
         (revision == ZX_IMAGE_REV_TYPES && zx_descriptors_has(d, offset));
}

static inline void zx_descriptors_dispose(ZxDescriptors *d) {
  free(d->starts);
  d->starts = NULL;
  d->count = 0;
}

/* Reads the rev-2 count and records. Rev 1 consumes no table bytes.
 * Bounds counts before allocation and iteration; reports static errors. */
static inline int zx_descriptors_read(ZxDescriptors *d, const unsigned char *data,
                                      size_t length, size_t at, uint32_t revision,
                                      uint32_t texts) {
  memset(d, 0, sizeof *d);
  d->data = data;
  d->length = length;
  d->at = at;
  zx_descriptors_require(d, at <= length && length <= UINT32_MAX,
                         "invalid descriptor offset");
  if (revision == ZX_IMAGE_VERSION) {
    return !d->error;
  }
  zx_descriptors_require(d, revision == ZX_IMAGE_REV_TYPES, "invalid revision");
  uint32_t entries = zx_descriptors_word(d);
  d->begin = d->at;
  zx_descriptors_require(d, entries <= (length - d->at) / 8,
                         "invalid descriptor count");
  if (!d->error && entries) {
    d->starts = malloc((size_t)entries * sizeof *d->starts);
    zx_descriptors_require(d, d->starts != NULL, "out of memory");
  }
  for (uint32_t i = 0; i < entries && !d->error; i++) {
    size_t offset = (d->at - d->begin) / 4;
    zx_descriptors_require(d, offset <= UINT32_MAX, "descriptor offset overflow");
    uint32_t start = (uint32_t)offset;
    uint32_t tag = zx_descriptors_word(d);
    zx_descriptors_require(d, !(tag >> 16), "reserved descriptor bits");
    switch (tag) {
    case ZX_TYPE_SCALAR:
      zx_descriptors_require(d, zx_descriptors_word(d) <= ZX_TYPE_TOP,
                             "invalid descriptor kind");
      break;
    case ZX_TYPE_ARRAY:
      zx_descriptors_ref(d, "invalid descriptor element");
      break;
    case ZX_TYPE_OBJECT: {
      uint32_t name = zx_descriptors_word(d), count = zx_descriptors_word(d);
      zx_descriptors_require(d, name == UINT32_MAX || name < texts,
                             "invalid record name");
      zx_descriptors_require(d, count <= (length - d->at) / 12,
                             "invalid record fields");
      for (uint32_t k = 0; k < count && !d->error; k++) {
        zx_descriptors_require(d, zx_descriptors_word(d) < texts, "invalid field name");
        zx_descriptors_ref(d, "invalid field descriptor");
        zx_descriptors_require(d, !(zx_descriptors_word(d) & ~3u),
                               "invalid field flags");
      }
      break;
    }
    case ZX_TYPE_FUNCTION: {
      uint32_t count = zx_descriptors_word(d);
      size_t remaining = (length - d->at) / 4;
      zx_descriptors_require(d, remaining >= 2 && count <= remaining - 2,
                             "invalid parameter count");
      for (uint32_t k = 0; k <= count && !d->error; k++) {
        zx_descriptors_ref(d, "invalid function descriptor");
      }
      uint32_t flags = zx_descriptors_word(d);
      zx_descriptors_require(
          d, !(flags & ~(3u | ZX_TYPE_FN_PARAM_FLAGS | ZX_TYPE_FN_PROPERTIES)),
          "invalid function flags");
      if (flags & ZX_TYPE_FN_PARAM_FLAGS) {
        uint32_t mask = zx_descriptors_word(d);
        /* All mask bits are in range for arities of 32 or more. */
        zx_descriptors_require(d, count >= 32 || (mask >> count) == 0,
                               "invalid parameter flags");
      }
      if (flags & ZX_TYPE_FN_PROPERTIES) {
        uint32_t ref = zx_descriptors_word(d);
        zx_descriptors_require(
            d,
            zx_descriptors_has(d, ref) &&
                zx_image_word(d->data + d->begin + (size_t)ref * 4) == ZX_TYPE_OBJECT,
            "invalid function properties");
      }
      break;
    }
    case ZX_TYPE_UNION: {
      uint32_t count = zx_descriptors_word(d);
      zx_descriptors_require(d, count <= (length - d->at) / 4, "invalid union members");
      for (uint32_t k = 0; k < count && !d->error; k++) {
        zx_descriptors_ref(d, "invalid union member");
      }
      break;
    }
    case ZX_TYPE_NAMED:
      zx_descriptors_require(d, zx_descriptors_word(d) < texts, "invalid named type");
      break;
    case ZX_TYPE_ALIAS:
      zx_descriptors_require(d, zx_descriptors_word(d) < texts, "invalid alias name");
      zx_descriptors_ref(d, "invalid alias target");
      break;
    case ZX_TYPE_LITERAL: {
      uint32_t kind = zx_descriptors_word(d);
      zx_descriptors_require(d, kind >= 1 && kind <= 3, "invalid literal kind");
      zx_descriptors_require(d, zx_descriptors_word(d) < texts,
                             "invalid literal value");
      break;
    }
    default:
      zx_descriptors_require(d, 0, "invalid descriptor tag");
    }
    if (!d->error) {
      d->starts[d->count++] = start;
    }
  }
  size_t words = (d->at - d->begin) / 4;
  zx_descriptors_require(d, words <= UINT32_MAX, "descriptor size overflow");
  d->words = (uint32_t)words;
  return !d->error;
}

#endif
