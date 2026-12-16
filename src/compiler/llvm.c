/* Emit target-independent LLVM IR from the verified, reopened ZX graph.
 * Each body has its own CFG. Keep target ABI details in zx/compiled.c. */
#include "native_emit.h"
#include "../zx/opcodes.h"
#include "../zx/lua_ops.h"
#include "../zx/sha256.h"
#include <inttypes.h>
#include <stdlib.h>
#include <string.h>

static const char *const names[] = {
#define ZX_INSTRUCTION(name, id, count, ...) [id] = #name,
#include "../zx/instructions.def"
#undef ZX_INSTRUCTION
};

static void bytes(FILE *out, const char *name, const unsigned char *data, size_t n) {
  const char hex[] = "0123456789ABCDEF";
  fprintf(out, "@%s = hidden constant [%zu x i8] c\"", name, n);
  for (size_t i = 0; i < n;) {
    char buffer[3072];
    size_t used = 0;
    while (i < n && used < sizeof buffer) {
      unsigned x = data[i++];
      buffer[used++] = '\\';
      buffer[used++] = hex[x >> 4];
      buffer[used++] = hex[x & 15];
    }
    fwrite(buffer, 1, used, out);
  }
  fputs("\"\n", out);
}

static void address(FILE *out, uint32_t pc, const char *name, uint32_t reg) {
  fprintf(out, "  %%%s%u = getelementptr %%Value, ptr %%regs, i32 %u\n", name, pc, reg);
}

static void operation(FILE *out, const ZxInstruction *op, uint32_t id,
                      uint32_t offset) {
  fprintf(out,
          "  call void @zx_op_%s(ptr %%ctx, ptr getelementptr (i32, ptr @args%u, i32 "
          "%u), i32 %u)\n",
          names[op->op], id, offset, op->count);
}

/* Use the same truncation interval as zx_to_uint32. Ordered comparisons
 * keep NaN, infinities and out-of-range doubles out of fptosi. */
static void word_binary(FILE *out, uint32_t k, uint32_t pc) {
  static const char *const words[] = {"and", "or", "xor", "shl", "ashr", "lshr"};
  for (char v = 'x'; v <= 'y'; ++v) {
    fprintf(out,
            "  %%%clo%u = fcmp oge double %%%c%u, 0xC3E0000000000000\n"
            "  %%%chi%u = fcmp olt double %%%c%u, 0x43E0000000000000\n"
            "  %%%cfit%u = and i1 %%%clo%u, %%%chi%u\n",
            v, pc, v, pc, v, pc, v, pc, v, pc, v, pc, v, pc);
  }
  fprintf(out,
          "  %%fits%u = and i1 %%xfit%u, %%yfit%u\n"
          "  br i1 %%fits%u, label %%word%u, label %%dyn%u\nword%u:\n",
          pc, pc, pc, pc, pc, pc, pc);
  for (char v = 'x'; v <= 'y'; ++v) {
    fprintf(out,
            "  %%%ci%u = fptosi double %%%c%u to i64\n"
            "  %%%cw%u = trunc i64 %%%ci%u to i32\n",
            v, pc, v, pc, v, pc, v, pc);
  }
  if (k >= 15) {
    fprintf(out, "  %%shift%u = and i32 %%yw%u, 31\n", pc, pc);
  }
  fprintf(out,
          "  %%res%u = %s i32 %%xw%u, %%%s%u\n"
          "  %%v%u = %sitofp i32 %%res%u to double\n",
          pc, words[k - 12], pc, k >= 15 ? "shift" : "yw", pc, pc, k == 17 ? "u" : "s",
          pc);
}

/* Tagged operations on non-numbers still have the language's coercion and
 * exception semantics. Only the proven numeric edge uses IEEE operations. */
