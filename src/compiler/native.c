#include "../zx/opcodes.h"
#include "compiler.h"
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

static const char *const bodies[] = {
    NULL,
#define ZX_INSTRUCTION(name, number, count, ...) [number] = #__VA_ARGS__,
#include "../zx/instructions.def"
#undef ZX_INSTRUCTION
};

static int string_is(const ZxProgram *p, uint32_t index, const char *s) {
  if (index >= p->string_count) {
    return 0;
  }
  const ZxHeap *text = p->strings[index].heap;
  size_t n = strlen(s);
  if (n != text->length) {
    return 0;
  }
  for (size_t i = 0; i < n; i++) {
    if (text->text[i] != (unsigned char)s[i]) {
      return 0;
    }
  }
  return 1;
}

static int uses_element(const ZxProgram *p, const char *tag) {
  for (uint32_t i = 0; i < p->function_count; i++) {
    const ZxFunction *f = &p->functions[i];
    const ZxInstruction **defs = calloc(f->registers ? f->registers : 1, sizeof *defs);
    if (!defs) {
      zx_error("out of memory");
    }
    int found = 0;
    for (uint32_t j = 0; j < f->length; j++) {
      const ZxInstruction *op = &f->code[j];
      const uint32_t *a = op->args;
      if (op->op == ZX_OP_CALL && op->count == 5 && a[1] < f->registers &&
          a[2] < f->registers) {
        const ZxInstruction *callee = defs[a[1]], *name = defs[a[2]];
        if (callee && name && callee->op == ZX_OP_BUILTIN && callee->args[1] == 4 &&
            name->op == ZX_OP_STRING && string_is(p, name->args[1], tag)) {
          found = 1;
          break;
        }
      }
      if (op->count && a[0] < f->registers) {
        defs[a[0]] = op;
      }
    }
    free(defs);
    if (found) {
      return 1;
    }
  }
  return 0;
}

static unsigned ui_features(const ZxProgram *p, unsigned depth) {
  unsigned flags = 0;
  if (uses_element(p, "img")) {
    flags |= COMPILER_UI_IMAGES;
  }
  if (uses_element(p, "svg")) {
    flags |= COMPILER_UI_SVG;
  }
  if (uses_element(p, "threeCanvas")) {
    flags |= COMPILER_UI_3D | COMPILER_UI_IMAGES;
  }
  for (uint32_t i = 0; i < p->resource_count; i++) {
    const ZxResource *resource = &p->resources[i];
    if (!strncmp(resource->mime, "image/", 6)) {
      flags |= COMPILER_UI_IMAGES;
    }
    if (!strcmp(resource->mime, "image/avif")) {
      flags |= COMPILER_UI_AVIF;
    }
    if (!strcmp(resource->mime, "application/vnd.ziran.zx")) {
      if (depth >= 8 || resource->length > 16u * 1024u * 1024u) {
        zx_error("embedded ZX image exceeds build limits");
      }
      ZxRuntime child = {0};
      zx_load(&child, resource->bytes, resource->length);
      flags |= ui_features(&child.program, depth + 1);
      zx_dispose(&child);
    }
  }
  return flags;
}

unsigned compiler_ui_features(const ZxProgram *p) {
  return p->view >= 0 ? ui_features(p, 0) : 0;
}

static void reference(FILE *out, const ZxProgram *p, const ZxFunction *f, char kind,
                      uint32_t value) {
  if (value >= (kind == 'R' ? f->registers : p->string_count)) {
    zx_error("bad native %s reference", kind == 'R' ? "register" : "string");
  }
  fprintf(out, "%s[%u]", kind == 'R' ? "frame.registers" : "r->program.strings", value);
}

static const char *spaces(const char *text) {
  while (isspace((unsigned char)*text)) {
    text++;
  }
  return text;
}

static const char *operand(const char *text, unsigned long *index) {
  if (*text != 'a') {
    return NULL;
  }
  text = spaces(text + 1);
  if (*text != '[') {
    return NULL;
  }
  text = spaces(text + 1);
  if (*text < '0' || *text > '9') {
    return NULL;
  }
  char *end;
  *index = strtoul(text, &end, 10);
  text = spaces(end);
  return *text == ']' ? text + 1 : NULL;
}

