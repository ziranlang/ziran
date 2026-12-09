#define _GNU_SOURCE
#include "driver.h"
#include "packages.h"
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static void load(ZxRuntime *r, const char *input) {
  if (strcmp(input, "-")) {
    zx_load_file(r, input);
    return;
  }
  CompilerImage bytes = {0};
  unsigned char block[16384];
  size_t n;
  while ((n = fread(block, 1, sizeof block, stdin))) {
    if (n > SIZE_MAX - bytes.length) {
      zx_error("input size overflow");
    }
    size_t length = bytes.length + n;
    if (length > bytes.capacity) {
      size_t capacity = length > SIZE_MAX / 2 ? length : length * 2;
      void *p = realloc(bytes.data, capacity);
      if (!p) {
        zx_error("out of memory");
      }
      bytes.data = p;
      bytes.capacity = capacity;
    }
    memcpy(bytes.data + bytes.length, block, n);
    bytes.length = length;
  }
  if (ferror(stdin)) {
    zx_error("cannot read ZX input");
  }
  zx_load(r, bytes.data, bytes.length);
  free(bytes.data);
}

static int ends(const char *s, const char *suffix) {
  size_t a = strlen(s), b = strlen(suffix);
  return a >= b && !strcmp(s + a - b, suffix);
}

static void usage(void) {
  puts("usage: ziran update | install\n"
       "       ziran link PACKAGE DIRECTORY | unlink PACKAGE\n"
       "       ziran check SOURCE\n"
       "       ziran run SOURCE|IMAGE.zx [ARGUMENT...]\n"
       "       ziran build SOURCE|IMAGE.zx [--target zx|native|web] [-o PATH]\n"
       "         [--sdk-from SOURCE]\n"
       "       ziran inspect IMAGE.zx");
}

static const char *root(Driver *d, const char *executable) {
  const char *configured = getenv("ZIRAN_ROOT");
  if (configured) {
    return configured;
  }
  char *path = realpath(executable, NULL);
  if (!path) {
    zx_error("cannot resolve compiler location");
  }
  char *slash = strrchr(path, '/');
  if (slash) {
    *slash = 0;
  }
  slash = strrchr(path, '/');
  if (!slash || strcmp(slash, "/build")) {
    zx_error("compiler must be in ROOT/build");
  }
  *slash = 0;
  char *result = source_text(&d->arena, path, strlen(path));
  free(path);
  return result;
}

static void emit(Driver *d, const char *command, const char *output,
                 int functions_only) {
  if (output) {
    driver_directory(output);
  }
  FILE *out = output ? fopen(output, "wb") : stdout;
  if (!out) {
    zx_error("cannot open output %s", output);
  }
  setvbuf(out, NULL, _IOFBF, 1024 * 1024);
  if (!strcmp(command, "emit-native")) {
    compiler_emit_native(out, &d->runtime->program, functions_only);
  } else {
    CompilerImage image = compiler_image(&d->runtime->program, 0);
    if (fwrite(image.data, 1, image.length, out) != image.length) {
      zx_error("cannot write ZX output");
    }
    free(image.data);
  }
  if (ferror(out) || (output && fclose(out))) {
    zx_error("cannot finish compiler output");
  }
}

