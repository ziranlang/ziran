#include "native_emit.h"
#include "providers.h"
#include "frontend.h"
#include "../zx/opcodes.h"
#include "../zx/sha256.h"
#include "packages.h"
#include "../platform/files.h"
#include "../platform/streams.h"
#include <sys/stat.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "../platform/compat.h"

static char *suffix(Driver *d, const char *file, const char *extension) {
  size_t a = strlen(file), b = strlen(extension);
  char *out = source_alloc(&d->arena, a + b + 1);
  memcpy(out, file, a);
  memcpy(out + a, extension, b);
  return out;
}

/* VS Code prepends its own tools to PATH. Key on the selected executables so
   the SDK and the editor can share a host when they use the same toolchain. */
static const char *preview_executable(Driver *d, const char *command) {
  char *resolved = host_find_program(command);
  if (!resolved) {
    return NULL;
  }
  const char *result = source_text(&d->arena, resolved, strlen(resolved));
  free(resolved);
  return result;
}

/* For editor previews, only the application image changes on most builds.
   Match the host choices made in tools/web/build.ts before reusing its output.
   Service adapters and async validation still go through the full web builder. */
static const char *preview_record(Driver *d, const char *output, const char *services,
                                  const char *natives, const char **host) {
  const char *preview = driver_environment(d, "ZIRAN_WEB_PREVIEW");
  if (!preview || (strcmp(preview, "1") && strcmp(preview, "prepare")) ||
      !host_absolute(output) || driver_environment(d, "ZIRAN_WEB_ASSETS") ||
      driver_environment(d, "ZIRAN_WEB_RUNNER")) {
    return NULL;
  }
  ZxProgram *p = &d->runtime->program;
  for (uint32_t i = 0; i < p->function_count; i++) {
    ZxFunction *fn = &p->functions[i];
    if (fn->result == ZX_RESULT_ASYNC) {
      return NULL;
    }
    for (uint32_t j = 0; j < fn->length; j++) {
      int op = fn->code[j].op;
      if (op == ZX_OP_SERVICE || op == ZX_OP_VALUE_SERVICE || op == ZX_OP_AWAIT) {
        return NULL;
      }
    }
  }
  ZxSha256 hash = zx_sha256_begin();
  const char *emcc = driver_environment(d, "EMCC");
  const char *compiler = preview_executable(d, emcc && *emcc ? emcc : "emcc");
  char *home = host_home();
  /* Keep the same default SDK location as emscriptenCompiler() in natives.ts. */
  if (!compiler && (!emcc || !*emcc) && home) {
    compiler =
        preview_executable(d, driver_path(d, home, "emsdk/upstream/emscripten/emcc"));
  }
  /* Separate SDK output directories so an explicit prepare always publishes
     the optimized archive next to the selected compiler. */
  const char *build = driver_environment(d, "BUILD_DIR");
  const char *inputs[] = {"preview-v5",
                          d->root,
                          driver_path(d, d->root, build && *build ? build : "build"),
                          services,
                          natives,
                          p->view >= 0 ? "view" : "command",
                          preview_executable(d, "node"),
                          compiler ? compiler : emcc,
                          driver_environment(d, "EMCC_CFLAGS"),
                          driver_environment(d, "EM_CONFIG"),
                          driver_environment(d, "EM_CACHE"),
                          home};
  for (size_t i = 0; i < sizeof inputs / sizeof *inputs; i++) {
    const char *value = inputs[i] ? inputs[i] : "";
    zx_sha256_update(&hash, value, strlen(value) + 1);
  }
  free(home);
  if (p->view >= 0) {
    /* Exporting a mounted service changes the browser entry point. */
    ZxModule *root = &p->modules[p->root];
    for (uint32_t i = 0; i < root->export_count; i++) {
      ZxValue name = p->strings[root->exports[i].name];
      zx_sha256_update(&hash, &name.heap->length, sizeof name.heap->length);
      zx_sha256_update(&hash, name.heap->text, name.heap->length * 2);
    }
  }
  char digest[65];
  zx_sha256_finish(hash, digest);
  const char *sdk = package_project_cache(&d->arena, d->root);
  *host =
      driver_path(d, driver_path(d, sdk, "web-artifacts"), suffix(d, digest, ".host"));
  zx_sha256_update(&hash, output, strlen(output) + 1);
  zx_sha256_finish(hash, digest);
  const char *project = d->project_root ? d->project_root : d->root;
  const char *cache = package_project_cache(&d->arena, project);
  return driver_path(d, driver_path(d, cache, "web-artifacts"),
                     suffix(d, digest, ".preview"));
}

