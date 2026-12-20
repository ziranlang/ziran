/* Real runtime/guest/compiler regression. This small development host owns its
   guest state directly; no UI provider or synthetic generated code is used. */
#include "platform/image.h"
#include "zx/guest.h"
#include "zx/heap.h"
#include "zx/opcodes.h"
#include "compiler/codegen/native/native_emit.h"
#include <assert.h>
#include <errno.h>
#include <inttypes.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <unistd.h>

static ZxGuest *guest;
static uint32_t roots[2], leaf_id, alternate_id;
static uint64_t typed[2], ordinary[2], alternate_entries;
static unsigned portable_controls;
static uintptr_t addresses[2];
static const char *capture_dir;

/* Host implementation of the existing host-owned guest accessor. */
ZxGuest *zx_guest_state(ZxRuntime *r) {
  return r->host == guest ? guest : NULL;
}

void __real_zx_guest_compiled_hit(ZxGuest *, uint32_t, uint32_t);

void __wrap_zx_guest_compiled_hit(ZxGuest *g, uint32_t owner, uint32_t callee) {
  __real_zx_guest_compiled_hit(g, owner, callee);
  if (g == guest && callee == leaf_id) {
    assert(owner == roots[0] || owner == roots[1]);
    ++typed[owner == roots[1]];
  }
}

void __real_zx_guest_hit(ZxGuest *, uint32_t, int);

void __wrap_zx_guest_hit(ZxGuest *g, uint32_t id, int backedge) {
  __real_zx_guest_hit(g, id, backedge);
  if (g == guest && id == alternate_id && !backedge) {
    ++alternate_entries;
  }
}

uintptr_t __real_zx_guest_address(ZxGuest *, uint32_t);

uintptr_t __wrap_zx_guest_address(ZxGuest *g, uint32_t id) {
  uintptr_t result = __real_zx_guest_address(g, id);
  if (g == guest && (id == roots[0] || id == roots[1])) {
    addresses[id == roots[1]] = result;
    ++ordinary[id == roots[1]];
  }
  return result;
}

void __real_compiler_llvm_guest(FILE *, const ZxFunction *, const uint32_t *, uint32_t,
                                const CompilerNativeBinding *, uint32_t, uint32_t);

void __wrap_compiler_llvm_guest(FILE *out, const ZxFunction *functions,
                                const uint32_t *ids, uint32_t count,
                                const CompilerNativeBinding *bindings,
                                uint32_t binding_count, uint32_t context_size) {
  assert(ids[0] == roots[0] || ids[0] == roots[1]);
  unsigned has_leaf = 0;
  for (uint32_t i = 1; i < count; ++i) {
    has_leaf |= ids[i] == leaf_id;
  }
  assert(count >= 2 && has_leaf && binding_count);
  char *ir = NULL;
  size_t length = 0;
  FILE *capture = open_memstream(&ir, &length);
  assert(capture);
  __real_compiler_llvm_guest(capture, functions, ids, count, bindings, binding_count,
                             context_size);
  assert(!fclose(capture) && length);
  assert(fwrite(ir, 1, length, out) == length);
  char path[4096];
  assert(snprintf(path, sizeof path, "%s/group-%u.ll", capture_dir, ids[0]) <
         (int)sizeof path);
  FILE *file = fopen(path, "wb");
  assert(file && fwrite(ir, 1, length, file) == length && !fclose(file));
  assert(snprintf(path, sizeof path, "%s/group-%u.ids", capture_dir, ids[0]) <
         (int)sizeof path);
  file = fopen(path, "w");
  assert(file);
  for (uint32_t i = 0; i < count; ++i) {
    fprintf(file, "%u\t%u\n", i, ids[i]);
  }
  assert(!fclose(file));
  free(ir);
}

