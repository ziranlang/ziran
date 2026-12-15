#ifndef ZIRAN_COMPILER_PACKED_LEAF_H
#define ZIRAN_COMPILER_PACKED_LEAF_H
#include "../zx/packed_leaf.h"

/* Emit the proven region as arithmetic over unboxed arguments. The only calls
   inside it are back to this same region. A failed guard unwinds to the entry
   before any ordinary binding, callback, or exception can take place. */
static int emit_packed_leaf(FILE *out, const ZxProgram *p, const ZxFunction *f,
                            uint32_t index) {
  ZxPackedLeaf leaf;
  if (!zx_analyze_pack(p, f, &leaf)) {
    return 0;
  }
  fprintf(out, "static inline int zx_arithmetic_%u(double *result", index);
  unsigned first = leaf.receiver != 0;
  if (first) {
    fputs(", ZxValue **slots", out);
  }
  if (leaf.recursive) {
    fputs(", unsigned depth", out);
  }
  for (unsigned i = first; i < leaf.arity; i++) {
    fprintf(out, ", double a%u", i);
  }
  fprintf(out, ") {\n  double pack[%u];\n", ZX_PACK_INPUTS + leaf.count);
  if (leaf.recursive) {
    fputs("  if (!depth) return 0;\n", out);
  }
  for (unsigned i = first; i < leaf.arity; i++) {
    fprintf(out, "  pack[%u] = a%u;\n", i, i);
  }
  for (unsigned i = 0; i < leaf.fields; ++i) {
    fprintf(out, "  pack[%u] = slots[%u]->number;\n", ZX_PACK_ARGS + i, i);
  }
  for (unsigned i = 0; i < leaf.count; i++) {
    const ZxPackStep *s = &leaf.steps[i];
    unsigned dst = ZX_PACK_INPUTS + i;
    if (s->op == ZX_PACK_CONST) {
      fprintf(out, "  pack[%u] = zx_scalar_constant(UINT64_C(0x%016" PRIx64 "));\n",
              dst, s->bits);
    } else if (s->op == ZX_PACK_IF) {
      fprintf(out, "  if (pack[%u]) {\n", s->left);
    } else if (s->op == ZX_PACK_RETURN) {
      fprintf(out, "    *result = pack[%u]; return 1;\n  }\n", s->left);
    } else if (s->op == ZX_PACK_SELF) {
      fprintf(out, "  if (!zx_arithmetic_%u(&pack[%u], depth - 1", index, dst);
      for (unsigned k = 0; k < leaf.arity; k++) {
        fprintf(out, ", pack[%u]", (unsigned)(s->bits >> (8 * k)) & 255);
      }
      fputs(")) return 0;\n", out);
    } else {
      fprintf(out,
              "  if (!zx_guard_number(%u,pack[%u],pack[%u],&pack[%u])) return 0;\n",
              s->op, s->left, s->right, dst);
    }
  }
  for (unsigned i = 0; i < leaf.fields; ++i) {
    if (leaf.writes[i]) {
      fprintf(out, "  slots[%u]->number = pack[%u];\n", i, leaf.writes[i] - 1);
    }
  }
  if (leaf.type == ZX_NULL) {
    fputs("  pack[0] = 0;\n", out);
  }
  fprintf(out,
          "  *result = pack[%u]; return 1;\n}\n"
          "static ZxValue zx_numeric_%u(ZxRuntime *r, ZxValue closure, "
          "const ZxValue *args, size_t argc) {\n"
          "  double result;\n",
          leaf.result, index);
  if (first) {
    fprintf(out, "  ZxValue *slots[%u];\n", leaf.fields);
  }
  fprintf(out,
          "  if (zx_numeric_args(r, closure, args, argc, %u, UINT64_C(%" PRIu64 "))",
          leaf.arity - first, leaf.captures);
  if (first) {
    fprintf(out, " &&\n      zx_bound_numbers(r,closure,%u,%u,(const unsigned[]){",
            leaf.receiver - 1, leaf.prepend);
    for (unsigned i = 0; i < leaf.fields; ++i) {
      fprintf(out, "%u,", leaf.keys[i]);
    }
    fprintf(out, "},%u,slots)", leaf.fields);
  }
  if (leaf.recursive) {
    fprintf(
        out,
        " && zx_numeric_binding(r, %u, %u, closure.heap->function, UINT64_C(%" PRIu64
        "))",
        leaf.module, leaf.slot, leaf.captures);
  }
  fprintf(out, " &&\n      zx_arithmetic_%u(&result", index);
  if (leaf.recursive) {
    fprintf(out, ", 512 - r->depth < %u ? 512 - r->depth : %u", ZX_PACK_DEPTH,
            ZX_PACK_DEPTH);
  }
  if (first) {
    fputs(", slots", out);
  }
  for (unsigned i = first; i < leaf.arity; i++) {
    fprintf(out, ", args[%u].number", i - first);
  }
  fprintf(out,
          ")) {\n    ZX_NATIVE_COUNT(%u);\n"
          "    return (ZxValue){%u, .number = %s};\n  }\n"
          "  return (ZxValue){0};\n}\n",
          index, leaf.type, leaf.type == ZX_NULL ? "0" : "result");
  /* Only the wrapper may elide a fresh rest vector. A raw call might
     expose the original array and must perform the prepend. */
  return !leaf.receiver;
}
#endif