static void binary(FILE *out, const ZxInstruction *op, uint32_t id, uint32_t offset,
                   uint32_t pc) {
  static const char *const ops[] = {"fadd",     "fsub",     "fmul",     "fdiv",
                                    NULL,       NULL,       "fcmp oeq", "fcmp une",
                                    "fcmp olt", "fcmp ole", "fcmp ogt", "fcmp oge"};
  uint32_t k = op->args[1];
  /* Lua has distinct opcode spaces for arithmetic and comparisons. Only
     take a shared numeric path when no metamethod or conversion can run. */
  if (op->op == ZX_OP_LUA_COMPARE) {
    static const unsigned comparison[] = {
        [ZX_LUA_EQ] = 6, [ZX_LUA_NE] = 7,  [ZX_LUA_LT] = 8,
        [ZX_LUA_LE] = 9, [ZX_LUA_GT] = 10, [ZX_LUA_GE] = 11};
    k = k < sizeof comparison / sizeof *comparison ? comparison[k] : UINT32_MAX;
  } else if (op->op == ZX_OP_LUA_ARITH) {
    static const unsigned arithmetic[] = {
        [ZX_LUA_ADD] = 0, [ZX_LUA_SUB] = 1, [ZX_LUA_MUL] = 2, [ZX_LUA_DIV] = 3};
    k = k < sizeof arithmetic / sizeof *arithmetic ? arithmetic[k] : UINT32_MAX;
  }
  int word = op->op == ZX_OP_BINARY && k >= 12 && k <= 17;
  if (!word && (k >= sizeof ops / sizeof *ops || !ops[k])) {
    operation(out, op, id, offset);
    return;
  }
  address(out, pc, "a", op->args[2]);
  address(out, pc, "b", op->args[3]);
  address(out, pc, "d", op->args[0]);
  fprintf(out, "  %%ta%u = load i32, ptr %%a%u\n  %%tb%u = load i32, ptr %%b%u\n", pc,
          pc, pc, pc);
  fprintf(out, "  %%na%u = icmp eq i32 %%ta%u, %u\n  %%nb%u = icmp eq i32 %%tb%u, %u\n",
          pc, pc, ZX_NUMBER, pc, pc, ZX_NUMBER);
  fprintf(out,
          "  %%ok%u = and i1 %%na%u, %%nb%u\n  br i1 %%ok%u, label %%num%u, label "
          "%%dyn%u\nnum%u:\n",
          pc, pc, pc, pc, pc, pc, pc);
  fprintf(out,
          "  %%ax%u = getelementptr %%Value, ptr %%a%u, i32 0, i32 1\n  %%bx%u = "
          "getelementptr %%Value, ptr %%b%u, i32 0, i32 1\n",
          pc, pc, pc, pc);
  fprintf(out, "  %%x%u = load double, ptr %%ax%u\n  %%y%u = load double, ptr %%bx%u\n",
          pc, pc, pc, pc);
  if (word) {
    word_binary(out, k, pc);
  } else {
    fprintf(out, "  %%v%u = %s double %%x%u, %%y%u\n", pc, ops[k], pc, pc);
  }
  int comparison = !word && k >= 6;
  if (comparison) {
    fprintf(out, "  %%bool%u = uitofp i1 %%v%u to double\n", pc, pc);
  }
  fprintf(out,
          "  %%dx%u = getelementptr %%Value, ptr %%d%u, i32 0, i32 1\n  store i32 %u, "
          "ptr %%d%u\n  store double %%%s%u, ptr %%dx%u\n  br label %%join%u\ndyn%u:\n",
          pc, pc, comparison ? ZX_BOOLEAN : ZX_NUMBER, pc, comparison ? "bool" : "v",
          pc, pc, pc, pc);
  operation(out, op, id, offset);
  fprintf(out, "  br label %%join%u\njoin%u:\n", pc, pc);
}

/* Lua truth differs from ZX truth for zero and empty strings. Keep the
   intermediate booleans in their original slots for merges and inspection.
   A preceding boolean producer in the same basic block needs no tag check. */
