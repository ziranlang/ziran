#include "context.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#include <windows.h>
#elif !defined(__EMSCRIPTEN__)
#include <sys/mman.h>
#endif

/*
 * Stack switching for Lua coroutines without ucontext, which Android's libc
 * lacks. zx_context_switch saves the callee-saved registers on the current
 * stack, stores the stack pointer in *save and resumes the stack LOAD by
 * restoring the registers it holds. A new context starts with zeroed
 * registers and returns into ENTRY, which must never return.
 */

#if defined(_WIN32)

typedef struct {
  void *fiber;
  void (*entry)(void);
} WindowsContext;

static _Thread_local WindowsContext thread_context;
static _Thread_local WindowsContext *active_context;

static void CALLBACK windows_entry(void *data) {
  WindowsContext *context = data;
  context->entry();
  abort();
}

void zx_context_create(ZxContext *context, size_t size, size_t guard,
                       void (*entry)(void)) {
  (void)guard;
  WindowsContext *created = malloc(sizeof *created);
  if (!created) {
    zx_error("cannot allocate a coroutine continuation");
  }
  created->entry = entry;
  created->fiber =
      CreateFiberEx(0, size, FIBER_FLAG_FLOAT_SWITCH, windows_entry, created);
  if (!created->fiber) {
    free(created);
    zx_error("cannot allocate a coroutine fiber");
  }
  context->saved = created;
}

void zx_context_switch(void **save, void *load) {
  if (!active_context) {
    thread_context.fiber = IsThreadAFiber()
                               ? GetCurrentFiber()
                               : ConvertThreadToFiberEx(NULL, FIBER_FLAG_FLOAT_SWITCH);
    if (!thread_context.fiber) {
      zx_error("cannot initialize the thread's coroutine context");
    }
    active_context = &thread_context;
  }
  *save = active_context;
  active_context = load;
  SwitchToFiber(active_context->fiber);
}

void zx_context_dispose(ZxContext *context, size_t size) {
  (void)size;
  WindowsContext *owned = context->saved;
  if (owned) {
    DeleteFiber(owned->fiber);
    free(owned);
  }
}

#elif defined(__EMSCRIPTEN__)
#include <emscripten/fiber.h>

/* Each fiber preserves both its C stack and its Wasm call frames. The caller
   context belongs to the resume site, just like the saved native stack pointer. */
typedef struct {
  emscripten_fiber_t fiber;
  void (*entry)(void);
  unsigned char *frames;
} WebContext;

enum { WEB_FRAME_STACK = 2 << 20 };

static WebContext *web_context(void) {
  WebContext *context = calloc(1, sizeof *context);
  if (context) {
    context->frames = malloc(WEB_FRAME_STACK);
  }
  if (!context || !context->frames) {
    free(context);
    zx_error("cannot allocate a coroutine continuation");
  }
  return context;
}

static void web_entry(void *data) {
  WebContext *context = data;
  context->entry();
  abort();
}

static void *context_make(void *stack, size_t size, void (*entry)(void)) {
  WebContext *context = web_context();
  context->entry = entry;
  emscripten_fiber_init(&context->fiber, web_entry, context, stack, size,
                        context->frames, WEB_FRAME_STACK);
  return context;
}

void zx_context_switch(void **save, void *load) {
  if (!*save) {
    WebContext *caller = web_context();
    emscripten_fiber_init_from_current_context(&caller->fiber, caller->frames,
                                               WEB_FRAME_STACK);
    *save = caller;
  }
  WebContext *old = *save, *next = load;
  emscripten_fiber_swap(&old->fiber, &next->fiber);
}

void zx_context_dispose_caller(void *data) {
  WebContext *context = data;
  if (context) {
    free(context->frames);
    free(context);
  }
}

#elif defined(__i386__)

__asm__(".text\n"
        ".globl zx_context_switch\n"
        ".type zx_context_switch, @function\n"
        "zx_context_switch:\n"
        "  movl 4(%esp), %eax\n"
        "  movl 8(%esp), %edx\n"
        "  pushl %ebp\n"
        "  pushl %ebx\n"
        "  pushl %esi\n"
        "  pushl %edi\n"
        "  movl %esp, (%eax)\n"
        "  movl %edx, %esp\n"
        "  popl %edi\n"
        "  popl %esi\n"
        "  popl %ebx\n"
        "  popl %ebp\n"
        "  ret\n"
        ".size zx_context_switch, .-zx_context_switch\n");

static void *context_make(void *stack, size_t size, void (*entry)(void)) {
  uintptr_t top = ((uintptr_t)stack + size) & ~(uintptr_t)15;
  /* Four saved registers, entry point and a dummy return address. */
  uintptr_t *sp = (uintptr_t *)top - 6;
  memset(sp, 0, 6 * sizeof *sp);
  sp[4] = (uintptr_t)entry;
  return sp;
}

#elif defined(__x86_64__)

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
#ifdef __ILP32__
        "  movl %esp, (%edi)\n"
        "  movl %esi, %esp\n"
#else
        "  movq %rsp, (%rdi)\n"
        "  movq %rsi, %rsp\n"
#endif
        "  popq %r15\n"
        "  popq %r14\n"
        "  popq %r13\n"
        "  popq %r12\n"
        "  popq %rbx\n"
        "  popq %rbp\n"
        "  ret\n"
        ".size zx_context_switch, .-zx_context_switch\n");

static void *context_make(void *stack, size_t size, void (*entry)(void)) {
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

static void *context_make(void *stack, size_t size, void (*entry)(void)) {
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

static void *context_make(void *stack, size_t size, void (*entry)(void)) {
  uintptr_t top = ((uintptr_t)stack + size) & ~(uintptr_t)7;
  uint32_t *sp = (uint32_t *)(top - 104);
  memset(sp, 0, 104);
  sp[25] = (uint32_t)(uintptr_t)entry;
  return sp;
}

#else
#error "Lua coroutines need a context switch for this architecture"
#endif

#ifndef __EMSCRIPTEN__
void zx_context_dispose_caller(void *context) {
  (void)context;
}
#endif

#ifndef _WIN32
void zx_context_create(ZxContext *context, size_t size, size_t guard,
                       void (*entry)(void)) {
#ifdef __EMSCRIPTEN__
  (void)guard;
  void *stack = malloc(size);
  if (!stack) {
    zx_error("cannot allocate a coroutine stack");
  }
#else
  void *stack = mmap(NULL, size, PROT_READ | PROT_WRITE,
                     MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
  if (stack == MAP_FAILED) {
    zx_error("cannot allocate a coroutine stack");
  }
  if (mprotect(stack, guard, PROT_NONE)) {
    munmap(stack, size);
    zx_error("cannot guard a coroutine stack");
  }
#endif
  context->stack = stack;
  context->saved = context_make(stack, size, entry);
}

void zx_context_dispose(ZxContext *context, size_t size) {
  if (context->stack) {
#ifdef __EMSCRIPTEN__
    (void)size;
    zx_context_dispose_caller(context->saved);
    free(context->stack);
#else
    munmap(context->stack, size);
#endif
  }
}
#endif