int main(int argc, char **argv) {
  if (argc < 2 || !strcmp(argv[1], "--help")) {
    usage();
    return 0;
  }
  if (!strcmp(argv[1], "update") || !strcmp(argv[1], "install") ||
      !strcmp(argv[1], "link") || !strcmp(argv[1], "unlink")) {
    return package_command(argc, argv);
  }
  if (argc < 3) {
    zx_error("missing source or ZX image");
  }
  const char *command = argv[1], *input = argv[2], *output = NULL, *target = "zx";
  const char *sdk_from = NULL;
  int functions_only = 0;
  int program_first = argc;
  for (int i = 3; i < argc; i++) {
    if (!strcmp(command, "run")) {
      program_first = i + !strcmp(argv[i], "--");
      break;
    }
    if (!strcmp(argv[i], "-o") && i + 1 < argc) {
      output = argv[++i];
    } else if (!strcmp(argv[i], "--target") && i + 1 < argc) {
      target = argv[++i];
    } else if (!strcmp(argv[i], "--sdk-from") && i + 1 < argc) {
      sdk_from = argv[++i];
    } else if (!strcmp(argv[i], "--functions-only")) {
      functions_only = 1;
    } else {
      zx_error("unknown compiler option %s", argv[i]);
    }
  }
  if (functions_only && strcmp(command, "emit-native")) {
    zx_error("--functions-only requires emit-native");
  }
  if (strcmp(command, "check") && strcmp(command, "run") && strcmp(command, "build") &&
      strcmp(command, "inspect") && strcmp(command, "source") &&
      strcmp(command, "encode") && strcmp(command, "emit-native") &&
      strcmp(command, "services")) {
    zx_error("unknown command %s", command);
  }
  if (!strcmp(command, "build") && strcmp(target, "zx") && strcmp(target, "native") &&
      strcmp(target, "web")) {
    zx_error("unsupported target %s", target);
  }
  ZxRuntime runtime = {0};
  Driver d = {.runtime = &runtime};
  d.root = root(&d, argv[0]);
  const char *sdk_input = sdk_from ? sdk_from : input;
  int package_fd = -1;
  if (strcmp(sdk_input, "-")) {
    char *path = realpath(sdk_input, NULL);
    if (!path && sdk_from) {
      zx_error("cannot find --sdk-from path: %s", sdk_input);
    }
    if (path) {
      struct stat status;
      if (stat(path, &status)) {
        zx_error("cannot read input: %s", sdk_input);
      }
      if (!S_ISDIR(status.st_mode)) {
        char *slash = strrchr(path, '/');
        slash[slash == path] = 0;
      }
      d.app_root = source_text(&d.arena, path, strlen(path));
      const char *project_root = package_find_root(&d.arena, path);
      if (project_root &&
          (sdk_from || !ends(input, ".zx") || strcmp(command, "inspect"))) {
        package_fd = package_guard(project_root, 0);
        d.sdk_lock = package_path(&d.arena, project_root, PACKAGE_LOCK);
        ZxRuntime package_runtime = {0};
        package_check(&package_runtime, &d.arena, project_root,
                      !strcmp(command, "build") || !strcmp(command, "run") ||
                          !strcmp(command, "services"));
        zx_dispose(&package_runtime);
      }
      free(path);
    }
  }
  char *cwd = getcwd(NULL, 0);
  if (!cwd) {
    zx_error("cannot read working directory");
  }
  if (output) {
    output = driver_path(&d, cwd, output);
  }
  free(cwd);
  char *public_types = NULL;
  size_t types_size = 0;
  if (!strcmp(command, "source") || (strcmp(input, "-") && !ends(input, ".zx"))) {
    FILE *declarations = NULL;
    if (!strcmp(command, "build") && !strcmp(target, "zx")) {
      declarations = open_memstream(&public_types, &types_size);
      if (!declarations) {
        zx_error("cannot allocate public type declarations");
      }
    }
    compiler_source(&runtime, input, declarations);
    if (declarations && fclose(declarations)) {
      zx_error("cannot finish public type declarations");
    }
  } else {
    load(&runtime, input);
  }
  if (!strcmp(command, "check")) {
    printf("%s: types and supported constructs verified\n", input);
  } else if (!strcmp(command, "inspect")) {
    driver_inspect(&d);
  } else if (!strcmp(command, "source") || !strcmp(command, "encode") ||
             !strcmp(command, "emit-native")) {
    emit(&d, command, output, functions_only);
  } else if (!strcmp(command, "services")) {
    if (strcmp(target, "android") || !output) {
      zx_error("services requires --target android -o BUILD_DIRECTORY");
    }
    driver_services(&d, target, driver_path(&d, output, "services.h"), 0);
  } else {
    const char *base = strrchr(input, '/');
    base = base ? base + 1 : input;
    char *name = source_text(&d.arena, base, strlen(base));
    char *dot = strrchr(name, '.');
    if (dot) {
      *dot = 0;
    }
    if (!output) {
      const char *extension = !strcmp(command, "run") || !strcmp(target, "zx") ? ".zx"
                              : !strcmp(target, "web")                         ? "-web"
                                                                               : "";
      char *filename = source_alloc(&d.arena, strlen(name) + strlen(extension) + 1);
      strcpy(filename, name);
      strcat(filename, extension);
      output = driver_path(&d, driver_path(&d, d.root, "build"), filename);
    }
    if (!strcmp(command, "run")) {
      driver_write_image(&runtime.program, output);
      if (driver_has_services(&d) || driver_has_natives(&d)) {
        const char *binary = driver_path(&d, driver_path(&d, d.root, "build"), name);
        driver_native(&d, binary);
        driver_argument(&d, binary);
      } else {
        const char *runner =
            runtime.program.view >= 0 ? "build/ziran-ui" : "build/ziran-run";
        driver_argument(&d, "make");
        driver_argument(&d, "-s");
        driver_argument(&d, "-C");
        driver_argument(&d, d.root);
        driver_argument(&d, runner);
        driver_run(&d);
        driver_argument(&d, driver_path(&d, d.root, runner));
        driver_argument(&d, output);
      }
      for (int i = program_first; i < argc; i++) {
        driver_argument(&d, argv[i]);
      }
      if (package_fd >= 0) {
        close(package_fd);
        package_fd = -1;
      }
      driver_run(&d);
    } else if (!strcmp(target, "native")) {
      driver_native(&d, output);
      puts(output);
    } else if (!strcmp(target, "web")) {
      driver_write_image(&runtime.program, driver_path(&d, output, "app.zx"));
      driver_argument(&d, "node");
      driver_argument(&d, driver_path(&d, d.root, "tools/web/build.ts"));
      driver_argument(&d, output);
      driver_argument(&d, driver_web_services(&d));
      driver_argument(&d, driver_web_natives(&d));
      driver_run(&d);
      puts(output);
    } else {
      driver_write_image(&runtime.program, output);
      driver_declarations(&d, output, public_types, types_size);
      puts(output);
    }
  }
  if (package_fd >= 0) {
    close(package_fd);
  }
  source_free(&d.arena);
  free(public_types);
  free(d.args);
  zx_dispose(&runtime);
  return 0;
}