static int values(FILE *out, const ZxProgram *p, const ZxFunction *f,
                  const ZxInstruction *op, const char *text) {
  char name[32], read;
  unsigned first, step;
  int length = 0;
  if (sscanf(text, "ZX_VALUES ( %31[a-zA-Z_] , %c , %u , %u )%n", name, &read, &first,
             &step, &length) != 4 ||
      !length || !step || (read != 'R' && read != 'S')) {
    zx_error("invalid native value list");
  }
  uint32_t n = op->count > first ? 1 + (op->count - 1 - first) / step : 0;
  fprintf(out, "ZxValue %s[%u]", name, n ? n : 1);
  if (n) {
    fputs("={", out);
    for (uint32_t i = 0; i < n; i++) {
      if (i) {
        fputc(',', out);
      }
      reference(out, p, f, read, op->args[first + i * step]);
    }
    fputc('}', out);
  }
  return length;
}

static void operation(FILE *out, const ZxProgram *p, const ZxFunction *f,
                      const ZxInstruction *op, const char *body) {
  fputc('{', out);
  if (zx_operand_counts[op->op] < 0) {
    fprintf(out, "const size_t count=%u;", op->count);
  }
  /* Specialize operands in the shared C semantics before the C optimizer runs. */
  const char *text = body;
  while (*text) {
    if (*text == '"' || *text == '\'') {
      char quote = *text;
      fputc(*text++, out);
      while (*text && *text != quote) {
        if (*text == '\\') {
          fputc(*text++, out);
        }
        if (*text) {
          fputc(*text++, out);
        }
      }
      if (*text) {
        fputc(*text++, out);
      }
      continue;
    }
    int boundary =
        text == body || !(isalnum((unsigned char)text[-1]) || text[-1] == '_');
    if (boundary && !strncmp(text, "ZX_VALUES", 9) && *spaces(text + 9) == '(') {
      text += values(out, p, f, op, text);
      continue;
    }
    int ref = boundary && (*text == 'R' || *text == 'S') && *spaces(text + 1) == '(';
    const char *arg = ref ? spaces(spaces(text + 1) + 1) : text;
    unsigned long index;
    const char *end = boundary ? operand(arg, &index) : NULL;
    if (end) {
      if (ref) {
        end = spaces(end);
      }
      if (!ref || *end == ')') {
        if (index >= op->count) {
          zx_error("invalid native instruction operand");
        }
        uint32_t value = op->args[index];
        if (ref) {
          reference(out, p, f, *text, value);
        } else {
          fprintf(out, "%uu", value);
        }
        text = end + ref;
        continue;
      }
    }
    fputc(*text++, out);
  }
  fputs("}\n", out);
}

static void function(FILE *out, const ZxProgram *p, uint32_t index) {
  const ZxFunction *f = &p->functions[index];
  unsigned char *labels = calloc(f->length, 1);
  if (!labels) {
    zx_error("out of memory");
  }
  for (uint32_t i = 0; i < f->length; i++) {
    const ZxInstruction *op = &f->code[i];
    if (op->op == ZX_OP_JUMP) {
      labels[op->args[0]] = 1;
    }
    if (op->op == ZX_OP_BRANCH) {
      labels[op->args[1]] = 1;
    }
  }
  fprintf(out,
          "static ZxValue fn_%u(ZxRuntime *r,ZxValue closure,const ZxValue "
          "*args,size_t argc){\n"
          "ZxFrame frame=zx_frame(r,closure,args,argc);r->frame=&frame;\n",
          index);
  for (uint32_t i = 0; i < f->length; i++) {
    const ZxInstruction *op = &f->code[i];
    if (labels[i]) {
      fprintf(out, "L%u:;\n", i);
    }
    fputs("zx_safepoint(r);\n", out);
    if (op->op == ZX_OP_JUMP) {
      fprintf(out, "goto L%u;\n", op->args[0]);
    } else if (op->op == ZX_OP_BRANCH) {
      fputs("if(!zx_truth(", out);
      reference(out, p, f, 'R', op->args[0]);
      fprintf(out, "))goto L%u;\n", op->args[1]);
    } else {
      operation(out, p, f, op, bodies[op->op]);
    }
  }
  fputs("zx_error(\"function has no return\");\n}\n", out);
  free(labels);
}

