/* Translate an already linked ZX image. No SDK discovery or frontend here. */
#include "emit.h"
#include "../platform/files.h"
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static int same_path(const char *a, const char *b) {
  if (!a || !b) {
    return 0;
  }
  return !strcmp(a, b) || host_same_file(a, b) > 0;
}

static FILE *open_output(const char *path) {
  FILE *file = host_fopen(path, "wb");
  if (!file) {
    zx_error("cannot open output %s", path);
  }
  return file;
}

#ifdef _WIN32
int ziran_main(int argc, char **argv) {
#else
int main(int argc, char **argv) {
#endif
  const char *input = NULL, *output = NULL;
  int functions_only = 0;
  for (int i = 1; i < argc; i++) {
    const char *arg = argv[i];
    if (!strcmp(arg, "--help") || !strcmp(arg, "-h")) {
      puts("usage: zx2c IMAGE.zx|- [-o FILE.c] [--functions-only]\n"
           "Read a linked ZX03 image and write C to stdout or FILE.c.");
      return 0;
    } else if (!strcmp(arg, "--functions-only")) {
      functions_only = 1;
    } else if (!strcmp(arg, "-o")) {
      if (output || ++i == argc || !*argv[i]) {
        zx_error("-o requires a single output path");
      }
      output = argv[i];
    } else if (input || (arg[0] == '-' && arg[1])) {
      zx_error("unexpected argument %s", arg);
    } else {
      input = arg;
    }
  }
  if (!input) {
    zx_error("expected a ZX image or - for stdin (see zx2c --help)");
  }
  if (same_path(input, output)) {
    zx_error("input and C output must use distinct paths");
  }
  ZxRuntime runtime = {0};
  FILE *file = !strcmp(input, "-") ? stdin : host_fopen(input, "rb");
  if (!file) {
    zx_error("cannot open %s", input);
  }
  CompilerImage image = zx_read_stream(file, "ZX03");
  if (file != stdin) {
    fclose(file);
  }
  zx_load(&runtime, image.data, image.length);
  FILE *source = output ? open_output(output) : stdout;
  zx2c_write(&runtime.program, source, functions_only, image);
  if (output && fclose(source)) {
    zx_error("cannot finish native output");
  }
  free(image.data);
  zx_dispose(&runtime);
  return 0;
}

#include "../platform/windows/entry.h"