static uint32_t function_id(ZxRuntime *r, const char *name) {
  for (uint32_t i = 0; i < r->program.function_count; ++i) {
    char *actual = zx_to_utf8(r, r->program.strings[r->program.functions[i].name]);
    int same = !strcmp(actual, name);
    free(actual);
    if (same) {
      return i;
    }
  }
  assert(!"missing fixture function");
  return 0;
}

static double expected(unsigned consumer, unsigned root, double n, int replaced) {
  /* Independent C oracle; no reference to the guest's code or output. */
  if (n < 0) {
    return root ? 64 * n - 2016 : 96 * n + 4560;
  }
  double leaf = replaced ? (consumer ? 21 * n + 19 : 15 * n + 23)
                         : (consumer ? 8 * n - 3 : 6 * n - 3);
  return root ? 2 * leaf + 64 * n - 2016 + 19 : leaf + 96 * n + 4560 + 11;
}

static void call(ZxRuntime *r, ZxValue fn, unsigned consumer, unsigned root, double n,
                 int replaced) {
  ZxValue argument = zx_number(n);
  ZxValue result = zx_call(r, fn, &argument, 1);
  assert(result.type == ZX_NUMBER &&
         result.number == expected(consumer, root, n, replaced));
}

/* Inspect the actual loaded image before any compilation or mutation. An
   exported leaf must survive frontend private-helper inlining as a live call. */
static int calls_binding(const ZxRuntime *r, uint32_t id, uint32_t module,
                         uint32_t slot) {
  const ZxFunction *f = r->program.functions + id;
  for (uint32_t pc = 0; pc < f->length; ++pc) {
    const ZxInstruction *get = f->code + pc;
    if (get->op != ZX_OP_GLOBAL_GET || get->count != 3 || get->args[1] != module ||
        get->args[2] != slot) {
      continue;
    }
    for (uint32_t next = pc + 1; next < f->length; ++next) {
      const ZxInstruction *call = f->code + next;
      if (call->op == ZX_OP_CALL && call->count >= 2 && call->args[1] == get->args[0]) {
        return 1;
      }
    }
  }
  return 0;
}

/* Exercise the same published root with its entry enabled, then temporarily
   detach only that root's entry to use its verified portable body. Restoring the
   exact entry leaves the published group and mapping intact. */
static void paired_call(ZxRuntime *r, ZxValue fn, unsigned consumer, unsigned root,
                        double n, int replaced) {
  uint64_t before = ordinary[root];
  call(r, fn, consumer, root, n, replaced);
  assert(ordinary[root] == before + 1);
  uint64_t old_typed[] = {typed[0], typed[1]};
  uint64_t old_alternate = alternate_entries;
  ZxFunction *f = r->program.functions + roots[root];
  ZxNative entry = f->native;
  assert(entry == zx_guest_enter && r->interpreted);
  f->native = NULL;
  call(r, fn, consumer, root, n, replaced);
  f->native = entry;
  assert(ordinary[root] == before + 1);
  assert(typed[0] == old_typed[0] && typed[1] == old_typed[1]);
  assert(alternate_entries == old_alternate + (replaced != 0));
  ++portable_controls;
}

static void published(ZxRuntime *r, uint32_t id) {
  for (unsigned i = 0; i < 3000 && r->program.functions[id].native != zx_guest_enter;
       ++i) {
    usleep(1000);
    zx_guest_boundary(guest, r, 0);
  }
  assert(r->program.functions[id].native == zx_guest_enter);
}

static int mapped(uintptr_t address) {
  size_t page = (size_t)sysconf(_SC_PAGESIZE);
  unsigned char resident;
  assert(address);
  int result = mincore((void *)(address / page * page), page, &resident);
  assert(result == 0 || errno == ENOMEM);
  return result == 0;
}

