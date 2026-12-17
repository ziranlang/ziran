/* Include the proposed implementation to inspect immutable snapshots directly.
   These are snapshot/lifetime unit checks, not generated-code coverage. */
#include <assert.h>
#include <sys/mman.h>
#include <unistd.h>
static unsigned unmapped;

static int observed_unmap(void *p, size_t n) {
  ++unmapped;
  return munmap(p, n);
}

#define munmap observed_unmap
#include "zx/guest.c"
#undef munmap

const uint32_t zx_ir_context_size = 256;

static void fixture(ZxRuntime *r, ZxFunction *functions, ZxInstruction ops[6][8],
                    uint32_t words[6][8][3], unsigned char params[6]) {
  r->program.function_count = 6;
  r->program.functions = functions;
  for (uint32_t i = 0; i < 6; ++i) {
    params[i] = ZX_NUMBER;
    functions[i] = (ZxFunction){.arity = 1,
                                .registers = 4,
                                .length = 8,
                                .parameters = params + i,
                                .code = ops[i]};
    for (uint32_t j = 0; j < 8; ++j) {
      words[i][j][0] = 0;
      words[i][j][1] = (i + 1) % 6;
      ops[i][j] = (ZxInstruction){ZX_OP_CLOSURE, 2, words[i][j]};
    }
  }
}