static int boolean_result(const ZxInstruction *op, uint32_t reg) {
  const uint32_t *a = op->args;
  return (op->op == ZX_OP_BOOLEAN || op->op == ZX_OP_LUA_COMPARE ||
          op->op == ZX_OP_LUA_TEST ||
          (op->op == ZX_OP_LUA_UNARY && a[1] == ZX_LUA_NOT) ||
          (op->op == ZX_OP_UNARY && a[1] == 0) ||
          (op->op == ZX_OP_BINARY && a[1] >= 6 && a[1] <= 11)) &&
         a[0] == reg;
}

static void predicate(FILE *out, uint32_t i, uint32_t reg, int known, int lua) {
  if (!known && !lua) {
    fprintf(out,
            "  %%t%u = call i32 @zx_ir_truth(ptr %%ctx, i32 %u)\n  %%cond%u = icmp ne "
            "i32 %%t%u, 0\n",
            i, reg, i, i);
    return;
  }
  address(out, i, "a", reg);
  fprintf(out,
          "  %%p%u = getelementptr %%Value, ptr %%a%u, i32 0, i32 1\n  %%x%u = load "
          "double, ptr %%p%u\n",
          i, i, i, i);
  if (known) {
    fprintf(out, "  %%cond%u = fcmp une double %%x%u, 0.0\n", i, i);
    return;
  }
  fprintf(out,
          "  %%tag%u = load i32, ptr %%a%u\n  %%def%u = icmp ne i32 %%tag%u, %u\n  "
          "%%nn%u = icmp ne i32 %%tag%u, %u\n",
          i, i, i, i, ZX_VOID, i, i, ZX_NULL);
  fprintf(out,
          "  %%live%u = and i1 %%def%u, %%nn%u\n  %%bool%u = icmp eq i32 %%tag%u, %u\n "
          " %%nz%u = fcmp une double %%x%u, 0.0\n  %%cond%u = select i1 %%bool%u, i1 "
          "%%nz%u, i1 %%live%u\n",
          i, i, i, i, i, ZX_BOOLEAN, i, i, i, i, i, i);
}

static void test_value(FILE *out, const ZxInstruction *op, uint32_t i, int preceding) {
  int invert = op->op != ZX_OP_LUA_TEST;
  uint32_t reg = op->args[invert ? 2 : 1];
  predicate(out, i, reg, preceding && boolean_result(op - 1, reg),
            op->op != ZX_OP_UNARY);
  if (invert) {
    fprintf(out, "  %%inv%u = xor i1 %%cond%u, true\n", i, i);
  }
  address(out, i, "d", op->args[0]);
  fprintf(out,
          "  %%v%u = uitofp i1 %%%s%u to double\n  %%dx%u = getelementptr %%Value, ptr "
          "%%d%u, i32 0, i32 1\n  store i32 %u, ptr %%d%u\n  store double %%v%u, ptr "
          "%%dx%u\n",
          i, invert ? "inv" : "cond", i, i, i, ZX_BOOLEAN, i, i, i);
}

