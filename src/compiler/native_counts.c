/* Optional generated-function entry counts, separate from production timing. */
#include "../zx2c/emit.h"
#include "../zx/sha256.h"
#include <stdlib.h>

void compiler_emit_native_counts(FILE *out, const ZxProgram *program) {
  CompilerImage image = compiler_image(program, 0);
  char digest[65];
  zx_sha256_hex((const char *)image.data, image.length, digest);
  free(image.data);

  fputs("#ifdef ZIRAN_NATIVE_COUNTS\n"
        "#include <stdlib.h>\n\n",
        out);
  fprintf(out, "static uint64_t zx_native_counts[%u];\n",
          program->function_count ? program->function_count : 1);
  fputs("static FILE *zx_native_counts_output;\n"
        "static int zx_native_counts_registered;\n\n"
        "static void zx_native_counts_write(void) {\n"
        "  FILE *out = zx_native_counts_output;\n",
        out);
  fprintf(out,
          "  fputs(\"# ziran-native-counts-v1\\n"
          "# image-sha256\\t%s\\n"
          "function_id\\tentries\\n\", out);\n"
          "  for (uint32_t i = 0; i < %u; i++) {\n",
          digest, program->function_count);
  fputs("    unsigned long long count =\n"
        "        (unsigned long long)__atomic_load_n(&zx_native_counts[i],\n"
        "                                             __ATOMIC_RELAXED);\n"
        "    fprintf(out, \"%u\\t%llu\\n\", i, count);\n"
        "  }\n"
        "  if (ferror(out) || fclose(out)) {\n"
        "    fputs(\"ziran: cannot finish native counts output\\n\", stderr);\n"
        "    _Exit(EXIT_FAILURE);\n"
        "  }\n"
        "}\n\n"
        "static void zx_native_counts_prepare(void) {\n"
        "  if (__atomic_exchange_n(&zx_native_counts_registered, 1,\n"
        "                          __ATOMIC_RELAXED)) {\n"
        "    return;\n"
        "  }\n"
        "  const char *path = getenv(\"ZIRAN_NATIVE_COUNTS_FILE\");\n"
        "  if (!path || !*path) {\n"
        "    zx_error(\"counting builds require ZIRAN_NATIVE_COUNTS_FILE\");\n"
        "  }\n"
        "  zx_native_counts_output = fopen(path, \"w\");\n"
        "  if (!zx_native_counts_output) {\n"
        "    zx_error(\"cannot open native counts output: %s\", path);\n"
        "  }\n"
        "  if (atexit(zx_native_counts_write)) {\n"
        "    fclose(zx_native_counts_output);\n"
        "    zx_error(\"cannot register native counts output\");\n"
        "  }\n"
        "}\n\n"
        "#define ZX_NATIVE_COUNT(index) \\\n"
        "  ((void)__atomic_fetch_add(&zx_native_counts[index], UINT64_C(1), \\\n"
        "                           __ATOMIC_RELAXED))\n"
        "#else\n"
        "#define ZX_NATIVE_COUNT(index) ((void)0)\n"
        "#endif\n\n",
        out);
}
