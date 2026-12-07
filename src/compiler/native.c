#include "../zx/opcodes.h"
#include "compiler.h"
#include <stdlib.h>
#include <string.h>

static const char *const bodies[] = {
    NULL,
#define ZX_INSTRUCTION(name, number, count, ...) #__VA_ARGS__,
#include "../zx/instructions.def"
#undef ZX_INSTRUCTION
};
static int string_is(const ZxProgram *p, uint32_t index, const char *s) {
  if (index >= p->string_count)
    return 0;
  const ZxHeap *text = p->strings[index].heap;
  size_t n = strlen(s);
  if (n != text->length)
    return 0;
  for (size_t i = 0; i < n; i++)
    if (text->text[i] != (unsigned char)s[i])
      return 0;
  return 1;
}
int compiler_uses_element(const ZxProgram *p, const char *tag) {
  if (p->view < 0)
    return 0;
  for (uint32_t i = 0; i < p->function_count; i++) {
    const ZxFunction *f = &p->functions[i];
    const ZxInstruction **defs =
        calloc(f->registers ? f->registers : 1, sizeof *defs);
    if (!defs)
      zx_error("out of memory");
    int found = 0;
    for (uint32_t j = 0; j < f->length; j++) {
      const ZxInstruction *op = &f->code[j];
      const uint32_t *a = op->args;
      if (op->op == ZX_OP_CALL && op->count == 5 && a[1] < f->registers &&
          a[2] < f->registers) {
        const ZxInstruction *callee = defs[a[1]], *name = defs[a[2]];
        if (callee && name && callee->op == ZX_OP_BUILTIN &&
            callee->args[1] == 4 && name->op == ZX_OP_STRING &&
            string_is(p, name->args[1], tag)) {
          found = 1;
          break;
        }
      }
      if (op->count && a[0] < f->registers)
        defs[a[0]] = op;
    }
    free(defs);
    if (found)
      return 1;
  }
  return 0;
}
static void function(FILE *out, const ZxFunction *f, uint32_t index) {
  unsigned char *labels = calloc(f->length, 1);
  if (!labels)
    zx_error("out of memory");
  for (uint32_t i = 0; i < f->length; i++) {
    const ZxInstruction *op = &f->code[i];
    if (op->op == ZX_OP_JUMP)
      labels[op->args[0]] = 1;
    if (op->op == ZX_OP_BRANCH)
      labels[op->args[1]] = 1;
  }
  fprintf(out,
          "static ZxValue fn_%u(ZxRuntime *r,ZxValue closure,const ZxValue "
          "*args,size_t argc){\n"
          "ZxFrame frame=zx_frame(r,closure,args,argc);r->frame=&frame;\n"
          "#define R(i) (*((i)<%u?&frame.registers[(i)]:(zx_error(\"bad "
          "register\"),&frame.registers[0])))\n"
          "#define S(i) "
          "((i)<r->program.string_count?r->program.strings[(i)]:(zx_error("
          "\"bad string reference\"),zx_void()))\n",
          index, f->registers ? f->registers : 1);
  for (uint32_t i = 0; i < f->length; i++) {
    const ZxInstruction *op = &f->code[i];
    if (labels[i])
      fprintf(out, "L%u:;\n", i);
    fputs("zx_safepoint(r);\n", out);
    if (op->op == ZX_OP_JUMP)
      fprintf(out, "goto L%u;\n", op->args[0]);
    else if (op->op == ZX_OP_BRANCH)
      fprintf(out, "if(!zx_truth(R(%u)))goto L%u;\n", op->args[0], op->args[1]);
    else {
      fputs("{const uint32_t a[]={", out);
      for (uint32_t k = 0; k < op->count; k++)
        fprintf(out, "%s%u", k ? "," : "", op->args[k]);
      fprintf(out, "};const size_t count=%u;(void)a;(void)count;%s}\n",
              op->count, bodies[op->op]);
    }
  }
  fputs("zx_error(\"function has no return\");\n#undef R\n#undef S\n}\n", out);
  free(labels);
}
void compiler_emit_native(FILE *out, const ZxProgram *p, int functions_only) {
  fputs("#include \"zx/runtime.h\"\n#include <string.h>\n", out);
  for (uint32_t i = 0; i < p->function_count; i++)
    function(out, &p->functions[i], i);
  fputs("void zx_native_bind(ZxRuntime *r){\n", out);
  for (uint32_t i = 0; i < p->function_count; i++)
    fprintf(out, "r->program.functions[%u].native=fn_%u;\n", i, i);
  fputs("}\n", out);
  if (functions_only)
    return;
  CompilerImage image = compiler_image(p, 1);
  fputs("static const unsigned char image[]={\n", out);
  for (size_t i = 0; i < image.length; i++)
    fprintf(out, "%u,%s", image.data[i], i % 24 == 23 ? "\n" : "");
  fputs("\n};\n", out);
  free(image.data);
  int images = 0;
  for (uint32_t i = 0; i < p->resource_count; i++)
    if (!strncmp(p->resources[i].mime, "image/", 6))
      images = 1;
  int svg = compiler_uses_element(p, "svg");
  if (p->view >= 0)
    fputs("int zx_ui_run(ZxRuntime *);\nvoid zx_data_prepare(ZxRuntime *);\n",
          out);
  if (p->view >= 0 && images)
    fputs("void x11_images_prepare(void);\n", out);
  if (svg)
    fputs("void x11_svg_prepare(void);\n", out);
  fputs("void zx_host_prepare(ZxRuntime *);\nint main(void){ZxRuntime "
        "r={0};zx_load(&r,image,sizeof image);zx_host_prepare(&r);\n"
        "#ifdef "
        "ZIRAN_PREPARE_SERVICES\nZIRAN_PREPARE_SERVICES(&r,NULL);\n#endif\nzx_"
        "native_bind(&r);\n",
        out);
  if (p->view >= 0)
    fputs("zx_data_prepare(&r);\n", out);
  if (p->view >= 0 && images)
    fputs("x11_images_prepare();\n", out);
  if (svg)
    fputs("x11_svg_prepare();\n", out);
  fputs("zx_start(&r);\n", out);
  if (p->view >= 0)
    fputs("zx_ui_run(&r);\n", out);
  fputs("zx_dispose(&r);return 0;}\n", out);
  if (ferror(out))
    zx_error("cannot write native C output");
}