static void body(FILE *out, const ZxFunction *f, uint32_t id, int heat) {
  size_t words = 0;
  unsigned char *label = calloc((size_t)f->length + 1, 1);
  unsigned char *boxed = calloc(f->locals ? f->locals : 1, 1);
  if (!label || !boxed) {
    zx_error("out of memory");
  }
  for (uint32_t i = 0; i < f->length; i++) {
    const ZxInstruction *op = f->code + i;
    if (op->op >= sizeof names / sizeof *names || !names[op->op]) {
      zx_error("unknown native instruction");
    }
    if (op->op == ZX_OP_CELL_LOCAL) {
      if (op->args[1] >= f->locals) {
        zx_error("bad native local");
      }
      boxed[op->args[1]] = 1;
    }
    if (op->op == ZX_OP_JUMP || op->op == ZX_OP_BRANCH) {
      uint32_t target = op->args[op->op == ZX_OP_BRANCH];
      if (target >= f->length) {
        zx_error("bad native jump");
      }
      label[target] = 1;
    }
    if (op->op == ZX_OP_JUMP || op->op == ZX_OP_BRANCH || op->op == ZX_OP_RETURN) {
      label[i + 1] = 1;
    }
    if (op->count > INT32_MAX - words) {
      zx_error("native operand limit");
    }
    words += op->count;
  }
  fprintf(out, "@args%u = private unnamed_addr constant [%zu x i32] [", id, words);
  uint32_t offset = 0;
  for (uint32_t i = 0; i < f->length; i++) {
    const ZxInstruction *op = f->code + i;
    for (uint32_t j = 0; j < op->count; j++) {
      fprintf(out, "%si32 %u", offset++ ? "," : "", op->args[j]);
    }
  }
  fprintf(out,
          "]\ndefine internal i32 @fn_zx_%u(ptr %%ctx, ptr %%regs, ptr %%args, ptr "
          "%%locals, i32 %%argc) %s "
          "{\nentry:\n",
          id,
          f->length >= 8192 ? "noinline optnone"
          : heat > 0        ? "hot"
          : heat < 0        ? "cold"
                            : "");
  int terminated = 0;
  offset = 0;
  for (uint32_t i = 0; i < f->length; i++) {
    const ZxInstruction *op = f->code + i;
    const uint32_t *a = op->args;
    if (label[i]) {
      if (!terminated) {
        fprintf(out, "  br label %%L%u\n", i);
      }
      fprintf(out, "L%u:\n", i);
    }
    terminated = 0;
    /* A field read often spans three operations. Only fuse a straight-line
       sequence. Its operand words are already adjacent in the image table. */
    unsigned capture = op->op == ZX_OP_CAPTURE_GET;
    if ((capture || op->op == ZX_OP_STRING) && f->length - i > 1 + capture &&
        !label[i + 1] && !label[i + 1 + capture] && op[capture].op == ZX_OP_STRING &&
        op[capture + 1].op == ZX_OP_LUA_INDEX) {
      fprintf(out,
              "  call void @zx_ir_field(ptr %%ctx, ptr getelementptr (i32, ptr "
              "@args%u, i32 %u), i32 %u)\n",
              id, offset, capture);
      i += 1 + capture;
      offset += 6 + 2 * capture;
      continue;
    }
    switch (op->op) {
    case ZX_OP_RETURN:
      fprintf(out, "  ret i32 %u\n", a[0]);
      terminated = 1;
      break;
    case ZX_OP_JUMP:
      if (a[0] < i) {
        fprintf(out, "  call void @zx_ir_backedge(ptr %%ctx, i32 %u, i32 %u)\n", a[0],
                i);
      } else if (a[0] == i) {
        fputs("  call void @zx_ir_poll(ptr %ctx)\n", out);
      }
      fprintf(out, "  br label %%L%u\n", a[0]);
      terminated = 1;
      break;
    case ZX_OP_BRANCH:
      if (a[1] <= i) {
        fputs("  call void @zx_ir_poll(ptr %ctx)\n", out);
      }
      predicate(out, i, a[0], i && !label[i] && boolean_result(op - 1, a[0]), 0);
      fprintf(out, "  br i1 %%cond%u, label %%L%u, label %%L%u\n", i, i + 1, a[1]);
      terminated = 1;
      break;
    case ZX_OP_NUMBER:
    case ZX_OP_BOOLEAN:
    case ZX_OP_NULL:
    case ZX_OP_UNDEFINED: {
      unsigned tag = op->op == ZX_OP_NUMBER    ? ZX_NUMBER
                     : op->op == ZX_OP_BOOLEAN ? ZX_BOOLEAN
                     : op->op == ZX_OP_NULL    ? ZX_NULL
                                               : ZX_VOID;
      uint64_t bits = tag == ZX_NUMBER            ? ((uint64_t)a[2] << 32) | a[1]
                      : tag == ZX_BOOLEAN && a[1] ? UINT64_C(0x3ff0000000000000)
                                                  : 0;
      address(out, i, "d", a[0]);
      fprintf(out, "  store %%Value {i32 %u, double 0x%016" PRIX64 "}, ptr %%d%u\n",
              tag, bits, i);
      break;
    }
    case ZX_OP_LUA_TEST:
    case ZX_OP_LUA_UNARY:
    case ZX_OP_UNARY:
      if (op->op == ZX_OP_LUA_TEST ||
          (op->op == ZX_OP_LUA_UNARY && a[1] == ZX_LUA_NOT) ||
          (op->op == ZX_OP_UNARY && !a[1])) {
        test_value(out, op, i, i && !label[i]);
      } else {
        operation(out, op, id, offset);
      }
      break;
    case ZX_OP_CLEAR:
      if (a[0] > f->registers || a[1] > f->registers - a[0]) {
        zx_error("bad native register range");
      }
      if (a[1] > 16) {
        operation(out, op, id, offset);
      } else if (a[1]) {
        address(out, i, "d", a[0]);
        fprintf(out, "  store [%u x %%Value] zeroinitializer, ptr %%d%u\n", a[1], i);
      }
      break;
    case ZX_OP_LUA_DEBUG_INFO:
      break;
    case ZX_OP_LOCAL_GET:
    case ZX_OP_LOCAL_SET:
    case ZX_OP_LOCAL_NEW: {
      /* A captured local may be rebound by a callback. Use the live cell
         helper in that case. All other locals are fixed slots in this frame. */
      int read = op->op == ZX_OP_LOCAL_GET;
      uint32_t slot = a[read ? 1 : 0];
      if (slot >= f->locals) {
        zx_error("bad native local");
      }
      if (boxed[slot] && op->op != ZX_OP_LOCAL_NEW) {
        operation(out, op, id, offset);
        break;
      }
      address(out, i, read ? "d" : "a", a[read ? 0 : 1]);
      fprintf(out, "  %%%s%u = getelementptr %%Value, ptr %%locals, i32 %u\n",
              read ? "a" : "d", i, slot);
      fprintf(out,
              "  %%v%u = load %%Value, ptr %%a%u\n  store %%Value %%v%u, ptr %%d%u\n",
              i, i, i, i);
      break;
    }
    case ZX_OP_ARGUMENT:
    case ZX_OP_MOVE:
      if (op->op == ZX_OP_ARGUMENT) {
        if (a[1] >= f->arity) {
          address(out, i, "d", a[0]);
          fprintf(out,
                  "  %%has%u = icmp ugt i32 %%argc, %u\n  br i1 %%has%u, label "
                  "%%present%u, label %%absent%u\npresent%u:\n",
                  i, a[1], i, i, i, i);
          fprintf(out,
                  "  %%a%u = getelementptr %%Value, ptr %%args, i32 %u\n  %%v%u = load "
                  "%%Value, ptr %%a%u\n  store %%Value %%v%u, ptr %%d%u\n",
                  i, a[1], i, i, i, i);
          fprintf(out,
                  "  br label %%join%u\nabsent%u:\n  store %%Value zeroinitializer, "
                  "ptr %%d%u\n  br label %%join%u\njoin%u:\n",
                  i, i, i, i, i);
          break;
        }
        fprintf(out, "  %%a%u = getelementptr %%Value, ptr %%args, i32 %u\n", i, a[1]);
      } else {
        address(out, i, "a", a[1]);
      }
      address(out, i, "d", a[0]);
      fprintf(out,
              "  %%v%u = load %%Value, ptr %%a%u\n  store %%Value %%v%u, ptr %%d%u\n",
              i, i, i, i);
      break;
    case ZX_OP_LUA_COMPARE:
    case ZX_OP_LUA_ARITH:
    case ZX_OP_BINARY:
      binary(out, op, id, offset, i);
      break;
    default:
      operation(out, op, id, offset);
      break;
    }
    offset += op->count;
  }
  if (terminated && f->length && f->code[f->length - 1].op == ZX_OP_BRANCH) {
    fprintf(out, "L%u:\n", f->length);
    terminated = 0;
  }
  if (!terminated) {
    fputs("  call void @zx_ir_missing_return()\n  unreachable\n", out);
  }
  fputs("}\n", out);
  free(boxed);
  free(label);
}