/* Each row records the last change to an input or published host artifact.
   Require the end marker so an incomplete record can never validate a host. */
static int preview_rows(FILE *file) {
  char *line = NULL;
  size_t capacity = 0;
  int valid = 0, found = 0;
  ssize_t length;
  while ((length = getline(&line, &capacity, file)) > 0) {
    if (!strcmp(line, "end\n")) {
      valid = found;
      break;
    }
    long long changed, size;
    int offset = 0;
    HostFileInfo st;
    line[length - 1] = 0;
    if (sscanf(line, "%lld %lld %n", &changed, &size, &offset) != 2 ||
        !host_absolute(line + offset) || host_stat(line + offset, 1, &st) ||
        size != (long long)st.size || changed != st.changed_ns) {
      break;
    }
    found = 1;
  }
  free(line);
  return valid;
}

static int preview_current(const char *record) {
  FILE *file = host_fopen(record, "r");
  if (!file) {
    return 0;
  }
  int valid = preview_rows(file);
  fclose(file);
  return valid;
}

typedef struct {
  ZxValue plan;
  const char *rows, *payload;
  size_t length, size;
} EditorHost;

/* The SDK uses the same stat records and editor plan as the per-user cache.
   Read it directly on first Play, before starting a JS process or creating a
   second copy of the whole host in the user's cache. */
static int read_editor_pack(Driver *d, const char *host, EditorHost *editor) {
  const char *build = driver_environment(d, "BUILD_DIR");
  const char *directory = driver_path(d, d->root, build && *build ? build : "build");
  const char *path = driver_path(d, directory, "ziran-preview.pack");
  if (!package_exists(path)) {
    return 0;
  }
  size_t size;
  const char *key = strrchr(host, '/') + 1;
  size_t length = strlen(key);
  char *pack = driver_read(d, path, &size);
  if (size < length || memcmp(pack, key, length)) {
    return 0;
  }
  if (size < length + 64) {
    zx_error("incomplete preview SDK: %s", path);
  }
  char *body = pack + length + 64;
  size_t bytes = size - length - 64;
  char digest[65];
  ZxSha256 hash = zx_sha256_begin();
  zx_sha256_update(&hash, key, length);
  zx_sha256_update(&hash, body, bytes);
  zx_sha256_finish(hash, digest);
  if (memcmp(pack + length, digest, 64)) {
    zx_error("Preview SDK checksum mismatch: %s", path);
  }
  FILE *file = host_stream_input(body, bytes);
  if (!file) {
    zx_error("cannot read preview SDK: %s", path);
  }
  int valid = preview_rows(file);
  long start = ftell(file);
  fclose(file);
  if (!valid) {
    return 0;
  }
  if (start < 4 || (size_t)start >= bytes) {
    zx_error("invalid preview SDK record: %s", path);
  }
  /* Two JSON lines precede the payload. Only Node needs the second one. */
  const char *plan = body + start;
  const char *end = memchr(plan, '\n', bytes - start);
  const char *meta = end ? memchr(end + 1, '\n', pack + size - end - 1) : NULL;
  if (!meta) {
    zx_error("invalid preview SDK index: %s", path);
  }
  ZxRuntime *r = d->runtime;
  editor->plan = zx_json_parse(r, zx_utf8_bytes(r, plan, end - plan), 0);
  editor->rows = body;
  editor->length = start;
  editor->payload = meta + 1;
  editor->size = pack + size - editor->payload;
  return 1;
}

