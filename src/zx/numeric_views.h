#ifndef ZIRAN_ZX_NUMERIC_VIEWS_H
#define ZIRAN_ZX_NUMERIC_VIEWS_H

/* Wire operands for the numeric constructor builtin. Preserve the order when
 * adding formats. The portable executor reads the same kind and operation. */
enum {
  ZX_TA_BUFFER = 1,
  ZX_TA_I8,
  ZX_TA_U8,
  ZX_TA_CLAMPED,
  ZX_TA_I16,
  ZX_TA_U16,
  ZX_TA_I32,
  ZX_TA_U32,
  ZX_TA_F32,
  ZX_TA_F64,
  ZX_TA_F16,
  ZX_TA_DATA_VIEW,
  ZX_TA_BIG_I64,
  ZX_TA_BIG_U64,
  ZX_TA_SHARED_BUFFER,
  ZX_TA_COUNT
};

enum {
  ZX_TA_NEW,
  ZX_TA_OF,
  ZX_TA_FROM,
  ZX_TA_IS_VIEW,
  ZX_TA_FROM_HEX,
  ZX_TA_FROM_BASE64
};

static const char *const zx_view_names[ZX_TA_COUNT] = {0,
                                                       "ArrayBuffer",
                                                       "Int8Array",
                                                       "Uint8Array",
                                                       "Uint8ClampedArray",
                                                       "Int16Array",
                                                       "Uint16Array",
                                                       "Int32Array",
                                                       "Uint32Array",
                                                       "Float32Array",
                                                       "Float64Array",
                                                       "Float16Array",
                                                       "DataView",
                                                       "BigInt64Array",
                                                       "BigUint64Array",
                                                       "SharedArrayBuffer"};

static inline int zx_buffer_kind(int kind) {
  return kind == ZX_TA_BUFFER || kind == ZX_TA_SHARED_BUFFER;
}

/* These constructors validate their arguments before prototype lookup. */
static inline int zx_buffer_or_data_view(int kind) {
  return zx_buffer_kind(kind) || kind == ZX_TA_DATA_VIEW;
}

static inline unsigned zx_typed_bytes(int kind) {
  static const unsigned char sizes[ZX_TA_COUNT] = {0, 1, 1, 1, 1, 2, 2, 4,
                                                   4, 4, 8, 2, 0, 8, 8, 0};
  return kind > 0 && kind < ZX_TA_COUNT ? sizes[kind] : 0;
}
#endif