static void snapshots(void) {
  ZxRuntime r = {0};
  ZxGuest admission = {.count = 6};
  ZxFunction functions[6];
  ZxInstruction ops[6][8];
  uint32_t words[6][8][3] = {0};
  unsigned char params[6];
  fixture(&r, functions, ops, words, params);
  /* Two roots/consumers reach the same dependency via live globals. */
  ZxHeap closure = {.builtin = ZX_HEAP_CLOSURE, .function = 3};
  ZxValue globals[] = {{.type = ZX_FUNCTION, .heap = &closure}};
  ZxModule module = {.slots = 1, .globals = globals};
  r.program.modules = &module;
  r.program.module_count = 1;
  for (unsigned root = 0; root < 2; ++root) {
    words[root][0][1] = words[root][0][2] = 0;
    ops[root][0] = (ZxInstruction){ZX_OP_GLOBAL_GET, 3, words[root][0]};
  }
  /* Runtime growth cannot expand the guest's original admission range. Both
     GLOBAL_GET and CLOSURE see valid eligible body 3, outside this guest's set. */
  ZxGuest limited = {.count = 3};
  Job *limited_job = calloc(1, sizeof *limited_job);
  assert(snapshot(limited_job, &limited, &r, 0));
  assert(limited_job->count == 3 && limited_job->binding_count == 0);
  assert(limited.admitted_count == 3);
  for (unsigned i = 0; i < limited_job->count; ++i) {
    assert(limited_job->ids[i] < limited.count);
  }
  free(limited_job);
  limited_job = calloc(1, sizeof *limited_job);
  assert(!snapshot(limited_job, &limited, &r, 3));
  assert(!limited_job->count && limited.admitted_count == 3);
  free(limited_job);
  /* The actual open-time 65,536 cap also excludes an otherwise eligible body. */
  ZxFunction *expanded_functions = calloc(65537, sizeof *expanded_functions);
  assert(expanded_functions);
  expanded_functions[65536] = functions[3];
  ZxRuntime expanded = {
      .program = {.function_count = 65537, .functions = expanded_functions}};
  char digest[65] = {0};
  ZxGuest *capped = zx_guest_open(&expanded, digest);
  assert(capped && capped->count == 65536);
  limited_job = calloc(1, sizeof *limited_job);
  assert(snapshot_body(limited_job, capped, &expanded, 65536) == UINT32_MAX);
  assert(!limited_job->count && !capped->admitted_count);
  free(limited_job);
  zx_guest_release(capped);
  free(expanded_functions);
  Job *a = calloc(1, sizeof *a), *b = calloc(1, sizeof *b);
  assert(snapshot(a, &admission, &r, 0) && snapshot(b, &admission, &r, 1));
  assert(a->ids[0] == 0 && b->ids[0] == 1);
  assert(a->context_size == 256 && a->count == 4 && b->count <= 4);
  assert(admission.admitted_count == 4);
  assert(a->binding_count == 1 && b->binding_count == 1);
  assert(a->ids[a->bindings[0].function] == 3);
  assert(b->ids[b->bindings[0].function] == 3);
  Job *rejected = calloc(1, sizeof *rejected);
  assert(!snapshot(rejected, &admission, &r, 5));
  assert(admission.admitted_count == 4);
  free(rejected);
  zx_guest_cancel(&admission, &r);
  assert(admission.admitted_count == 4 && !admission_room(&admission, 5));
  assert(a->instructions <= MaxInstructions && a->words_used <= MaxWords);
  for (unsigned i = 0; i < a->count; ++i) {
    assert(a->functions[i].code >= a->ops &&
           a->functions[i].code < a->ops + MaxInstructions);
    assert(a->functions[i].parameters >= a->parameters &&
           a->functions[i].parameters < a->parameters + MaxParameters);
    assert(a->functions[i].native == NULL && a->functions[i].numeric == NULL);
    for (unsigned pc = 0; pc < a->functions[i].length; ++pc) {
      const ZxInstruction *op = a->functions[i].code + pc;
      assert(op->args >= a->words && op->args < a->words + MaxWords);
    }
  }
  /* Mutation changes live runtime identity only; no borrowed closure pointer. */
  closure.function = 5;
  params[0] = ZX_STRING;
  words[0][0][1] = 99;
  assert(a->ids[a->bindings[0].function] == 3);
  assert(a->functions[0].parameters[0] == ZX_NUMBER);
  assert(a->functions[0].code[0].args[1] == 0);
  free(a);
  free(b);

  admission = (ZxGuest){.count = 6};
  fixture(&r, functions, ops, words, params);
  /* Root keeps existing eligibility, even with a nonnumeric signature. */
  params[0] = ZX_STRING;
  functions[1].captures = 1;
  a = calloc(1, sizeof *a);
  assert(snapshot(a, &admission, &r, 0) && a->count == 1);
  free(a);

  /* Aggregate parameters cannot expand beyond the old single-body budget. */
  unsigned char many[MaxParameters];
  memset(many, ZX_NUMBER, sizeof many);
  functions[0].arity = MaxParameters;
  functions[0].parameters = many;
  functions[1].captures = 0;
  a = calloc(1, sizeof *a);
  assert(snapshot(a, &admission, &r, 0) && a->count == 1);
  assert(a->parameters_used == MaxParameters);
  free(a);

  /* A full root instruction budget leaves optional targets unadmitted. */
  ZxInstruction full[MaxInstructions];
  for (unsigned i = 0; i < MaxInstructions; ++i) {
    full[i] = ops[0][1];
  }
  functions[0].arity = 1;
  functions[0].length = MaxInstructions;
  functions[0].code = full;
  a = calloc(1, sizeof *a);
  assert(snapshot(a, &admission, &r, 0) && a->count == 1);
  assert(a->instructions == MaxInstructions);
  free(a);

  /* Full aggregate operand budget also omits otherwise eligible dependencies. */
  uint32_t packed[MaxWords] = {0, 1};
  ZxInstruction wide[8] = {{ZX_OP_CLOSURE, MaxWords, packed}};
  functions[0].code = wide;
  functions[0].length = 8;
  a = calloc(1, sizeof *a);
  assert(snapshot(a, &admission, &r, 0) && a->count == 1 && a->words_used == MaxWords);
  free(a);

  /* A short numeric leaf is optional, but cannot be a hot root itself. */
  admission = (ZxGuest){.count = 6};
  fixture(&r, functions, ops, words, params);
  uint32_t result_register = 0;
  ZxInstruction short_return = {ZX_OP_RETURN, 1, &result_register};
  functions[1].length = 1;
  functions[1].code = &short_return;
  assert(!eligible(functions + 1) && dependency_eligible(functions + 1));
  a = calloc(1, sizeof *a);
  assert(!snapshot(a, &admission, &r, 1));
  assert(!a->count && !admission.admitted_count);
  free(a);
  a = calloc(1, sizeof *a);
  assert(snapshot(a, &admission, &r, 0));
  assert(a->count == 2 && a->ids[1] == 1 && a->functions[1].length == 1);
  assert(a->instructions == 9 && admission.admitted_count == 2);
  free(a);

  /* Cyclic dependencies deduplicate by original runtime ID. */
  admission = (ZxGuest){.count = 6};
  fixture(&r, functions, ops, words, params);
  for (unsigned i = 0; i < 8; ++i) {
    words[1][i][1] = 0;
  }
  a = calloc(1, sizeof *a);
  assert(snapshot(a, &admission, &r, 0) && a->count == 2 && a->ids[1] == 1);
  free(a);
}