void compiler_llvm(FILE *out, const ZxProgram *p, CompilerImage image,
                   int functions_only, const char *app_root, const signed char *heat,
                   const char *profile) {
  char digest[65];
  zx_sha256_hex((const char *)image.data, image.length, digest);
  unsigned char *selected = profile ? NULL : compiler_native_selection(p, digest);
  fprintf(out,
          "source_filename = \"ZX-%s\"\n%%Value = type {i32, double}\n@zx_image_digest "
          "= hidden constant [65 x i8] c\"%s\\00\"\n@zx_body_count = hidden constant "
          "i32 %u\n",
          digest, digest, p->function_count);
  if (profile && heat) {
    fprintf(out, "@zx_aot_profile_sha256 = constant [65 x i8] c\"%s\\00\"\n", profile);
  }
  if (!functions_only) {
    bytes(out, "zx_image", image.data, image.length);
    fprintf(out, "@zx_image_size = hidden constant i64 %zu\n", image.length);
    if (app_root) {
      bytes(out, "zx_app_root", (const unsigned char *)app_root, strlen(app_root) + 1);
    }
  }
  if (compiler_ui_features(p) & COMPILER_UI_3D) {
    fputs("; ZIRAN_UI_3D\n", out);
  }
  int scalar = 0;
  for (uint32_t i = 0; i < p->function_count && !scalar; i++) {
    const ZxFunction *f = &p->functions[i];
    for (uint32_t j = 0; j < f->length; j++) {
      const ZxInstruction *op = f->code + j;
      if (op->op == ZX_OP_BUILTIN && (op->args[1] == 12 || op->args[1] == 13)) {
        scalar = 1;
        break;
      }
    }
  }
  if (scalar) {
    fputs("; ZIRAN_SCALAR_DATA\n", out);
  }
  fputs("declare hidden void @zx_ir_field(ptr,ptr,i32)\n"
        "declare hidden i32 @zx_ir_truth(ptr, i32)\ndeclare hidden void "
        "@zx_ir_poll(ptr)\ndeclare hidden void @zx_ir_backedge(ptr,i32,i32)\ndeclare "
        "hidden void @zx_ir_missing_return()\n",
        out);
#define ZX_COMPILED_OPS
#define ZX_INSTRUCTION(name, id, count, ...)                                           \
  fputs("declare hidden void @zx_op_" #name "(ptr,ptr,i32)\n", out);
#include "../zx/instructions.def"
#undef ZX_INSTRUCTION
#undef ZX_COMPILED_OPS
  for (int level = heat ? 1 : 0; level >= (heat ? -1 : 0); --level) {
    for (uint32_t i = 0; i < p->function_count; i++) {
      if ((!selected || selected[i]) && (!heat || heat[i] == level)) {
        body(out, p->functions + i, i, level);
      }
    }
  }
  fprintf(out, "@zx_bodies = hidden constant [%u x ptr] [", p->function_count);
  for (uint32_t i = 0; i < p->function_count; i++) {
    if (i) {
      fputc(',', out);
    }
    if (selected && !selected[i]) {
      fputs("ptr null", out);
    } else {
      fprintf(out, "ptr @fn_zx_%u", i);
    }
  }
  fputs("]\n", out);
  free(selected);
}