static void image_literal(FILE *out, const CompilerImage *image) {
  /* A string is one C constant; byte initializers build millions of AST nodes.
     Fixed-width octal escapes preserve every byte without encoding or locale
     assumptions. The explicit array size excludes the string's terminator. */
  fprintf(out, "static const unsigned char image[%zu]=\n", image->length);
  for (size_t offset = 0; offset < image->length;) {
    char line[256 * 4 + 3];
    size_t n = image->length - offset;
    if (n > 256) {
      n = 256;
    }
    line[0] = '"';
    for (size_t i = 0; i < n; i++) {
      unsigned char byte = image->data[offset + i];
      line[1 + i * 4] = '\\';
      line[2 + i * 4] = '0' + (byte >> 6);
      line[3 + i * 4] = '0' + ((byte >> 3) & 7);
      line[4 + i * 4] = '0' + (byte & 7);
    }
    line[1 + n * 4] = '"';
    line[2 + n * 4] = '\n';
    fwrite(line, 1, n * 4 + 3, out);
    offset += n;
  }
  fputs(";\n", out);
}

void compiler_emit_native(FILE *out, const ZxProgram *p, int functions_only) {
  fputs("#include \"zx/runtime.h\"\n#include <stdio.h>\n#include <string.h>\n", out);
  for (uint32_t i = 0; i < p->function_count; i++) {
    function(out, p, i);
  }
  fputs("void zx_native_bind(ZxRuntime *r){\n", out);
  for (uint32_t i = 0; i < p->function_count; i++) {
    fprintf(out, "r->program.functions[%u].native=fn_%u;\n", i, i);
  }
  fputs("}\n", out);
  if (functions_only) {
    return;
  }
  CompilerImage image = compiler_image(p, 1);
  image_literal(out, &image);
  free(image.data);
  unsigned features = compiler_ui_features(p);
  if (p->view >= 0) {
    fputs("int zx_ui_run(ZxRuntime *);\nvoid zx_data_prepare(ZxRuntime *);\n", out);
  }
  if (features & COMPILER_UI_IMAGES) {
    fputs("void x11_images_prepare(void);\n", out);
  }
  if (features & COMPILER_UI_SVG) {
    fputs("void x11_svg_prepare(void);\n", out);
  }
  if (features & COMPILER_UI_3D) {
    fputs("void x11_scene3d_prepare(void);\n", out);
  }
  if (features & COMPILER_UI_AVIF) {
    fputs("void x11_avif_prepare(void);\n", out);
  }
  fputs("static void zx_stdout_write(void *host,const char *text,size_t "
        "length){(void)host;fwrite(text,1,length,stdout);}\n",
        out);
  fputs("void zx_host_prepare(ZxRuntime *);\nint main(void){ZxRuntime "
        "r={0};zx_load(&r,image,sizeof image);zx_host_prepare(&r);\n"
        "r.write=zx_stdout_write;\n"
        "#ifdef "
        "ZIRAN_PREPARE_SERVICES\nZIRAN_PREPARE_SERVICES(&r,NULL);\n#endif\nzx_"
        "native_bind(&r);\n",
        out);
  if (p->view >= 0) {
    fputs("zx_data_prepare(&r);\n", out);
  }
  if (features & COMPILER_UI_IMAGES) {
    fputs("x11_images_prepare();\n", out);
  }
  if (features & COMPILER_UI_SVG) {
    fputs("x11_svg_prepare();\n", out);
  }
  if (features & COMPILER_UI_3D) {
    fputs("x11_scene3d_prepare();\n", out);
  }
  if (features & COMPILER_UI_AVIF) {
    fputs("x11_avif_prepare();\n", out);
  }
  fputs("zx_start(&r);\n", out);
  if (p->view >= 0) {
    fputs("zx_ui_run(&r);\n", out);
  }
  fputs("zx_dispose(&r);return 0;}\n", out);
  if (ferror(out)) {
    zx_error("cannot write native C output");
  }
}
