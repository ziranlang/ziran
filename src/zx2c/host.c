/* Startup for a complete native application. Embedding hosts supply their own. */
#include "emit.h"
#include <stdlib.h>

static void image_literal(FILE *out, const CompilerImage *image) {
  /* A string is one C constant; byte initializers build millions of AST nodes.
     Fixed-width octal escapes preserve every byte without encoding or locale
     assumptions. The explicit array size excludes the string's terminator. */
  fprintf(out, "static const unsigned char image[%zu] =\n", image->length);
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

void zx2c_emit_host(FILE *out, const ZxProgram *p, unsigned features,
                    const unsigned char *compiled) {
  CompilerImage image = compiler_native_image(p, compiled);
  image_literal(out, &image);
  free(image.data);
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
  fputs("\nstatic void zx_stdout_write(void *host, const char *text, size_t length) {\n"
        "  (void)host;\n"
        "  fwrite(text, 1, length, stdout);\n"
        "}\n\n",
        out);
  if (p->view >= 0) {
    fputs("static void zx_stderr_write(void *host, const char *text, size_t length) {\n"
          "  (void)host;\n"
          "  fwrite(text, 1, length, stderr);\n"
          "}\n\n",
          out);
  }
  fputs("void zx_host_prepare(ZxRuntime *);\n\n", out);
  if (p->view >= 0) {
    fputs(
        "int main(int argc, char **argv) {\n"
        "  int request = argc == 3 && !strcmp(argv[1], \"--installed-app-request\");\n",
        out);
  } else {
    fputs("int main(void) {\n", out);
  }
  fputs("  ZxRuntime r = {0};\n"
        "  zx_load(&r, image, sizeof image);\n"
        "  zx_host_prepare(&r);\n"
        "  r.write = zx_stdout_write;\n"
        "#ifdef ZIRAN_PREPARE_SERVICES\n"
        "  ZIRAN_PREPARE_SERVICES(&r, NULL);\n"
        "#endif\n"
        "  zx_native_bind(&r);\n",
        out);
  if (p->view >= 0) {
    fputs("  if (!zx_apps_prepare_ui(&r, request ? argv[0] : NULL, request ? argv[2] : "
          "NULL)) {\n"
          "    zx_error(\"could not activate the current installed application\");\n"
          "  }\n"
          "  zx_data_prepare(&r);\n"
          "  if (request) {\n"
          "    r.write = zx_stderr_write;\n"
          "    zx_initialize(&r);\n"
          "    int result = zx_apps_run_request(&r);\n"
          "    zx_dispose(&r);\n"
          "    return result;\n"
          "  }\n",
          out);
  }
  if (features & COMPILER_UI_IMAGES) {
    fputs("  x11_images_prepare();\n", out);
  }
  if (features & COMPILER_UI_SVG) {
    fputs("  x11_svg_prepare();\n", out);
  }
  if (features & COMPILER_UI_3D) {
    fputs("  x11_scene3d_prepare();\n", out);
  }
  if (features & COMPILER_UI_AVIF) {
    fputs("  x11_avif_prepare();\n", out);
  }
  fputs("  zx_start(&r);\n", out);
  if (p->view >= 0) {
    fputs("  zx_ui_run(&r);\n", out);
  } else {
    /* Same scheduling as the ZX runner: async work started by the program,
       including an async main, runs before the process exits. */
    fputs("  while (zx_async_pending(&r)) {\n"
          "    if (!zx_async_pump(&r)) {\n"
          "      usleep(zx_async_wait_us(&r));\n"
          "    }\n"
          "  }\n",
          out);
  }
  fputs("  zx_dispose(&r);\n  return 0;\n}\n", out);
  if (ferror(out)) {
    zx_error("cannot write native C output");
  }
}