static void extract_editor_file(const EditorHost *editor, const char *range,
                                const char *path) {
  size_t offset, size;
  int mode, end = 0;
  if (sscanf(range, "%zu %zu %d%n", &offset, &size, &mode, &end) != 3 || range[end] ||
      mode < -1 || mode > 0777 || offset > editor->size ||
      size > editor->size - offset) {
    zx_error("invalid preview SDK range for %s", path);
  }
  FILE *out = host_fopen(path, "wb");
  if (!out || fwrite(editor->payload + offset, 1, size, out) != size || fclose(out)) {
    zx_error("cannot write preview artifact %s", path);
  }
  if (mode >= 0 && host_mode(path, mode)) {
    zx_error("cannot set preview artifact mode %s", path);
  }
}

/* Copy large runtime artifacts without retaining their contents in the driver arena. */
static void copy_preview_file(const char *from, const char *to, int preserve_mode) {
  if (host_copy(from, to, preserve_mode)) {
    zx_error("cannot copy %s to %s", from, to);
  }
}

/* Publish only finished records. A failed copy must leave no reusable record. */
static void write_preview_record(Driver *d, const char *path, const char *data,
                                 size_t length) {
  char *temporary = suffix(d, path, ".XXXXXX");
  FILE *file = host_temp_file(temporary);
  if (!file) {
    zx_error("cannot create preview record %s", path);
  }
  int written = fwrite(data, 1, length, file) == length;
  if (fclose(file) || !written || host_rename(temporary, path)) {
    host_unlink(temporary);
    zx_error("cannot publish preview record %s", path);
  }
}

static void write_web_image(Driver *d, const char *path) {
  driver_directory(path);
  FILE *out = host_fopen(path, "wb");
  CompilerImage image = d->web_image;
  if (!out || fwrite(image.data, 1, image.length, out) != image.length || fclose(out)) {
    zx_error("cannot write %s", path);
  }
}

/* The prepared host contains the editor's final filenames and rewritten text.
   Copy these bytes directly. Leave changes to the set of owned files to the
   web publisher, which also handles cleanup for arbitrary output stems. */
static int publish_editor_host(Driver *d, const char *output, const char *host,
                               const char *record, int current) {
  const char *slash = strrchr(output, '/');
  if (!slash || strcmp(slash + 1, "index") || strstr(output, "/../") ||
      strstr(output, "/./") || strstr(output, "//") || strchr(output, '\n')) {
    return 0;
  }
  const char *directory = source_text(&d->arena, output, slash - output);
  ZxRuntime *r = d->runtime;
  EditorHost editor = {0};
  if (current) {
    editor.plan = package_json(r, &d->arena, suffix(d, host, ".editor/files.json"));
    editor.rows = driver_read(d, suffix(d, host, ".preview"), &editor.length);
  } else if (!read_editor_pack(d, host, &editor)) {
    return 0;
  }
  ZxValue plan = editor.plan;
  ZxValue files = package_field(r, plan, "files");
  const char *manifest =
      package_string(r, &d->arena, package_field(r, plan, "manifest"), "web artifacts");
  char key[65];
  zx_sha256_hex(output, strlen(output), key);
  const char *cache = source_text(&d->arena, record, strrchr(record, '/') - record);
  const char *owned = driver_path(d, cache, suffix(d, key, ".json"));
  if (package_exists(owned) && strcmp(driver_read(d, owned, NULL), manifest)) {
    return 0;
  }
  if (files.type != ZX_OBJECT || !files.heap->length) {
    zx_error("invalid editor host plan for %s", host);
  }
  driver_directory(output);
  driver_directory(record);
  size_t length = editor.length;
  const char *rows = editor.rows;
  if (length < 4 || memcmp(rows + length - 4, "end\n", 4)) {
    zx_error("incomplete preview host record for %s", host);
  }
  char *contents = NULL;
  size_t size = 0;
  FILE *stamps = host_tmpfile();
  if (!stamps || fwrite(rows, 1, length - 4, stamps) != length - 4) {
    zx_error("cannot write preview record %s", record);
  }
  const char *raw = suffix(d, host, "/");
  for (size_t i = 0; i < files.heap->length; i++) {
    const char *name =
        package_string(r, &d->arena, files.heap->keys[i], "web artifact");
    const char *source =
        package_string(r, &d->arena, files.heap->items[i], "host file");
    if (strncmp(name, "index", 5) || strchr(name, '/') || strchr(name, '\n')) {
      zx_error("invalid editor artifact name: %s", name);
    }
    const char *path = driver_path(d, directory, name);
    /* The publisher copies the original mode for binaries and creates
       rewritten text with the current process's permissions. */
    if (editor.payload) {
      extract_editor_file(&editor, source, path);
    } else {
      copy_preview_file(source, path, !strncmp(source, raw, strlen(raw)));
    }
    HostFileInfo st;
    if (host_stat(path, 1, &st)) {
      zx_error("cannot inspect editor artifact %s", path);
    }
    fprintf(stamps, "%lld %lld %s\n", (long long)st.changed_ns, (long long)st.size,
            path);
  }
  write_web_image(d, suffix(d, output, "-web.zx"));
  if (fputs("end\n", stamps) == EOF || host_stream_finish(stamps, &contents, &size)) {
    zx_error("cannot finish preview record %s", record);
  }
  write_preview_record(d, owned, manifest, strlen(manifest));
  write_preview_record(d, record, contents, size);
  free(contents);
  return 1;
}

