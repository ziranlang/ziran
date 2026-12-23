/* What the runner hands to the native code emitter when it compiles a guest's
 * busiest functions while they run. The emitter turns ZX into machine code and
 * holds no rules of any source language. */
#ifndef ZIRAN_ZX_NATIVE_GUEST_H
#define ZIRAN_ZX_NATIVE_GUEST_H
#include "runtime.h"
#include <stdint.h>
#include <stdio.h>

/* A bounded, owned guest snapshot. Function ordinals are local to this group;
 * runtime_ids and instruction operands retain the verified program identities.
 */
typedef struct {
  uint32_t module, slot, function;
} CompilerNativeBinding;

void compiler_llvm_guest(FILE *, const ZxFunction *, const uint32_t *runtime_ids,
                         uint32_t count, const CompilerNativeBinding *,
                         uint32_t binding_count, uint32_t context_size);
#endif
