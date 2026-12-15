#ifndef ZIRAN_COMPILER_PACKED_LEAF_H
#define ZIRAN_COMPILER_PACKED_LEAF_H
#include "../zx/packed_leaf.h"

/* Use the same proof and overflow exits as the reference executor. The
   generated expression contains no instruction dispatch or heap references. */
static int emit_packed_leaf(FILE *out, const ZxProgram *p, const ZxFunction *f,
                            uint32_t index) {
  ZxPackedLeaf leaf;
  if (!zx_analyze_pack(p, f, &leaf)) {
    return 0;
  }
  fprintf(out,
          "static ZxValue zx_numeric_%u(ZxRuntime *r, ZxValue closure, "
          "const ZxValue *args, size_t argc) {\n"
          "  if (zx_numeric_args(r, closure, args, argc, %u, UINT64_C(%" PRIu64
          "))) {\n    double pack[%u];\n    do {\n",
          index, leaf.arity, leaf.captures, ZX_PACK_ARGS + leaf.count);
  for (unsigned i = 0; i < leaf.arity; i++) {
    fprintf(out, "      pack[%u] = args[%u].number;\n", i, i);
  }
  for (unsigned i = 0; i < leaf.count; i++) {
    const ZxPackStep *s = &leaf.steps[i];
    if (s->op == ZX_PACK_CONST) {
      fprintf(out, "      pack[%u] = zx_scalar_constant(UINT64_C(0x%016" PRIx64 "));\n",
              ZX_PACK_ARGS + i, s->bits);
    } else {
      fprintf(out,
              "      if (!zx_guard_number(%u,pack[%u],pack[%u],&pack[%u])) break;\n",
              s->op, s->left, s->right, ZX_PACK_ARGS + i);
    }
  }
  fprintf(out,
          "      ZX_NATIVE_COUNT(%u);\n"
          "      return (ZxValue){%u,pack[%u],NULL};\n    } while (0);\n  }\n"
          "  return (ZxValue){0};\n}\n",
          index, leaf.type, leaf.result);
  return 1;
}
#endif
