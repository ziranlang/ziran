#ifndef ZIRAN_COMPILER_BYTE_READER_H
#define ZIRAN_COMPILER_BYTE_READER_H

/* A small byte reader often has an untaken branch which refills the input or
 * reports an error. Prove a forward path to a return without such calls. Keep
 * its temporaries private until the final return or a single terminal store.
 * A failed guard can then resume at entry without repeating a side effect. */
enum {
  READER_RETURN = 1,
  READER_BYTE = 2,
  READER_SCALAR = 4,
  READER_MOD = 8,
  READER_LIMIT = 128
};

static int reader_returns(const ZxFunction *f, uint32_t pc) {
  return pc + 1 < f->length && f->code[pc + 1].op == ZX_OP_RETURN &&
         f->code[pc + 1].args[0] == f->code[pc].args[0];
}

static int reader_empty_return(const ZxFunction *f, uint32_t pc) {
  while (pc < f->length &&
         (f->code[pc].op == ZX_OP_LUA_DEBUG_SCOPE || f->code[pc].op == ZX_OP_LINE)) {
    pc++;
  }
  return pc < f->length && f->code[pc].op == ZX_OP_LUA_VALUES &&
         f->code[pc].count == 2 && reader_returns(f, pc);
}

static int emit_byte_reader(FILE *out, const ZxProgram *p, const ZxFunction *f) {
  if (f->result != ZX_RESULT_PACK || f->locals || f->arity ||
      f->length > READER_LIMIT || !f->length || !f->registers || f->registers > 48) {
    return 0;
  }
  unsigned char path[READER_LIMIT + 1] = {0};
  int library_key = 0, comparison = 0, field = 0;
  for (uint32_t i = f->length; i--;) {
    const ZxInstruction *op = f->code + i;
    const uint32_t *a = op->args;
    if (!op->count) {
      continue;
    }
    unsigned next = path[i + 1];
    switch (op->op) {
    case ZX_OP_LUA_DEBUG_INFO:
    case ZX_OP_LUA_DEBUG_SCOPE:
    case ZX_OP_LINE:
    case ZX_OP_UNDEFINED:
    case ZX_OP_MOVE:
    case ZX_OP_ARGUMENT:
    case ZX_OP_NUMBER:
    case ZX_OP_CAPTURE_GET:
    case ZX_OP_LUA_TEST:
      path[i] = next;
      break;
    case ZX_OP_LUA_INDEX:
      field |= !!next;
      path[i] = next;
      break;
    case ZX_OP_CLEAR:
      if (a[0] <= f->registers && a[1] <= f->registers - a[0]) {
        path[i] = next;
      }
      break;
    case ZX_OP_STRING: {
      if (a[1] >= p->string_count) {
        break;
      }
      const ZxHeap *s = p->strings[a[1]].heap;
      static const uint16_t byte[] = {'b', 'y', 't', 'e'}, sub[] = {'s', 'u', 'b'};
      /* Limit code size. The actual callee is always guarded at runtime. */
      library_key |= (s->length == 4 && !memcmp(s->text, byte, sizeof byte)) ||
                     (s->length == 3 && !memcmp(s->text, sub, sizeof sub));
      path[i] = next;
      break;
    }
    case ZX_OP_LUA_ARITH:
      if (a[1] <= ZX_LUA_DIV) {
        path[i] = next;
      } else if (a[1] == ZX_LUA_MOD && next) {
        path[i] = next | READER_MOD;
      }
      break;
    case ZX_OP_UNARY:
      if (a[1] == 0) {
        path[i] = next;
      }
      break;
    case ZX_OP_LUA_UNARY:
      if (a[1] == ZX_LUA_LEN || a[1] == ZX_LUA_NOT) {
        path[i] = next;
      }
      break;
    case ZX_OP_LUA_COMPARE:
      if (a[1] <= ZX_LUA_GE) {
        comparison |= !!next;
        path[i] = next;
      }
      break;
    case ZX_OP_BRANCH:
      path[i] = next | (a[1] > i && a[1] < f->length ? path[a[1]] : 0);
      break;
    case ZX_OP_JUMP:
      if (a[0] > i && a[0] < f->length) {
        path[i] = path[a[0]];
      }
      break;
    case ZX_OP_LUA_CALL:
    case ZX_OP_LUA_TAILCALL:
      /* A successful reader guard proves the final argument is a number,
         so expansion cannot change the argument count. */
      if (!(a[1] & ZX_LUA_RECEIVER) &&
          (op->op != ZX_OP_LUA_TAILCALL || reader_returns(f, i)) && next) {
        if (op->count == 4) {
          path[i] = next | READER_SCALAR;
        } else if (op->count == 5 || (op->count == 6 && reader_returns(f, i))) {
          path[i] = READER_BYTE;
        }
      }
      break;
    case ZX_OP_CAPTURE_SET:
      if (reader_empty_return(f, i + 1)) {
        path[i] = READER_RETURN;
      }
      break;
    case ZX_OP_RETURN:
      path[i] = READER_RETURN;
      break;
    default:
      break;
    }
  }
  /* A short predicate can combine local comparisons with a call to a
     cached leaf. Avoid duplicating larger functions and plain wrappers. */
  int predicate = comparison && (path[0] & READER_SCALAR) && f->registers <= 16 &&
                  f->length <= 96 && !(path[0] & READER_BYTE);
  /* Numeric leaf analysis cannot assume that a captured table is a
     number. Read its live fields on the same guarded path as a byte reader. */
  int modular = field && comparison && (path[0] & READER_MOD) &&
                !(path[0] & READER_BYTE) && f->registers <= 16;
  if (!predicate && !modular && (!library_key || !(path[0] & READER_BYTE))) {
    return 0;
  }
  /* Taking the address of one result must not force all the other
     temporaries into a stack array across a lookup. */
  fputs("  if (zx_numeric_closure(r, closure, 0)) {\n", out);
  for (unsigned j = 0; j < f->registers; ++j) {
    fprintf(out, "    ZxValue b%u = {0};\n", j);
  }
  unsigned char targets[READER_LIMIT] = {0};
  int live = 1;
  for (uint32_t i = 0; i < f->length; ++i) {
    const ZxInstruction *op = f->code + i;
    const uint32_t *a = op->args;
    if (targets[i]) {
      fprintf(out, "R%u:;\n", i);
      live = 1;
    }
    if (!live) {
      continue;
    }
    if (!path[i]) {
      fputs("    goto reader_slow;\n", out);
      live = 0;
      continue;
    }
    unsigned d = a[0];
    switch (op->op) {
    case ZX_OP_LINE:
    case ZX_OP_LUA_DEBUG_INFO:
    case ZX_OP_LUA_DEBUG_SCOPE:
      break;
    case ZX_OP_UNDEFINED:
      fprintf(out, "    b%u = (ZxValue){0};\n", d);
      break;
    case ZX_OP_MOVE:
      fprintf(out, "    b%u = b%u;\n", d, a[1]);
      break;
    case ZX_OP_CLEAR:
      for (unsigned j = 0; j < a[1]; ++j) {
        fprintf(out, "    b%u = (ZxValue){0};\n", d + j);
      }
      break;
    case ZX_OP_ARGUMENT:
      fprintf(out, "    b%u = argc > %u ? args[%u] : (ZxValue){0};\n", d, a[1], a[1]);
      break;
    case ZX_OP_NUMBER:
      fprintf(out,
              "    b%u = (ZxValue){ZX_NUMBER, .number = "
              "zx_scalar_constant(UINT64_C(0x%08x%08x))};\n",
              d, a[2], a[1]);
      break;
    case ZX_OP_STRING:
      fprintf(out, "    b%u = r->program.strings[%u];\n", d, a[1]);
      break;
    case ZX_OP_CAPTURE_GET:
      fprintf(out,
              "    if (closure.heap->length <= %u || closure.heap->items[%u].type != "
              "ZX_CELL) goto reader_slow;\n    b%u = "
              "closure.heap->items[%u].heap->items[0];\n",
              a[1], a[1], d, a[1]);
      break;
    case ZX_OP_LUA_INDEX:
      fprintf(out, "    if (!zx_builder_get(&b%u, b%u, b%u)) goto reader_slow;\n", d,
              a[1], a[2]);
      break;
    case ZX_OP_LUA_TEST:
      fprintf(out, "    b%u = zx_lua_test(b%u);\n", d, a[1]);
      break;
    case ZX_OP_UNARY:
      fprintf(out,
              "    if (b%u.type != ZX_BOOLEAN) goto reader_slow;\n"
              "    b%u = (ZxValue){ZX_BOOLEAN, .number = !b%u.number};\n",
              a[2], d, a[2]);
      break;
    case ZX_OP_LUA_UNARY:
      if (a[1] == ZX_LUA_NOT) {
        fprintf(
            out,
            "    b%u = (ZxValue){ZX_BOOLEAN, .number = !zx_lua_test(b%u).number};\n", d,
            a[2]);
        break;
      }
      fprintf(out,
              "    if (b%u.type != ZX_STRING || b%u.heap->builtin != "
              "ZX_HEAP_BYTES) goto reader_slow;\n    b%u = (ZxValue){ZX_NUMBER, "
              ".number = (double)b%u.heap->length};\n",
              a[2], a[2], d, a[2]);
      break;
    case ZX_OP_LUA_ARITH:
    case ZX_OP_LUA_COMPARE: {
      static const char *ops[] = {"+", "-", "*", "/", "==", "!=", "<", "<=", ">", ">="};
      int cmp = op->op == ZX_OP_LUA_COMPARE;
      if (!cmp && a[1] == ZX_LUA_MOD) {
        fprintf(out,
                "    if (b%u.type != ZX_NUMBER || b%u.type != ZX_NUMBER) goto "
                "reader_slow;\n    b%u = zx_lua_numeric(r, ZX_LUA_MOD, b%u, b%u, "
                "UINT32_MAX, UINT32_MAX);\n",
                a[2], a[3], d, a[2], a[3]);
        break;
      }
      fprintf(out,
              "    if (b%u.type != ZX_NUMBER || b%u.type != ZX_NUMBER) goto "
              "reader_slow;\n    b%u = (ZxValue){%s, .number = b%u.number %s "
              "b%u.number};\n",
              a[2], a[3], d, cmp ? "ZX_BOOLEAN" : "ZX_NUMBER", a[2],
              ops[a[1] + (cmp ? 4 : 0)], a[3]);
      break;
    }
    case ZX_OP_LUA_CALL:
    case ZX_OP_LUA_TAILCALL:
      if (op->count == 4) {
        fprintf(out,
                "    if (!zx_reader_scalar(r, &b%u, b%u, b%u)) goto reader_slow;\n", d,
                a[2], a[3]);
      } else if (op->count == 5) {
        fprintf(out,
                "    if (!zx_reader_byte(r, &b%u, b%u, b%u, b%u)) goto "
                "reader_slow;\n",
                d, a[2], a[3], a[4]);
      } else {
        fprintf(out,
                "    if (!zx_reader_slice(r, &b%u, b%u, b%u, b%u, b%u)) goto "
                "reader_slow;\n",
                d, a[2], a[3], a[4], a[5]);
      }
      break;
    case ZX_OP_BRANCH:
      fprintf(out,
              "    if (b%u.type != ZX_BOOLEAN) goto reader_slow;\n    if "
              "(!b%u.number) ",
              d, d);
      if (a[1] > i && a[1] < f->length && path[a[1]]) {
        targets[a[1]] = 1;
        fprintf(out, "goto R%u;\n", a[1]);
      } else {
        fputs("goto reader_slow;\n", out);
      }
      break;
    case ZX_OP_JUMP:
      targets[d] = 1;
      fprintf(out, "    goto R%u;\n", d);
      live = 0;
      break;
    case ZX_OP_CAPTURE_SET:
      fprintf(out,
              "    if (r->empty_pack.type != ZX_ARRAY || closure.heap->length <= %u || "
              "closure.heap->items[%u].type != ZX_CELL) goto reader_slow;\n    "
              "closure.heap->items[%u].heap->items[0] = b%u;\n    return "
              "r->empty_pack;\n",
              d, d, d, a[1]);
      live = 0;
      break;
    case ZX_OP_RETURN:
      fprintf(out, "    return b%u;\n", d);
      live = 0;
      break;
    default:
      zx_error("invalid byte reader instruction");
    }
  }
  fputs("  }\nreader_slow:;\n", out);
  return 1;
}
#endif
