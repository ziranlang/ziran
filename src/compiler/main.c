#define _GNU_SOURCE
#include "../zx2c/emit.h"
#include "../zx/opcodes.h"
#include "providers.h"
#include "checkout.h"
#include "python/parser.h"
#include "packages.h"
#include "../platform/files.h"
#include "../platform/streams.h"
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static SourceOverlay *read_overlays(Arena *arena) {
  CompilerImage bytes = zx_read_stdin("source overlay");
  ZxRuntime parser = {0};
  ZxValue buffers = zx_json_parse(
      &parser, zx_utf8_bytes(&parser, (const char *)bytes.data, bytes.length), 0);
  free(bytes.data);
  if (buffers.type != ZX_OBJECT) {
    zx_error("--overlay-stdin expects a JSON object mapping absolute paths to text");
  }
  SourceOverlay *head = NULL;
  for (size_t i = 0; i < buffers.heap->length; i++) {
    char *path = package_string(&parser, arena, buffers.heap->keys[i], "source path");
    char *resolved = host_absolute(path) ? host_realpath(path) : NULL;
    if (!resolved) {
      zx_error("expected an existing absolute source path: %s", path);
    }
    SourceOverlay *item = source_alloc(arena, sizeof *item);
    item->path = source_text(arena, resolved, strlen(resolved));
    free(resolved);
    item->text =
        package_string(&parser, arena, buffers.heap->items[i], "source buffer");
    item->length = strlen(item->text);
    item->next = head;
    head = item;
  }
  zx_dispose(&parser);
  return head;
}

static CompilerImage read_image(Driver *d, const char *input) {
  if (!strcmp(input, "-")) {
    return zx_read_stdin("ZX");
  }
  CompilerImage bytes = {0};
  bytes.data = (unsigned char *)driver_read(d, input, &bytes.length);
  return bytes;
}

static int ends(const char *s, const char *suffix) {
  size_t a = strlen(s), b = strlen(suffix);
  return a >= b && !strcmp(s + a - b, suffix);
}

static int image_target(const char *target) {
  return !strcmp(target, "zx") || !strcmp(target, "zx03") || !strcmp(target, "zx02");
}

static void usage(void) {
  puts("ZX03 is the default ZX image format. Use --target zx02 for compatibility.\n"
       "usage: ziran update | install\n"
       "       ziran link PACKAGE DIRECTORY | unlink PACKAGE\n"
       "       ziran clean [DIRECTORY]\n"
       "       ziran check SOURCE\n"
       "       ziran bindings MODULE.c\n"
       "       ziran run [DIRECTORY|SOURCE|IMAGE.zx] [--] [ARGUMENT...]\n"
       "       ziran run --target zx|zx03|zx02 [DIRECTORY|SOURCE] [--] [ARGUMENT...]\n"
       "       ziran build IMAGE.zx --target aot -o FILE.so\n"
       "       ziran package SOURCE|IMAGE.zx -o DIRECTORY\n"
       "       ziran build SOURCE|IMAGE.zx [--target zx|zx03|zx02|native|web|windows] "
       "[-o "
       "PATH]\n"
       "         [--sdk-from SOURCE] [--overlay-stdin] [--external-packages]\n"
       "       ziran emit-native SOURCE|IMAGE.zx|- [-o FILE.c]\n"
       "         [--functions-only [--metadata-out NATIVE.zx]]\n"
       "       ziran inspect IMAGE.zx|- [--details] [--graph]\n"
       "       ziran inspect-html DOCUMENT.html|-");
}

