#ifndef ZIRAN_OPS01_H
#define ZIRAN_OPS01_H

#include "opcodes.h"
#include "wire.h"
#include "capabilities.h"
#include "intrinsics01.h"
#include <stdint.h>
#include <string.h>

/* Compiler IR functions tag a typed parameter or result as 0x80 | type,
   including a typed void result. Higher tags keep their dynamic meanings. */
#define ZX01_TYPED_TAG 0x80u

/* Preserve the existing execution IDs while sharing their wire declarations. */
#define ZX01_COMPAT_ASSERT(name, id, count, roles)                                     \
  typedef char zx01_compat_id_##name[(ZX_OP_##name == id) ? 1 : -1];
ZX01_COMPATIBILITY(ZX01_COMPAT_ASSERT)
#undef ZX01_COMPAT_ASSERT

static inline int zx01_typed_tag(unsigned tag) {
  return tag >= ZX01_TYPED_TAG && tag < ZX01_TYPED_TAG + 32;
}

/* Exact successful result tags of closed semantic operations. Coercion and
 * allocation still execute; this proof only removes a later tag check. */
static inline uint32_t zx01_intrinsic_type(uint32_t op, uint32_t selector) {
  return zx_wire_intrinsic_type(op, selector);
}

static const uint32_t zx01_bindings[] = {ZX_OP_NATIVE, ZX_OP_SERVICE,
                                         ZX_OP_VALUE_SERVICE};

static inline int zx01_interface(uint32_t op) {
  for (int i = 0; i < 3; ++i) {
    if (op == zx01_bindings[i]) {
      return i;
    }
  }
  return -1;
}

/* Operand roles after removal of the destination. The final '*' repeats
 * the previous group. v is a value, s text, n optional text, i immediate. */
static inline const char *zx01_roles(uint32_t op) {
  ZxWireIntrinsic schema;
  return zx_wire_intrinsic(op, &schema) ? schema.roles : NULL;
}

static inline int zx01_setter(uint32_t op) {
  return op == ZX_OP_SET;
}

static inline char zx01_role(uint32_t op, const char *roles, uint32_t index) {
  return zx_wire_intrinsic_role((ZxWireIntrinsic){.id = op, .roles = roles}, index);
}
#endif
