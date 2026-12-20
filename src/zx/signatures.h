#ifndef ZIRAN_ZX_SIGNATURES_H
#define ZIRAN_ZX_SIGNATURES_H

/* Pure wire views for the current supported callable types. No runtime
 * allocation, parameter conversion, provider or execution metadata. */
#include "wire.h"

typedef struct {
  const unsigned char *types;
  uint32_t arity, result, convention;
} ZxWireSignature;

static inline int zx_signature_parameter(uint32_t type) {
  switch (type) {
  case ZX01_BOOL:
  case ZX01_I32:
  case ZX01_I64:
  case ZX01_F32:
  case ZX01_F64:
  case ZX01_DYN:
  case ZX01_TEXT:
  case ZX01_FN:
  case ZX01_ARRAY:
  case ZX01_OBJECT:
  case ZX01_NULL_VALUE:
    return 1;
  default:
    return 0;
  }
}

/* Offsets and parameter views borrow the original image. Check the complete
 * record before reading a type or advancing past its result and convention. */
static inline int zx_signature_read(ZxWireSignature *s, const unsigned char *data,
                                    size_t length, size_t *at, const char **error) {
  memset(s, 0, sizeof *s);
  *error = NULL;
  if (*at > length || length - *at < 12) {
    *error = "truncated signature";
    return 0;
  }
  uint32_t arity = zx_image_word(data + *at);
  *at += 4;
  if (arity > (length - *at - 8) / 4) {
    *error = "invalid signature arity";
    return 0;
  }
  s->arity = arity;
  s->types = data + *at;
  for (uint32_t i = 0; i < arity; i++) {
    if (!zx_signature_parameter(zx_image_word(data + *at))) {
      *error = "unsupported signature parameter";
      return 0;
    }
    *at += 4;
  }
  s->result = zx_image_word(data + *at);
  s->convention = zx_image_word(data + *at + 4);
  *at += 8;
  if ((s->result && !zx_signature_parameter(s->result)) || s->convention > 3 ||
      (s->convention == 3 && s->result != ZX01_DYN) ||
      ((s->convention == 1 || s->convention == 2) &&
       (arity != 1 || zx_image_word(s->types) != ZX01_DYN || s->result != ZX01_DYN))) {
    *error = "invalid function signature";
    return 0;
  }
  return 1;
}

static inline int zx_signature_packed(const ZxWireSignature *s) {
  return s->convention == 1 || s->convention == 2;
}

static inline int zx_signature_initializer(const ZxWireSignature *s,
                                           uint32_t captures) {
  return !captures && !s->arity && !s->result && !s->convention;
}

#endif