static void lifetime(void) {
  size_t page = (size_t)sysconf(_SC_PAGESIZE);
  ZxFunction functions[4] = {0};
  ZxRuntime r = {.program = {.functions = functions, .function_count = 4}};
  ZxGuest *g = calloc(1, sizeof *g);
  assert(g);
  g->published = 1;
  g->live[0].id = 0;
  g->live[0].count = 2;
  g->live[0].ids[0] = 0;
  g->live[0].ids[1] = 3;
  g->live[0].base =
      mmap(NULL, page, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
  assert(g->live[0].base != MAP_FAILED);
  g->live[0].mapped = page;
  g->live[0].entry = (uintptr_t)g->live[0].base;
  assert(zx_guest_address(g, 0) == g->live[0].entry);
  zx_guest_compiled_hit(g, 0, 3);
  assert(g->compiled == 2 && g->live[0].entries == 1 && g->live[0].typed[1] == 1);
  Job *pending = calloc(1, sizeof *pending);
  assert(pending);
  pending->refs = 2; /* Owner and in-flight worker, as in schedule(). */
  g->pending = pending;
  zx_guest_cancel(g, &r);
  assert(g->pending == NULL && pending->cancelled && pending->refs == 1);
  assert(unmapped == 0); /* Active group remains mapped across cancellation. */
  zx_guest_compiled_hit(g, 0, 3);
  assert(g->compiled == 3);
  drop(pending); /* Worker completes; no published mapping belongs to it. */
  assert(unmapped == 0);
  zx_guest_release(g);
  assert(unmapped == 1); /* One group, one unmap, including shared dependency. */

  /* Shared dependency ID across roots must attribute to the actual mapping. */
  g = calloc(1, sizeof *g);
  assert(g);
  g->published = 2;
  for (unsigned i = 0; i < 2; ++i) {
    g->live[i].id = i;
    g->live[i].count = 2;
    g->live[i].ids[0] = i;
    g->live[i].ids[1] = 3;
    g->live[i].mapped = page;
    g->live[i].base =
        mmap(NULL, page, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    assert(g->live[i].base != MAP_FAILED);
  }
  zx_guest_compiled_hit(g, 1, 3);
  assert(g->compiled == 1 && g->live[0].typed[1] == 0 && g->live[1].typed[1] == 1);
  zx_guest_compiled_hit(g, 0, 3);
  assert(g->compiled == 2 && g->live[0].typed[1] == 1 && g->live[1].typed[1] == 1);
  zx_guest_cancel(g, &r);
  assert(unmapped == 1);
  zx_guest_release(g);
  assert(unmapped == 3);
}

int main(void) {
  snapshots();
  lifetime();
  puts("guest snapshot/lifetime units passed");
}
