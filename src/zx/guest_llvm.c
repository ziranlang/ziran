/* Linked only into the host's optional compiler library. The C ABI between
   the executor and emitted code is identical to the packaged LLVM path. */
#include "llvm_code.h"
#include <stdio.h>
#include <llvm-c/Analysis.h>
#include <llvm-c/Core.h>
#include <llvm-c/ExecutionEngine.h>
#include <llvm-c/IRReader.h>
#include <llvm-c/Transforms/PassBuilder.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

/* Allocate code and data on distinct pages. The emitter cannot request any
   code outside this reservation. LLVM relinquishes the sections to the guest
   at finalization so the worker can release the entire compiler context. */
enum { Capacity = 256 * 1024, MaxSections = 32 };

typedef struct {
  ZxGuestCode *code;
  size_t page, count, sealed;

  struct {
    char *base;
    size_t bytes;
    int exec;
  } section[MaxSections];
} Arena;

static uint8_t *section(Arena *arena, uintptr_t bytes, unsigned alignment, int exec) {
  ZxGuestCode *code = arena->code;
  size_t page = arena->page;
  if (arena->count == MaxSections || alignment > page || bytes > Capacity) {
    return NULL;
  }
  size_t size = ((bytes ? bytes : 1) + page - 1) / page * page;
  if (size > code->mapped - code->used) {
    return NULL;
  }
  char *base = (char *)code->base + code->used;
  arena->section[arena->count].base = base;
  arena->section[arena->count].bytes = size;
  arena->section[arena->count++].exec = exec;
  code->used += size;
  if (exec) {
    code->text += bytes;
  }
  return (uint8_t *)base;
}

static uint8_t *text(void *arg, uintptr_t size, unsigned align, unsigned id,
                     const char *name) {
  (void)id;
  (void)name;
  return section(arg, size, align, 1);
}

static uint8_t *data(void *arg, uintptr_t size, unsigned align, unsigned id,
                     const char *name, LLVMBool readonly) {
  (void)id;
  (void)name;
  (void)readonly;
  return section(arg, size, align, 0);
}

static LLVMBool protect(void *arg, char **error) {
  Arena *a = arg;
  for (size_t i = a->sealed; i < a->count; ++i) {
    char *base = a->section[i].base;
    size_t bytes = a->section[i].bytes;
    int exec = a->section[i].exec;
    if (mprotect(base, bytes, PROT_READ | (exec ? PROT_EXEC : 0))) {
      snprintf(a->code->error, sizeof a->code->error, "cannot seal guest code pages");
      if (error) {
        *error = strdup(a->code->error);
      }
      return 1;
    }
    if (exec) {
      __builtin___clear_cache(base, base + bytes);
    }
  }
  a->sealed = a->count;
  return 0;
}

static void finish(void *arg) {
  (void)arg;
}

__attribute__((visibility("default"))) void
zx_guest_compile(ZxGuestCode *code, const ZxGuestSymbol *symbols, const char *ir,
                 size_t length) {
  LLVMLinkInMCJIT();
  if (LLVMInitializeNativeTarget() || LLVMInitializeNativeAsmPrinter()) {
    snprintf(code->error, sizeof code->error, "LLVM target unavailable");
    return;
  }
  LLVMContextRef ctx = LLVMContextCreate();
  LLVMModuleRef module = NULL;
  LLVMExecutionEngineRef engine = NULL;
  char *message = NULL;
  LLVMMemoryBufferRef source =
      LLVMCreateMemoryBufferWithMemoryRange(ir, length, "guest", 1);
  if (LLVMParseIRInContext(ctx, source, &module, &message)) {
    goto done;
  }
  LLVMValueRef fn = LLVMGetNamedFunction(module, "fn_zx_0");
  if (!fn) {
    snprintf(code->error, sizeof code->error, "missing guest entry");
    goto done;
  }
  LLVMSetLinkage(fn, LLVMExternalLinkage);
  /* Bind only local operation addresses. In particular ARM calls must be
     independent of the distance between the mapping and the host library. */
  for (const ZxGuestSymbol *s = symbols; s->name; ++s) {
    LLVMValueRef helper = LLVMGetNamedFunction(module, s->name);
    if (helper && LLVMGetFirstUse(helper)) {
      LLVMTypeRef word = LLVMIntTypeInContext(ctx, sizeof(uintptr_t) * 8);
      LLVMValueRef bits = LLVMConstInt(word, (uintptr_t)s->address, 0);
      LLVMReplaceAllUsesWith(helper, LLVMConstIntToPtr(bits, LLVMTypeOf(helper)));
    }
  }
  if (LLVMVerifyModule(module, LLVMReturnStatusAction, &message)) {
    goto done;
  }
  LLVMDisposeMessage(message);
  message = NULL;
  Arena arena = {.code = code, .page = (size_t)sysconf(_SC_PAGESIZE)};
  void *base =
      mmap(NULL, Capacity, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
  if (base == MAP_FAILED || arena.page > 16384) {
    if (base != MAP_FAILED) {
      munmap(base, Capacity);
    }
    snprintf(code->error, sizeof code->error, "cannot allocate guest code");
    goto done;
  }
  code->base = base;
  code->mapped = Capacity;
  struct LLVMMCJITCompilerOptions options;
  LLVMInitializeMCJITCompilerOptions(&options, sizeof options);
  options.OptLevel = 2;
  options.MCJMM =
      LLVMCreateSimpleMCJITMemoryManager(&arena, text, data, protect, finish);
  if (!options.MCJMM) {
    snprintf(code->error, sizeof code->error, "cannot create LLVM memory manager");
    goto done;
  }
  LLVMModuleRef owned = module;
  module = NULL;
  if (LLVMCreateMCJITCompilerForModule(&engine, owned, &options, sizeof options,
                                       &message)) {
    goto done;
  }
  LLVMTargetMachineRef target = LLVMGetExecutionEngineTargetMachine(engine);
  LLVMPassBuilderOptionsRef passes = LLVMCreatePassBuilderOptions();
  LLVMErrorRef error = LLVMRunPasses(
      owned, "always-inline,function(mem2reg,early-cse,instcombine,simplifycfg)",
      target, passes);
  LLVMDisposePassBuilderOptions(passes);
  if (error) {
    char *reason = LLVMGetErrorMessage(error);
    snprintf(code->error, sizeof code->error, "LLVM passes: %s", reason);
    LLVMDisposeErrorMessage(reason);
    goto done;
  }
  uintptr_t address = LLVMGetFunctionAddress(engine, "fn_zx_0");
  if (!LLVMExecutionEngineGetErrMsg(engine, &message) && !*code->error &&
      arena.sealed == arena.count && code->text) {
    for (size_t i = 0; i < arena.sealed; ++i) {
      if (arena.section[i].exec &&
          address - (uintptr_t)arena.section[i].base < arena.section[i].bytes) {
        code->entry = address;
        break;
      }
    }
  }
done:
  if (message) {
    snprintf(code->error, sizeof code->error, "%s", message);
    LLVMDisposeMessage(message);
  }
  if (engine) {
    LLVMDisposeExecutionEngine(engine);
  }
  if (module) {
    LLVMDisposeModule(module);
  }
  LLVMContextDispose(ctx);
  if (code->entry && code->used < code->mapped &&
      !munmap((char *)code->base + code->used, code->mapped - code->used)) {
    code->mapped = code->used;
  }
  if (!code->entry && !*code->error) {
    snprintf(code->error, sizeof code->error, "LLVM returned no executable entry");
  }
}
