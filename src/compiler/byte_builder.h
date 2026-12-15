#ifndef ZIRAN_COMPILER_BYTE_BUILDER_H
#define ZIRAN_COMPILER_BYTE_BUILDER_H

/* A single fresh table cannot escape this region. The only accepted writes
   target a private byte buffer. Calls check the actual native function, not
   the name used to load it. A miss can therefore restart at function entry. */
static int byte_builder_candidate(const ZxFunction *f) {
  if (f->result != ZX_RESULT_LUA || f->arity || f->locals || !f->registers ||
      f->registers > 64 || f->length < 6 || f->length > 128) {
    return 0;
  }
  unsigned table = 0, store = 0, slice = 0, loop = 0;
  for (unsigned i = 0; i < f->length; ++i) {
    const ZxInstruction *op = f->code + i;
    const uint32_t *a = op->args;
    switch (op->op) {
    case ZX_OP_LUA_DEBUG_INFO:
    case ZX_OP_LUA_DEBUG_SCOPE:
    case ZX_OP_LINE:
    case ZX_OP_ARGUMENT:
    case ZX_OP_MOVE:
    case ZX_OP_UNDEFINED:
    case ZX_OP_CLEAR:
    case ZX_OP_NUMBER:
    case ZX_OP_STRING:
    case ZX_OP_CAPTURE_GET:
    case ZX_OP_LUA_INDEX:
    case ZX_OP_LUA_FOR_NUMBER:
      break;
    case ZX_OP_LUA_TABLE:
      if (table || op->count != 3 || a[1] || a[2]) {
        return 0;
      }
      table = i + 1;
      break;
    case ZX_OP_LUA_SET_INDEX:
      store = 1;
      break;
    case ZX_OP_LUA_ARITH:
      if (a[1] > ZX_LUA_MOD) {
        return 0;
      }
      break;
    case ZX_OP_BINARY:
      if (a[1] && (a[1] < 9 || a[1] > 11)) {
        return 0;
      }
      break;
    case ZX_OP_BRANCH:
      if (a[1] <= i || a[1] >= f->length - 1) {
        return 0;
      }
      break;
    case ZX_OP_JUMP:
      if (a[0] >= f->length - 1) {
        return 0;
      }
      if (a[0] <= i) {
        if (!table || a[0] < table) {
          return 0;
        }
        loop = 1;
      }
      break;
    case ZX_OP_LUA_CALL:
      if ((a[1] & ZX_LUA_RECEIVER) || (op->count != 4 && op->count != 6)) {
        return 0;
      }
      slice |= op->count == 6;
      break;
    case ZX_OP_LUA_TAILCALL:
      return table && store && slice && loop && op->count == 4 &&
             !(a[1] & ZX_LUA_RECEIVER) && i + 2 == f->length &&
             op[1].op == ZX_OP_RETURN && op[1].args[0] == a[0];
    default:
      return 0;
    }
  }
  return 0;
}

/* Emit native control flow with a bounded number of backedges. Only the
   final string is allocated. All other state is private and nonescaping. */