int driver_web(Driver *d, const char *output) {
  const char *services = driver_web_services(d);
  const char *natives = driver_web_natives(d);
  const ZxProgram *program = &d->runtime->program;
  int site = program->resource_count &&
             !strcmp(program->resources[program->resource_count - 1].mime,
                     "application/vnd.ziran.site+json");
  const char *host = NULL;
  const char *record =
      site ? NULL : preview_record(d, output, services, natives, &host);
  if (record && !strcmp(driver_environment(d, "ZIRAN_WEB_PREVIEW"), "1") &&
      preview_current(record)) {
    write_web_image(d, suffix(d, output, "-web.zx"));
    return 0;
  }
  /* Serialize publication and replacement of a given shared host. Other
     previews and builds with current output files need no lock. */
  HostLock *lock = NULL;
  int current = 0;
  if (host) {
    driver_directory(host);
    lock = host_lock(suffix(d, host, ".lock"), 0, 1);
    if (!lock) {
      zx_error("cannot lock web preview host %s", host);
    }
    int prepare = !strcmp(driver_environment(d, "ZIRAN_WEB_PREVIEW"), "prepare");
    /* An explicit SDK build upgrades an on-demand host to optimized Wasm. */
    current = preview_current(suffix(d, host, ".preview")) &&
              (!prepare || package_exists(suffix(d, host, ".editor/optimized")));
    if (prepare ? current : publish_editor_host(d, output, host, record, current)) {
      host_unlock(lock);
      return 0;
    }
  }
  const char *scratch = driver_build_scratch(d);
  write_web_image(d, driver_path(d, scratch, "app.zx"));
  if (site) {
    Arena arena = {0};
    ZxProgram scripts = frontend_website_scripts(&arena, d->runtime);
    if (scripts.module_count) {
      driver_write_image(&scripts, driver_path(d, scratch, "scripts.zx"));
    }
    source_free(&arena);
  }
  driver_argument(d, "node");
  driver_argument(d, driver_path(d, d->root, "tools/web/publish.mjs"));
  driver_argument(d, scratch);
  driver_argument(d, output);
  driver_argument(d, services);
  driver_argument(d, natives);
  if (record) {
    driver_argument(d, record);
    driver_argument(d, host);
    if (current) {
      driver_argument(d, "current");
    }
  }
  int status = driver_run_status(d);
  if (lock) {
    host_unlock(lock);
  }
  driver_remove_build(scratch);
  return status;
}

void driver_package_flags(Driver *d, char *flags) {
  char *save;
  for (char *word = strtok_r(flags, " \t\r\n", &save); word;
       word = strtok_r(NULL, " \t\r\n", &save)) {
    driver_argument(d, word);
    /* Keep non-system dependencies discoverable when the linker output runs. */
    if (!d->windows && !strncmp(word, "-L/", 3)) {
      driver_argument(d, "-Xlinker");
      driver_argument(d, "-rpath");
      driver_argument(d, "-Xlinker");
      driver_argument(d, word + 2);
    }
  }
}

