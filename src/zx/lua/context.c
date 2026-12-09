#include "context.h"

#include <stdint.h>
#include <string.h>

/*
 * Stack switching for Lua coroutines without ucontext, which Android's libc
 * lacks. zx_context_switch saves the callee-saved registers on the current
 * stack, stores the stack pointer in *save and resumes the stack LOAD by
 * restoring the registers it holds. A new context starts with zeroed
 * registers and returns into ENTRY, which must never return.
 */

#if defined(__x86_64__)

__asm__(".text\n"
        ".globl zx_context_switch\n"
        ".type zx_context_switch, @function\n"
        "zx_context_switch:\n"
        "  pushq %rbp\n"
        "  pushq %rbx\n"
        "  pushq %r12\n"
        "  pushq %r13\n"
        "  pushq %r14\n"
        "  pushq %r15\n"
        "  movq %rsp, (%rdi)\n"
        "  movq %rsi, %rsp\n"
        "  popq %r15\n"
        "  popq %r14\n"
        "  popq %r13\n"
        "  popq %r12\n"
        "  popq %rbx\n"
        "  popq %rbp\n"
        "  ret\n"
        ".size zx_context_switch, .-zx_context_switch\n");

void *zx_context_make(void *stack, size_t size, void (*entry)(void)) {
  uintptr_t top = ((uintptr_t)stack + size) & ~(uintptr_t)15;
  uint64_t *sp = (uint64_t *)top;
  *--sp = 0;
  *--sp = (uint64_t)(uintptr_t)entry;
  for (int i = 0; i < 6; i++) {
    *--sp = 0;
  }
  return sp;
}

#elif defined(__aarch64__)

__asm__(".text\n"
        ".globl zx_context_switch\n"
        ".type zx_context_switch, %function\n"
        "zx_context_switch:\n"
        "  sub sp, sp, #176\n"
        "  stp x19, x20, [sp, #0]\n"
        "  stp x21, x22, [sp, #16]\n"
        "  stp x23, x24, [sp, #32]\n"
        "  stp x25, x26, [sp, #48]\n"
        "  stp x27, x28, [sp, #64]\n"
        "  stp x29, x30, [sp, #80]\n"
        "  stp d8, d9, [sp, #96]\n"
        "  stp d10, d11, [sp, #112]\n"
        "  stp d12, d13, [sp, #128]\n"
        "  stp d14, d15, [sp, #144]\n"
        "  mov x2, sp\n"
        "  str x2, [x0]\n"
        "  mov sp, x1\n"
        "  ldp x19, x20, [sp, #0]\n"
        "  ldp x21, x22, [sp, #16]\n"
        "  ldp x23, x24, [sp, #32]\n"
        "  ldp x25, x26, [sp, #48]\n"
        "  ldp x27, x28, [sp, #64]\n"
        "  ldp x29, x30, [sp, #80]\n"
        "  ldp d8, d9, [sp, #96]\n"
        "  ldp d10, d11, [sp, #112]\n"
        "  ldp d12, d13, [sp, #128]\n"
        "  ldp d14, d15, [sp, #144]\n"
        "  add sp, sp, #176\n"
        "  ret\n"
        ".size zx_context_switch, .-zx_context_switch\n");

void *zx_context_make(void *stack, size_t size, void (*entry)(void)) {
  uintptr_t top = ((uintptr_t)stack + size) & ~(uintptr_t)15;
  uint64_t *sp = (uint64_t *)(top - 176);
  memset(sp, 0, 176);
  sp[11] = (uint64_t)(uintptr_t)entry;
  return sp;
}

#elif defined(__arm__)

__asm__(".text\n"
        ".syntax unified\n"
        ".arm\n"
        ".globl zx_context_switch\n"
        ".type zx_context_switch, %function\n"
        "zx_context_switch:\n"
        "  push {r4-r12, lr}\n"
        "  vpush {d8-d15}\n"
        "  str sp, [r0]\n"
        "  mov sp, r1\n"
        "  vpop {d8-d15}\n"
        "  pop {r4-r12, lr}\n"
        "  bx lr\n"
        ".size zx_context_switch, .-zx_context_switch\n");

void *zx_context_make(void *stack, size_t size, void (*entry)(void)) {
  uintptr_t top = ((uintptr_t)stack + size) & ~(uintptr_t)7;
  uint32_t *sp = (uint32_t *)(top - 104);
  memset(sp, 0, 104);
  sp[25] = (uint32_t)(uintptr_t)entry;
  return sp;
}

#else
#error "Lua coroutines need a context switch for this architecture"
#endif
