#ifndef ZIRAN_COMPILER_PACKED_LEAF_H
#define ZIRAN_COMPILER_PACKED_LEAF_H
#include "../zx/packed_leaf.h"

/* Use the same proof and overflow exits as the reference executor. The
   generated expression contains no instruction dispatch or heap references. */
static void emit_packed_leaf(FILE *out, const ZxProgram *p, const ZxFunction *f) {
  ZxPackedLeaf leaf;
  if (!zx_analyze_pack(p, f, &leaf)) {
    return;
  }
  fprintf(out,
          "  if (zx_numeric_pack(r, closure, args, argc, %u, UINT64_C(%" PRIu64
          "))) {\n    double pack[%u];\n    do {\n",
          leaf.arity, leaf.captures, ZX_PACK_ARGS + leaf.count);
  for (unsigned i = 0; i < leaf.arity; i++) {
    fprintf(out, "      pack[%u] = args[0].heap->items[%u].number;\n", i, i);
  }
  for (unsigned i = 0; i < leaf.count; i++) {
    const ZxPackStep *s = &leaf.steps[i];
    if (s->op == ZX_PACK_CONST) {
      fprintf(out,
              "      pack[%u] = zx_scalar_constant(UINT64_C(0x%016" PRIx64
              "));\n",
              ZX_PACK_ARGS + i, s->bits);
    } else {
      fprintf(out,
              "      if (!zx_guard_number(%u,pack[%u],pack[%u],&pack[%u])) break;\n",
              s->op, s->left, s->right, ZX_PACK_ARGS + i);
    }
  }
  fprintf(out, "      return (ZxValue){%u,pack[%u],NULL};\n    } while (0);\n  }\n",
          leaf.type, leaf.result);
}
#endif