/* Header and library folders that Windows providers name in their descriptors. */
void driver_search_paths(Driver *d, Driver *compile, Driver *link) {
  ZxValue lists[] = {d->include_paths, d->library_paths};
  for (size_t i = 0; i < 2; i++) {
    for (size_t k = 0; lists[i].type == ZX_ARRAY && k < lists[i].heap->length; k++) {
      char *bytes = zx_to_utf8(d->runtime, lists[i].heap->items[k]);
      char *path = source_text(&d->arena, bytes, strlen(bytes));
      free(bytes);
      driver_argument(i ? link : compile, i ? "-L" : "-I");
      driver_argument(i ? link : compile, path);
    }
  }
}

static void packages(Driver *d, const char *const *names) {
  Driver pkg = {.root = d->root, .runtime = d->runtime};
  driver_argument(&pkg, "pkg-config");
  driver_argument(&pkg, "--cflags");
  driver_argument(&pkg, "--libs");
  for (size_t i = 0; names[i]; i++) {
    driver_argument(&pkg, names[i]);
  }
  char *text = driver_capture(&pkg), *copy = source_text(&d->arena, text, strlen(text));
  source_free(&pkg.arena);
  free(pkg.args);
  driver_package_flags(d, copy);
}

void driver_ui_core_sources(Driver *d, ZxValue sources) {
  static const char *const ui[] = {"src/zx/ui/host.c",
                                   "src/zx/ui/properties.c",
                                   "src/zx/scene3d_values.c",
                                   "src/zx/ui/tree.c",
                                   "src/zx/ui/input.c",
                                   "src/zx/ui/controls.c",
                                   "src/zx/ui/click.c",
                                   "src/zx/ui/pointer.c",
                                   "src/zx/ui/hover.c",
                                   "src/zx/ui/view.c",
                                   "src/zx/ui/motion.c",
                                   "src/zx/events.c",
                                   "src/zx/frames.c",
                                   "src/zx/styles.c",
                                   "src/ui/text_input.c",
                                   "src/ui/text_layout.c",
                                   "src/ui/masks.c",
                                   "src/ui/select.c",
                                   "src/ui/choice.c",
                                   "src/ui/range.c",
                                   "src/ui/fields.c",
                                   "src/ui/range_values.c",
                                   "src/ui/gauge.c",
                                   "src/ui/labels.c",
                                   "src/ui/scroll.c",
                                   "src/ui/bounds.c",
                                   "src/ui/dialog.c",
                                   "src/ui/popover.c",
                                   "src/ui/tree.c",
                                   "src/ui/pointer.c",
                                   "src/ui/svg.c",
                                   "src/ui/svg_path.c",
                                   "src/ui/scene3d.c",
                                   "src/ui/scene3d_layout.c",
                                   "src/ui/scene3d_geometry.c",
                                   "src/ui/scene3d_math.c",
                                   "src/ui/scene3d_color.c",
                                   "src/ui/layout/box.c",
                                   "src/ui/layout/scene.c",
                                   "src/ui/layout/text.c",
                                   "src/ui/layout/flex.c",
                                   "src/ui/layout/flex_column.c",
                                   "src/ui/layout/grid.c",
                                   "src/ui/layout/scroll.c",
                                   "src/ui/layout/overlays.c",
                                   "src/ui/layout/controls.c",
                                   "src/ui/layout/images.c",
                                   "src/ui/layout/node.c",
                                   "src/ui/layout/transform.c",
                                   "src/accessibility.c",
                                   "src/ui/damage.c",
                                   "src/ui/css/stylesheet.c",
                                   "src/ui/css/computed.c",
                                   "src/ui/css/selectors.c",
                                   "src/ui/css/values.c",
                                   "src/ui/css/numeric.c",
                                   "src/ui/css/syntax.c",
                                   "src/ui/css/logical.c",
                                   "src/ui/css/color.c",
                                   "src/ui/css/supports.c",
                                   "src/ui/css/gradient.c",
                                   "src/ui/css/grid.c",
                                   "src/ui/css/grid_values.c",
                                   "src/ui/css/tree_selectors.c",
                                   "src/ui/css/border.c",
                                   "src/ui/css/corner.c",
                                   "src/ui/css/background.c",
                                   "src/ui/css/font.c",
                                   "src/ui/css/outline.c",
                                   "src/ui/css/shadow_values.c",
                                   "src/ui/css/text_decoration.c",
                                   "src/ui/css/declarations.c",
                                   "src/ui/css/typography.c",
                                   "src/ui/css/shadows.c",
                                   "src/ui/css/media.c",
                                   "src/ui/css/motion.c",
                                   "src/ui/css/motion_spec.c",
                                   "src/ui/css/motion_values.c",
                                   NULL};
  for (size_t i = 0; ui[i]; i++) {
    char *path = driver_path(d, d->root, ui[i]);
    if (sources.type == ZX_ARRAY) {
      zx_set(d->runtime, sources, zx_number(sources.heap->length),
             zx_utf8(d->runtime, path));
    } else {
      driver_argument(d, path);
    }
  }
}

