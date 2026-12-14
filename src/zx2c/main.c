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
  const char *input = NULL, *output = NULL, *metadata = NULL;
  int functions_only = 0;
  for (int i = 1; i < argc; i++) {
    const char *arg = argv[i];
    if (!strcmp(arg, "--help") || !strcmp(arg, "-h")) {
      puts("usage: zx2c IMAGE.zx|- [-o FILE.c] [--functions-only [--metadata-out "
           "NATIVE.zx]]\n"
           "Read a linked ZX image and write C to stdout or FILE.c.\n"
           "An embedding host must bind functions to their matching native metadata.");
      return 0;
    } else if (!strcmp(arg, "--functions-only")) {
      functions_only = 1;
    } else if (!strcmp(arg, "-o") || !strcmp(arg, "--metadata-out")) {
      const char **option = !strcmp(arg, "-o") ? &output : &metadata;
      if (*option || ++i == argc || !*argv[i]) {
        zx_error("%s requires a single output path", arg);
      }
      *option = argv[i];
    } else if (input || (arg[0] == '-' && arg[1])) {
      zx_error("unexpected argument %s", arg);
    } else {
      input = arg;
    }
  }
  if (!input) {
    zx_error("expected a ZX image or - for stdin (see zx2c --help)");
  }
  if (metadata && !functions_only) {
    zx_error("--metadata-out requires --functions-only");
  }
  if (same_path(input, output) || same_path(input, metadata) ||
      same_path(output, metadata)) {
    zx_error("input, C output and native metadata must use distinct paths");
  }
  ZxRuntime runtime = {0};
  if (!strcmp(input, "-")) {
    CompilerImage image = zx_read_stdin("ZX");
    zx_load(&runtime, image.data, image.length);
    free(image.data);
  } else {
    zx_load_file(&runtime, input);
  }
  FILE *source = output ? open_output(output) : stdout;
  if (same_path(output, metadata)) {
    zx_error("C output and native metadata must use distinct paths");
  }
  FILE *native = metadata ? open_output(metadata) : NULL;
  zx2c_write(&runtime.program, source, functions_only, native);
  if ((output && fclose(source)) || (native && fclose(native))) {
    zx_error("cannot finish native output");
  }
  zx_dispose(&runtime);
  return 0;
}

#include "../platform/windows/entry.h"