static int emit_byte_builder(FILE *out, const ZxFunction *f, uint32_t index,
                             const unsigned char *labels) {
  if (!byte_builder_candidate(f)) {
    return 0;
  }
  fprintf(out,
          "static ZxValue zx_bytes_%u(ZxRuntime *r, ZxValue closure, const ZxValue "
          "*args, size_t argc) {\n"
          "  ZxValue b[%u] = {{0}};\n  ZxByteBuffer buffer = {0};\n  unsigned budget = "
          "64;\n"
          "  if (r->depth >= 507 || !zx_numeric_closure(r, closure, 0)) goto miss;\n"
          "  (void)args; (void)argc;\n",
          index, f->registers);
  for (unsigned i = 0; i + 1 < f->length; ++i) {
    const ZxInstruction *op = f->code + i;
    const uint32_t *a = op->args;
    unsigned d = a[0];
    if (labels[i]) {
      fprintf(out, "B%u:;\n", i);
    }
    switch (op->op) {
    case ZX_OP_LUA_DEBUG_INFO:
    case ZX_OP_LUA_DEBUG_SCOPE:
    case ZX_OP_LINE:
      break;
    case ZX_OP_ARGUMENT:
      fprintf(out, "  b[%u] = %u < argc ? args[%u] : (ZxValue){0};\n", d, a[1], a[1]);
      break;
    case ZX_OP_UNDEFINED:
      fprintf(out, "  b[%u] = (ZxValue){0};\n", d);
      break;
    case ZX_OP_LUA_FOR_NUMBER:
      fprintf(out, "  if (b[%u].type != ZX_NUMBER) goto miss;\n", a[1]);
      /* fall through */
    case ZX_OP_MOVE:
      fprintf(out, "  b[%u] = b[%u];\n", d, a[1]);
      break;
    case ZX_OP_CLEAR:
      fprintf(out, "  memset(b+%u,0,%u*sizeof *b);\n", d, a[1]);
      break;
    case ZX_OP_NUMBER:
      fprintf(out, "  b[%u] = zx_literal_number(UINT64_C(0x%08x%08x));\n", d, a[2],
              a[1]);
      break;
    case ZX_OP_STRING:
      fprintf(out, "  b[%u] = r->program.strings[%u];\n", d, a[1]);
      break;
    case ZX_OP_CAPTURE_GET:
      fprintf(out,
              "  if (closure.heap->length <= %u || closure.heap->items[%u].type != "
              "ZX_CELL) goto miss;\n"
              "  b[%u] = closure.heap->items[%u].heap->items[0];\n",
              a[1], a[1], d, a[1]);
      break;
    case ZX_OP_LUA_TABLE:
      fprintf(out, "  b[%u] = (ZxValue){ZX_LOCAL_BYTES, .number = 0};\n", d);
      break;
    case ZX_OP_LUA_INDEX:
      fprintf(out, "  if (!zx_builder_get(&b[%u],b[%u],b[%u])) goto miss;\n", d, a[1],
              a[2]);
      break;
    case ZX_OP_LUA_SET_INDEX:
      fprintf(out, "  if (!zx_builder_store(&buffer,b[%u],b[%u],b[%u])) goto miss;\n",
              d, a[1], a[2]);
      break;
    case ZX_OP_LUA_ARITH:
    case ZX_OP_BINARY:
      fprintf(out,
              "  if (b[%u].type != ZX_NUMBER || b[%u].type != ZX_NUMBER) goto miss;\n",
              a[2], a[3]);
      if (op->op == ZX_OP_BINARY && a[1]) {
        fprintf(out,
                "  b[%u] = (ZxValue){ZX_BOOLEAN, .number = b[%u].number %s "
                "b[%u].number};\n",
                d, a[2],
                a[1] == 9    ? "<="
                : a[1] == 10 ? ">"
                             : ">=",
                a[3]);
      } else {
        fprintf(out, "  b[%u] = zx_lua_numeric(r,%u,b[%u],b[%u],0,0);\n", d, a[1], a[2],
                a[3]);
      }
      break;
    case ZX_OP_JUMP:
      if (d <= i) {
        fputs("  if (!budget--) goto miss;\n", out);
      }
      fprintf(out, "  goto B%u;\n", d);
      break;
    case ZX_OP_BRANCH:
      fprintf(out,
              "  if (b[%u].type != ZX_BOOLEAN) goto miss;\n  if (!b[%u].number) goto "
              "B%u;\n",
              d, d, a[1]);
      break;
    case ZX_OP_LUA_CALL:
      if (op->count == 6) {
        fprintf(out,
                "  if (!zx_builder_slice(r,&buffer,&b[%u],b[%u],b[%u],b[%u],b[%u])) "
                "goto miss;\n",
                d, a[2], a[3], a[4], a[5]);
      } else {
        fprintf(out,
                "  if (b[%u].type != ZX_NUMBER || "
                "!zx_builder_builtin(r,b[%u],r->lua_floor)) goto miss;\n"
                "  b[%u] = (ZxValue){ZX_NUMBER, .number = floor(b[%u].number)};\n",
                a[3], a[2], d, a[3]);
      }
      break;
    case ZX_OP_LUA_TAILCALL:
      fprintf(out, "  return zx_builder_finish(r,&buffer,b[%u],b[%u]);\n", a[2], a[3]);
      break;
    default:
      zx_error("unhandled byte builder instruction");
    }
  }
  fputs("miss:\n  return (ZxValue){0};\n}\n", out);
  return 1;
}
#endif