void driver_ui_sources(Driver *d) {
  driver_ui_core_sources(d, zx_void());
  /* React's native document provider uses the renderer's script-free parser. */
  static const char *const html[] = {"src/ui/html/attributes.c",
                                     "src/ui/html/reflection.c",
                                     "src/ui/html/document.c",
                                     "src/ui/html/storage.c",
                                     "src/ui/html/tokenizer.c",
                                     "src/ui/html/references.c",
                                     NULL};
  for (size_t i = 0; html[i]; i++) {
    driver_argument(d, driver_path(d, d->root, html[i]));
  }
  driver_argument(d, driver_path(d, d->root, "src/platform/posix/zx_data.c"));
  driver_argument(d, driver_path(d, d->root, "src/platform/posix/data.c"));
}

void driver_ui_libraries(Driver *d, Driver *link) {
  driver_argument(link, "-lsqlite3");
  const char *sqlite = driver_environment(d, "SQLITE_HOME");
  if (!sqlite && driver_environment(d, "HOME")) {
    sqlite = driver_path(d, driver_environment(d, "HOME"), ".local/sqlite3");
  }
  if (sqlite && !access(driver_path(d, sqlite, "lib/libsqlite3.so"), R_OK)) {
    driver_argument(d, "-I");
    driver_argument(d, driver_path(d, sqlite, "include"));
    driver_argument(link, "-L");
    driver_argument(link, driver_path(d, sqlite, "lib"));
    driver_argument(link, suffix(d, "-Wl,-rpath,", driver_path(d, sqlite, "lib")));
  }
}