static const char *root(Driver *d, const char *executable) {
  const char *configured = driver_environment(d, "ZIRAN_ROOT");
  if (configured) {
    return configured;
  }
  char *path = host_executable_path();
  (void)executable;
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

/* Builds every [entries] source of a project folder into the project's flat
   build folder as NAME.zx (or the NAME stem for other targets), running
   this compiler once per entry. */
static void build_entries(Driver *d, const char *folder, const char *target,
                          const char *executable) {
  char *project = host_realpath(folder);
  if (!project) {
    zx_error("cannot read input: %s", folder);
  }
  const char *root = source_text(&d->arena, project, strlen(project));
  free(project);
  ZxRuntime manifest_runtime = {0};
  ZxValue entries = package_build_entries(&manifest_runtime, &d->arena, root);
  const char *build = driver_path(d, root, "build");
  const char *extension = image_target(target) ? ".zx"
                          : (!strcmp(target, "windows")
#ifdef _WIN32
                             || !strcmp(target, "native")
#endif
                                 )
                              ? ".exe"
                              : "";
  for (size_t i = 0; i < entries.heap->length; i++) {
    const char *name = package_string(&manifest_runtime, &d->arena,
                                      entries.heap->keys[i], "entry name");
    const char *source = package_string(&manifest_runtime, &d->arena,
                                        entries.heap->items[i], "entry source");
    char *file = source_alloc(&d->arena, strlen(name) + strlen(extension) + 1);
    strcpy(file, name);
    strcat(file, extension);
    driver_argument(d, executable);
    driver_argument(d, "build");
    driver_argument(d, driver_path(d, root, source));
    driver_argument(d, "--target");
    driver_argument(d, target);
    driver_argument(d, "-o");
    driver_argument(d, driver_path(d, build, file));
    driver_run(d);
  }
  zx_dispose(&manifest_runtime);
}

static void emit(Driver *d, const char *command, const char *output, int functions_only,
                 int native_metadata, const char *metadata_output, int zx03,
                 CompilerImage input) {
  const ZxProgram *program = &d->runtime->program;
  int native = !strcmp(command, "emit-native");
  if (output) {
    driver_directory(output);
  }
  FILE *out = output ? host_fopen(output, "wb") : stdout;
  if (!out) {
    zx_error("cannot open output %s", output);
  }
  setvbuf(out, NULL, _IOFBF, 1024 * 1024);
  if (native) {
    FILE *metadata = NULL;
    if (metadata_output) {
      driver_directory(metadata_output);
      metadata = host_fopen(metadata_output, "wb");
      if (!metadata) {
        zx_error("cannot open output %s", metadata_output);
      }
    }
    zx2c_write(program, out, functions_only, metadata);
    if (metadata && fclose(metadata)) {
      zx_error("cannot finish %s", metadata_output);
    }
  } else {
    CompilerImage image = input.data ? input
                          : zx03     ? driver_encode_zx03(d)
                                     : compiler_image(program, native_metadata);
    if (fwrite(image.data, 1, image.length, out) != image.length) {
      zx_error("cannot write ZX output");
    }
    if (!input.data) {
      free(image.data);
    }
  }
  if (ferror(out) || (output && fclose(out))) {
    zx_error("cannot finish compiler output");
  }
}

#ifdef _WIN32
int ziran_main(int argc, char **argv) {
#else
int main(int argc, char **argv) {
#endif
  if (argc == 2 && !strcmp(argv[1], "--checkout-current")) {
    return checkout_current() ? 0 : 1;
  }
#ifndef _WIN32
  if (argc >= 3 && !strcmp(argv[1], "--checkout-run") && !strcmp(argv[2], "run")) {
    argv[1] = argv[0];
    argv++;
    argc--;
    checkout_run(argv);
  }
#endif
  if (argc < 2 || !strcmp(argv[1], "--help")) {
    usage();
    return 0;
  }
  if (!strcmp(argv[1], "update") || !strcmp(argv[1], "install") ||
      !strcmp(argv[1], "link") || !strcmp(argv[1], "unlink")) {
    return package_command(argc, argv);
  }
  if (!strcmp(argv[1], "inspect-html")) {
    if (argc != 3) {
      zx_error("usage: ziran inspect-html DOCUMENT.html|-");
    }
    if (!strcmp(argv[2], "-")) {
      CompilerImage bytes = zx_read_stdin("HTML");
      driver_inspect_html((const char *)bytes.data, bytes.length);
      free(bytes.data);
    } else {
      Driver d = {0};
      size_t length;
      const char *bytes = driver_read(&d, argv[2], &length);
      driver_inspect_html(bytes, length);
      source_free(&d.arena);
    }
    return 0;
  }
  if (!strcmp(argv[1], "clean")) {
    if (argc > 3) {
      zx_error("usage: ziran clean [DIRECTORY]");
    }
    char *project = host_realpath(argc == 3 ? argv[2] : ".");
    HostFileInfo status;
    if (!project || host_stat(project, 1, &status) || status.kind != HOST_DIRECTORY) {
      zx_error("clean requires an existing project directory");
    }
    Driver cleanup = {0};
    HostLock *guard = package_guard(project, 1);
    driver_remove_build(driver_path(&cleanup, project, "build"));
    const char *cache = package_project_cache(&cleanup.arena, project);
    driver_remove_build(driver_path(&cleanup, cache, "build"));
    driver_remove_build(driver_path(&cleanup, cache, "web-artifacts"));
    driver_remove_build(driver_path(&cleanup, cache, "compiler"));
    driver_remove_build(driver_path(&cleanup, cache, "zx2c"));
    host_unlock(guard);
    source_free(&cleanup.arena);
    free(project);
    return 0;
  }
  const char *command = argv[1];
  /* A run option is recognized only before the entry. Everything after
     the entry, including a literal --target, belongs to the application. */
  int entry = 2;
  const char *target = "zx";
  if (!strcmp(command, "run") && argc > 2 && !strcmp(argv[2], "--target")) {
    if (argc < 4 || !image_target(argv[3])) {
      zx_error("run --target requires zx, zx03 or zx02 before a source entry");
    }
    target = argv[3];
    entry = 4;
  }
  int run_here =
      !strcmp(command, "run") && (argc == entry || !strcmp(argv[entry], "--"));
  if (argc <= entry && !run_here) {
    zx_error("missing source or ZX image");
  }
  const char *input = run_here ? "." : argv[entry], *output = NULL;
  const char *sdk_from = NULL, *metadata_output = NULL;
  int external_packages = 0;
  int functions_only = 0, native_metadata = 0, overlay = 0;
  int graph = 0;
  ZxImageLayout layout = {0}, *details = NULL;
  int program_first = argc;
  for (int i = run_here ? entry : entry + 1; i < argc; i++) {
    if (!strcmp(command, "run")) {
      program_first = i + !strcmp(argv[i], "--");
      break;
    }
    if (!strcmp(argv[i], "-o") && i + 1 < argc) {
      output = argv[++i];
    } else if (!strcmp(argv[i], "--external-packages")) {
      external_packages = 1;
    } else if (!strcmp(argv[i], "--target") && i + 1 < argc) {
      target = argv[++i];
    } else if (!strcmp(argv[i], "--sdk-from") && i + 1 < argc) {
      sdk_from = argv[++i];
    } else if (!strcmp(argv[i], "--overlay-stdin")) {
      overlay = 1;
    } else if (!strcmp(argv[i], "--details") || !strcmp(argv[i], "--graph")) {
      if (strcmp(command, "inspect") || (strcmp(input, "-") && !ends(input, ".zx"))) {
        zx_error("%s requires inspect with a ZX image", argv[i]);
      }
      graph |= !strcmp(argv[i], "--graph");
      details = &layout;
    } else if (!strcmp(argv[i], "--functions-only")) {
      functions_only = 1;
    } else if (!strcmp(argv[i], "--native-metadata")) {
      native_metadata = 1;
    } else if (!strcmp(argv[i], "--metadata-out") && i + 1 < argc) {
      metadata_output = argv[++i];
    } else {
      zx_error("unknown compiler option %s", argv[i]);
    }
  }
  if (overlay &&
      (strcmp(command, "build") || !strcmp(input, "-") || ends(input, ".zx") ||
       (!image_target(target) && strcmp(target, "web")))) {
    zx_error("--overlay-stdin requires a source file and a ZX or web build");
  }
  if (external_packages && (strcmp(command, "build") || !image_target(target) ||
                            !strcmp(input, "-") || ends(input, ".zx"))) {
    zx_error("--external-packages requires a ZX library build from source");
  }
  if (functions_only && strcmp(command, "emit-native")) {
    zx_error("--functions-only requires emit-native");
  }
  if (native_metadata && strcmp(command, "encode")) {
    zx_error("--native-metadata requires encode");
  }
  if (metadata_output && !functions_only) {
    zx_error("--metadata-out requires emit-native --functions-only");
  }
  int bindings = !strcmp(command, "bindings");
  if (bindings && (argc != 3 || !ends(input, ".c"))) {
    zx_error("bindings requires a C module and writes declarations to stdout");
  }
  if (!bindings && strcmp(command, "check") && strcmp(command, "run") &&
      strcmp(command, "build") && strcmp(command, "inspect") &&
      strcmp(command, "source") && strcmp(command, "encode") &&
      strcmp(command, "emit-native") && strcmp(command, "services") &&
      strcmp(command, "package")) {
    zx_error("unknown command %s", command);
  }
  if (!strcmp(command, "package") && (!output || !strcmp(input, "-"))) {
    zx_error("package requires a source file or ZX image and -o DIRECTORY");
  }
  if (!strcmp(command, "build") && !image_target(target) && strcmp(target, "native") &&
      strcmp(target, "web") && strcmp(target, "windows") && strcmp(target, "aot")) {
    zx_error("unsupported target %s", target);
  }
  int aot = !strcmp(command, "build") && !strcmp(target, "aot");
  if (aot && (!ends(input, ".zx") || !output || !ends(output, ".so") ||
              host_same_file(input, output) > 0)) {
    zx_error("AOT requires a linked ZX03 image and a distinct .so output");
  }
  ZxRuntime runtime = {0};
  Driver d = {.runtime = &runtime};
  d.root = root(&d, argv[0]);
  HostFileInfo input_status;
  if (strcmp(input, "-") && !host_stat(input, 1, &input_status) &&
      input_status.kind == HOST_DIRECTORY) {
    if (!strcmp(command, "run")) {
      ZxRuntime manifest_runtime = {0};
      input = package_run_entry(&manifest_runtime, &d.arena, input);
      zx_dispose(&manifest_runtime);
    } else if (strcmp(command, "build")) {
      zx_error("%s is a folder; %s takes a source file or ZX image", input, command);
    } else {
      if (external_packages) {
        zx_error("--external-packages requires a single source entry");
      }
      if (overlay) {
        zx_error("--overlay-stdin requires a single source entry");
      }
      if (output || sdk_from) {
        zx_error("a project folder builds each entry into its build folder; -o and "
                 "--sdk-from take one source");
      }
      build_entries(&d, input, target, argv[0]);
      source_free(&d.arena);
      free(d.args);
      return 0;
    }
  }
  int source_input =
      !strcmp(command, "source") || (strcmp(input, "-") && !ends(input, ".zx"));
  int zx03 =
      source_input && !native_metadata && strcmp(target, "zx02") &&
      (!strcmp(command, "run") || !strcmp(command, "package") ||
       !strcmp(command, "source") || !strcmp(command, "encode") ||
       (!strcmp(command, "build") && (image_target(target) || !strcmp(target, "web"))));
  if ((!strcmp(command, "encode") || !strcmp(command, "source") ||
       !strcmp(command, "package")) &&
      !image_target(target)) {
    zx_error("unsupported image target %s", target);
  }
  const char *sdk_input = sdk_from ? sdk_from : input;
  HostLock *package_fd = NULL;
  if (strcmp(sdk_input, "-")) {
    char *path = host_realpath(sdk_input);
    if (!path && sdk_from) {
      zx_error("cannot find --sdk-from path: %s", sdk_input);
    }
    if (path) {
      HostFileInfo status;
      if (host_stat(path, 1, &status)) {
        zx_error("cannot read input: %s", sdk_input);
      }
      if (status.kind != HOST_DIRECTORY) {
        host_parent(path);
      }
      d.app_root = source_text(&d.arena, path, strlen(path));
      d.project_root = driver_project(&d, path);
      const char *project_root = package_find_root(&d.arena, path);
      if (project_root &&
          (sdk_from || !ends(input, ".zx") || strcmp(command, "inspect"))) {
        package_fd = package_guard(project_root, 0);
        d.sdk_lock = package_path(&d.arena, project_root, PACKAGE_LOCK);
        ZxRuntime package_runtime = {0};
        package_check(&package_runtime, &d.arena, project_root,
                      !strcmp(command, "build") || !strcmp(command, "run") ||
                          !strcmp(command, "services") || !strcmp(command, "package"));
        zx_dispose(&package_runtime);
      }
      free(path);
    }
  }
  char *cwd = host_realpath(".");
  if (!cwd) {
    zx_error("cannot read working directory");
  }
  if (output) {
    output = driver_path(&d, cwd, output);
  }
  free(cwd);
  CompilerImage image = {0};
  PythonScript script = {.compiler_root = d.root};
  SourceOverlay snapshot = {0};
#ifdef __linux__
  /* Cache direct runs of self-contained Python programs. The linker must
     see the exact bytes used for the key, even during concurrent edits. */
  if (!strcmp(command, "run") && zx03 && !overlay && !sdk_from && !d.sdk_lock &&
      ends(input, ".py")) {
    char *path = host_realpath(input);
    if (path && ends(path, ".py")) {
      snapshot.path = source_text(&d.arena, path, strlen(path));
      snapshot.text = driver_read(&d, path, &snapshot.length);
      script.source = (Source){snapshot.path, snapshot.text, snapshot.length, &d.arena};
      image = python_read_script(&script);
    }
    free(path);
  }
#endif
  char *public_types = NULL;
  size_t types_size = 0;
  int lua_source = ends(input, ".lua");
  if (image.data) {
    /* Standalone cache entries need no provider discovery or UI host.
       The runner verifies and decodes the image before executing it. */
    runtime.program.view = -1;
  } else if (source_input) {
    FILE *declarations = NULL;
    if (!lua_source && !strcmp(command, "build") && image_target(target)) {
      declarations = host_tmpfile();
      if (!declarations) {
        zx_error("cannot allocate public type declarations");
      }
    }
    SourceOverlay *buffers = overlay ? read_overlays(&d.arena) : NULL;
    if (script.source.path) {
      buffers = &snapshot;
    }
    compiler_source(&runtime, script.source.path ? script.source.path : input, d.root,
                    declarations, bindings ? stdout : NULL, buffers,
                    external_packages | (zx03 ? LINK_KEEP_INTERFACES : 0),
                    script.source.path ? &script : NULL);
    if (declarations && host_stream_finish(declarations, &public_types, &types_size)) {
      zx_error("cannot finish public type declarations");
    }
  } else if (aot || !strcmp(command, "run") || !strcmp(command, "package") ||
             (!strcmp(command, "build") &&
              (image_target(target) || !strcmp(target, "web"))) ||
             (!strcmp(command, "encode") && !native_metadata)) {
    image = read_image(&d, input);
    zx_load(&runtime, image.data, image.length);
    if ((!strcmp(target, "zx03") && memcmp(image.data, "ZX03", 4)) ||
        (!strcmp(target, "zx02") && memcmp(image.data, "ZX02", 4))) {
      zx_error("input image does not match --target %s", target);
    }
  } else if (details || !strcmp(input, "-")) {
    CompilerImage bytes = read_image(&d, input);
    zx_load_with_layout(&runtime, bytes.data, bytes.length, details);
    if (graph) {
      if (layout.revision != 3) {
        zx_error("--graph requires a ZX03 image");
      }
      image = bytes;
    } else if (!strcmp(input, "-")) {
      free(bytes.data);
    }
  } else {
    zx_load_file(&runtime, input);
  }
  if (bindings) {
    if (fflush(stdout) || ferror(stdout)) {
      zx_error("cannot write bindings");
    }
  } else if (!strcmp(command, "check")) {
    printf("%s: types and supported constructs verified\n", input);
  } else if (!strcmp(command, "inspect")) {
    driver_inspect(&d, details, graph ? image.data : NULL);
    if (graph && !strcmp(input, "-")) {
      free(image.data);
    }
    free(layout.module_offsets);
    free(layout.function_offsets);
    free(layout.resource_payloads);
  } else if (!strcmp(command, "source") || !strcmp(command, "encode") ||
             !strcmp(command, "emit-native")) {
    emit(&d, command, output, functions_only, native_metadata, metadata_output, zx03,
         image);
  } else if (!strcmp(command, "services")) {
    if (strcmp(target, "android") || !output) {
      zx_error("services requires --target android -o BUILD_DIRECTORY");
    }
    driver_services(&d, target, driver_path(&d, output, "services.h"), 0);
  } else if (!strcmp(command, "run")) {
    if (zx03 && !image.data) {
      image = driver_encode_zx03(&d);
      if (script.source.path && driver_standalone(&d)) {
        python_write_script(&script, image);
      }
    }
    driver_run_image(&d, input, image, argv + program_first, package_fd);
  } else if (!strcmp(command, "package")) {
    if (zx03) {
      image = driver_encode_zx03(&d);
      /* AOT bindings must use the same register layout as the packaged reader. */
      zx_dispose(&runtime);
      runtime = (ZxRuntime){0};
      zx_load(&runtime, image.data, image.length);
    }
    driver_package_host(&d, input, output, image);
  } else if (aot) {
    driver_aot(&d, output, image);
    puts(output);
  } else {
    const char *base = strrchr(input, '/');
    base = base ? base + 1 : input;
    char *name = source_text(&d.arena, base, strlen(base));
    char *dot = strrchr(name, '.');
    if (dot) {
      *dot = 0;
    }
    if (!output) {
      const char *extension = image_target(target) ? ".zx"
                              : (!strcmp(target, "windows")
#ifdef _WIN32
                                 || !strcmp(target, "native")
#endif
                                     )
                                  ? ".exe"
                                  : "";
      char *filename = source_alloc(&d.arena, strlen(name) + strlen(extension) + 1);
      strcpy(filename, name);
      strcat(filename, extension);
      output = driver_path(
          &d, driver_path(&d, d.project_root ? d.project_root : d.root, "build"),
          filename);
    }
    if (!strcmp(target, "native") || !strcmp(target, "windows")) {
      driver_native(&d, target, output);
      puts(output);
    } else if (!strcmp(target, "web")) {
      d.web_image = image.data ? image : driver_encode_zx03(&d);
      int status = driver_web(&d, output);
      /* File inputs are owned by the driver arena. */
      if (!image.data || !strcmp(input, "-")) {
        free(d.web_image.data);
      }
      if (status) {
        return status;
      }
      const char *inspect = driver_environment(&d, "ZIRAN_PREVIEW_INSPECT");
      if (inspect && !strcmp(inspect, "1")) {
        driver_inspect(&d, NULL, NULL);
      } else {
        puts(output);
      }
    } else {
      if (image.data) {
        emit(&d, "encode", output, 0, 0, NULL, 0, image);
      } else if (zx03) {
        driver_write_zx03(&d, output);
      } else {
        driver_write_image(&runtime.program, output);
      }
      if (!lua_source) {
        driver_declarations(&d, output, public_types, types_size);
      }
      puts(output);
    }
  }
  if (package_fd) {
    host_unlock(package_fd);
  }
  source_free(&d.arena);
  free(public_types);
  free(d.args);
  zx_dispose(&runtime);
  return 0;
}

#include "../platform/windows/entry.h"