int main(int argc, char **argv) {
  assert(argc == 5);
  unsigned consumer = (unsigned)strtoul(argv[3], NULL, 10);
  assert(consumer <= 1);
  capture_dir = argv[4];
  ZxRuntime parent = {0}, runtime = {.guest_parent = &parent, .interpreted = 1};
  ZxRuntime *r = &runtime;
  zx_load_file(r, argv[1]);
  zx_initialize(r);
  roots[0] = function_id(r, "rootA");
  roots[1] = function_id(r, "rootB");
  leaf_id = function_id(r, "leaf");
  alternate_id = function_id(r, "alternate");
  assert(roots[0] != 0 && roots[1] != 0 && leaf_id != 0);
  ZxValue held[] = {zx_closure(r, roots[0], NULL, 0), zx_closure(r, roots[1], NULL, 0),
                    zx_closure(r, alternate_id, NULL, 0), zx_void()};
  ZxRoots pinned = {r->roots, held, 4};
  r->roots = &pinned;
  ZxValue *binding = NULL;
  for (uint32_t m = 0; m < r->program.module_count; ++m) {
    ZxModule *module = r->program.modules + m;
    for (uint32_t s = 0; s < module->slots; ++s) {
      ZxValue value = module->globals[s];
      if (value.type == ZX_FUNCTION && value.heap->builtin == ZX_HEAP_CLOSURE &&
          value.heap->function == leaf_id) {
        assert(!binding);
        assert(calls_binding(r, roots[0], m, s) && calls_binding(r, roots[1], m, s));
        binding = module->globals + s;
      }
    }
  }
  assert(binding);
  held[3] = *binding;
  guest = zx_guest_open(r, argv[2]);
  assert(guest);
  r->host = guest;
  zx_guest_boundary(guest, r, 1);
  /* Warm only the root in one dispatch. Loop batching can consume backedges
     in one helper; the negative branch also keeps the dependency cold. */
  for (unsigned i = 0; i < 64; ++i) {
    call(r, held[0], consumer, 0, -1, 0);
  }
  zx_guest_boundary(guest, r, 0); /* Owner snapshots original leaf now. */
  assert(r->program.functions[roots[0]].native != zx_guest_enter);
  *binding = held[2]; /* Mutation AFTER snapshot but BEFORE publication. */
  published(r, roots[0]);
  paired_call(r, held[0], consumer, 0, 2, 1);
  assert(typed[0] == 0 && alternate_entries == 2);
  *binding = held[3];
  paired_call(r, held[0], consumer, 0, 3, 0);
  assert(typed[0] == 1);
  for (unsigned i = 0; i < 64; ++i) {
    call(r, held[1], consumer, 1, -1, 0);
  }
  zx_guest_boundary(guest, r, 0);
  published(r, roots[1]);
  paired_call(r, held[1], consumer, 1, 5, 0);
  assert(typed[1] == 1);
  /* Two nonzero ordinary roots own distinct mappings of the shared leaf. */
  assert(addresses[0] && addresses[1] && addresses[0] != addresses[1]);
  *binding = held[2]; /* A later mutation must miss both old identity guards. */
  paired_call(r, held[0], consumer, 0, 6, 1);
  paired_call(r, held[1], consumer, 1, 7, 1);
  assert(typed[0] == 1 && typed[1] == 1 && alternate_entries == 6);
  assert(portable_controls == 5 && ordinary[0] == 3 && ordinary[1] == 2);
  zx_collect(r);
  zx_guest_cancel(guest, r);
  assert(r->program.functions[roots[0]].native == NULL &&
         r->program.functions[roots[1]].native == NULL);
  assert(mapped(addresses[0]) && mapped(addresses[1]));
  call(r, held[0], consumer, 0, 8, 1);
  assert(typed[0] == 1 && typed[1] == 1 && alternate_entries == 7);
  r->roots = pinned.parent;
  zx_dispose(r);
  assert(mapped(addresses[0]) && mapped(addresses[1]));
  zx_guest_release(guest);
  guest = NULL;
  assert(!mapped(addresses[0]) && !mapped(addresses[1]));
  r->host = NULL;
  puts("two nonzero roots, shared typed leaf, five portable controls, seven "
       "replacement calls, late guards, cancellation/retirement passed");
}