void driver_native(Driver *d, const char *target, const char *output,
                   CompilerImage image) {
  d->windows = !strcmp(target, "windows");
#ifdef _WIN32
  int native_target = !strcmp(target, "native");
  if (!strcmp(target, "native")) {
    d->windows = 1;
    target = "windows";
  }
#endif
  ZxProgram *p = &d->runtime->program;
  driver_directory(output);
  const char *scratch = driver_build_scratch(d);
  const char *source = driver_path(d, scratch, "app.ll");
  const char *object = driver_path(d, scratch, "app.o");
  FILE *out = zx_open_output(NULL, source);
  compiler_llvm(out, p, image, 0, d->app_root ? d->app_root : "", NULL, NULL);
  zx_finish_output(out);
  const char *clang = driver_environment(d, "ZIRAN_CLANG");
  driver_argument(d, clang && *clang ? clang : "clang");
  if (d->windows) {
    driver_argument(d, "--target=x86_64-w64-windows-gnu");
  }
  driver_argument(d, "-Wno-override-module");
  driver_argument(d, "-O2");
  driver_argument(d, "-c");
  driver_argument(d, source);
  driver_argument(d, "-o");
  driver_argument(d, object);
  driver_run(d);
#ifdef _WIN32
  const char *cc = driver_environment(d, native_target ? "CC" : "ZIRAN_WINDOWS_CC");
  if (!cc || !*cc) {
    cc = driver_environment(d, "CC");
  }
  driver_argument(d, cc && *cc ? cc : "gcc.exe");
#else
  const char *cc = driver_environment(d, d->windows ? "ZIRAN_WINDOWS_CC" : "CC");
  driver_argument(d, cc && *cc ? cc : d->windows ? "x86_64-w64-mingw32-gcc" : "cc");
#endif
  if (d->windows) {
    driver_argument(d, "-mcrtdll=ucrt");
    driver_argument(d, "-DWIN32_LEAN_AND_MEAN");
  }
  static const char *const flags[] = {"-std=gnu11",     "-O2", "-Wall", "-Wextra",
                                      "-DZIRAN_NATIVE", NULL};
  for (size_t i = 0; flags[i]; i++) {
    driver_argument(d, flags[i]);
  }
  const char *counts = driver_environment(d, "ZIRAN_NATIVE_COUNTS");
  if (counts) {
    if (driver_environment(d, "ZIRAN_NATIVE_PROFILE")) {
      zx_error("ZIRAN_NATIVE_COUNTS and ZIRAN_NATIVE_PROFILE cannot be combined");
    }
    if (strcmp(counts, "1")) {
      zx_error("ZIRAN_NATIVE_COUNTS must be 1 when set");
    }
    driver_argument(d, "-DZIRAN_NATIVE_COUNTS");
  }
  driver_argument(d, "-I");
  driver_argument(d, driver_path(d, d->root, "src"));
  driver_argument(d, object);
  if (p->view >= 0) {
    driver_argument(d, "-DZIRAN_APP_UI");
  }
  driver_argument(d, driver_path(d, d->root, "src/zx/compiled.c"));
  driver_argument(d, driver_path(d, d->root, "src/zx/compiled_main.c"));
  static const char *const core[] = {"src/zx/value.c",
                                     "src/zx/native.c",
                                     "src/zx/table.c",
                                     "src/zx/lua.c",
                                     "src/zx/protect.c",
                                     "src/zx/frontend.c",
                                     "src/zx/number.c",
                                     "src/zx/load.c",
                                     "src/zx/json.c",
                                     "src/zx/resources.c",
                                     "src/zx/verified.c",
                                     "src/zx/execute.c",
                                     "src/zx/apps.c",
                                     "src/zx/async.c",
                                     "src/zx/fiber.c",
                                     "src/zx/context.c",
                                     "src/pcre2.c",
                                     NULL};
  for (size_t i = 0; core[i]; i++) {
    driver_argument(d, driver_path(d, d->root, core[i]));
  }
  driver_argument(d, driver_path(d, d->root,
                                 d->windows ? "src/platform/windows/host.c"
                                            : "src/platform/posix/host.c"));
  int ui_service = driver_services(d, target, driver_path(d, scratch, "services.h"), 1);
  int ui_host = p->view >= 0 || ui_service || driver_native_ui_host(d, target);
  if (ui_host) {
    driver_ui_sources(d);
  }
  if (p->view >= 0 || ui_service) {
    unsigned features = compiler_ui_features(p);
    if (d->windows) {
      static const char *const windows_ui[] = {"src/platform/windows/window.c",
                                               "src/platform/windows/clipboard.c",
                                               "src/platform/windows/gpu.c",
                                               "src/platform/windows/gpu_view.c",
                                               "src/platform/windows/fonts.c",
                                               "src/platform/windows/gpu_text.c",
                                               "src/platform/windows/gpu_capture.c",
                                               "src/platform/windows/images.c",
                                               "src/platform/gpu/scene.c",
                                               "src/platform/gpu/renderer.c",
                                               "src/platform/gpu/three_snapshot.c",
                                               "src/runtime/threading.c",
                                               NULL};
      for (size_t i = 0; windows_ui[i]; i++) {
        driver_argument(d, driver_path(d, d->root, windows_ui[i]));
      }
      if (features & (COMPILER_UI_AVIF | COMPILER_UI_3D)) {
        zx_error("the Windows target does not yet provide the AVIF or 3D UI "
                 "providers");
      }
      driver_argument(d, "-lEGL");
      driver_argument(d, "-lGLESv2");
      driver_argument(d, "-lshell32");
      driver_argument(d, "-limm32");
      driver_argument(d, "-lsqlite3");
      driver_argument(d, "-ld2d1");
      driver_argument(d, "-lwindowscodecs");
      driver_argument(d, "-lole32");
    } else {
      static const char *const x11[] = {"src/platform/x11/text.c",
                                        "src/platform/x11/text_field.c",
                                        "src/platform/x11/platform.c",
                                        "src/platform/x11/clipboard.c",
                                        "src/platform/x11/gpu.c",
                                        "src/platform/x11/gpu_view.c",
                                        "src/platform/x11/gpu_capture.c",
                                        "src/platform/x11/gpu_text.c",
                                        "src/platform/gpu/scene.c",
                                        "src/platform/gpu/renderer.c",
                                        "src/platform/gpu/three_snapshot.c",
                                        "src/runtime/threading.c",
                                        NULL};
      for (size_t i = 0; x11[i]; i++) {
        driver_argument(d, driver_path(d, d->root, x11[i]));
      }
      static const char *const required[] = {"xft",   "xrender", "xrandr", "pangocairo",
                                             "cairo", "egl",     "glesv2", NULL};
      packages(d, required);
      if (features & COMPILER_UI_SVG) {
        driver_argument(d, "-DZIRAN_APP_SVG");
        driver_argument(d, driver_path(d, d->root, "modules/graphics/cairo_x11.c"));
      }
      if (features & COMPILER_UI_3D) {
        driver_argument(d, "-DZIRAN_APP_3D");
        driver_argument(d, driver_path(d, d->root, "modules/three/renderer.c"));
        driver_argument(d, driver_path(d, d->root, "modules/three/x11.c"));
        driver_argument(d, driver_path(d, d->root, "modules/three/surface.c"));
      }
      if (features & COMPILER_UI_IMAGES) {
        driver_argument(d, "-DZIRAN_APP_IMAGES");
        driver_argument(d, driver_path(d, d->root, "src/platform/x11/images.c"));
        static const char *const codecs[] = {"libpng", "libwebp", "gdk-pixbuf-2.0",
                                             NULL};
        packages(d, codecs);
      }
      if (features & COMPILER_UI_AVIF) {
        driver_argument(d, "-DZIRAN_APP_AVIF");
        /* The explicit decoder provider already links its own copy. */
        if (!compiler_uses_native(p, "avif.decode")) {
          driver_argument(d, driver_path(d, d->root, "modules/avif/decode.c"));
        }
        driver_argument(d, driver_path(d, d->root, "modules/avif/x11.c"));
        static const char *const avif[] = {"libavif", NULL};
        packages(d, avif);
      }
      driver_argument(d, "-lX11");
      driver_argument(d, "-lfontconfig");
      driver_argument(d, "-lpthread");
    }
  }
  if (ui_host && !d->windows) {
    driver_ui_libraries(d, d);
  }
  driver_search_paths(d, d, d);
  if (d->windows) {
    driver_argument(d, "-lbcrypt");
    ZxValue libraries = d->windows_libraries;
    for (size_t i = 0; libraries.type == ZX_ARRAY && i < libraries.heap->length; i++) {
      const char *name = zx_to_utf8(d->runtime, libraries.heap->items[i]);
      driver_argument(d, suffix(d, "-l", name));
    }
    libraries = d->link_flags;
    for (size_t i = 0; libraries.type == ZX_ARRAY && i < libraries.heap->length; i++) {
      char *flag = zx_to_utf8(d->runtime, libraries.heap->items[i]);
      driver_argument(d, source_text(&d->arena, flag, strlen(flag)));
      free(flag);
    }
    if (d->windowed) {
      driver_argument(d, "-mwindows");
    }
  }
  driver_argument(d, "-lm");
  driver_argument(d, "-o");
  const char *executable = driver_path(d, scratch, d->windows ? "app.exe" : "app");
  driver_argument(d, executable);
  driver_run(d);
  /* Link in the build cache, then publish through the UTF-8 host interface.
   * External linkers need not understand the destination's path encoding,
   * and a failed link must leave the previous executable intact. */
  char *temporary = suffix(d, output, ".XXXXXX");
  FILE *published = host_temp_file(temporary);
  if (!published) {
    zx_error("cannot create executable %s", output);
  }
  int closed = fclose(published);
  if (closed || host_copy(executable, temporary, 1) || host_rename(temporary, output)) {
    host_unlink(temporary);
    zx_error("cannot publish executable %s", output);
  }
  driver_remove_build(scratch);
}
