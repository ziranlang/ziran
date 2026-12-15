#include "../zx/host_bindings.h"
#include "../zx/json.h"
#include "../zx/opcodes.h"
#include "providers.h"
#include "packages.h"
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

/* A native name such as love.graphics.rectangle belongs to the module named by
   its first segment. That module's native.json lists the C sources, packages
   and registration function linked into programs that use any of its natives. */

static ZxValue get(Driver *d, ZxValue object, const char *name) {
  return zx_get(d->runtime, object, zx_utf8(d->runtime, name));
}

static char *text(Driver *d, ZxValue value, const char *what) {
  if (value.type != ZX_STRING) {
    zx_error("native descriptor requires a string for %s", what);
  }
  size_t length;
  char *bytes = zx_to_utf8_bytes(d->runtime, value, &length);
  if (memchr(bytes, 0, length)) {
    zx_error("unexpected null byte in a native descriptor");
  }
  char *result = source_text(&d->arena, bytes, length);
  free(bytes);
  return result;
}

static int c_identifier(const char *name) {
  if (!isalpha((unsigned char)name[0]) && name[0] != '_') {
    return 0;
  }
  for (size_t i = 1; name[i]; i++) {
    if (!isalnum((unsigned char)name[i]) && name[i] != '_') {
      return 0;
    }
  }
  return 1;
}

static int android_window_binding(const ZxHeap *name) {
  return (name->length == sizeof u"window.tilt" / 2 - 1 &&
          !memcmp(name->text, u"window.tilt", name->length * 2)) ||
         (name->length == sizeof u"window.accessibilityEnabled" / 2 - 1 &&
          !memcmp(name->text, u"window.accessibilityEnabled", name->length * 2)) ||
         (name->length == sizeof u"window.pictureInPictureAvailable" / 2 - 1 &&
          !memcmp(name->text, u"window.pictureInPictureAvailable", name->length * 2)) ||
         (name->length == sizeof u"window.pictureInPicture" / 2 - 1 &&
          !memcmp(name->text, u"window.pictureInPicture", name->length * 2)) ||
         (name->length == sizeof u"window.enterPictureInPicture" / 2 - 1 &&
          !memcmp(name->text, u"window.enterPictureInPicture", name->length * 2)) ||
         (name->length == sizeof u"window.backgroundPlayback" / 2 - 1 &&
          !memcmp(name->text, u"window.backgroundPlayback", name->length * 2));
}

static void collect_module_names(Driver *d, ZxValue names, const ZxProgram *p,
                                 int include_guests, unsigned depth) {
  for (uint32_t i = 0; i < p->function_count; i++) {
    for (uint32_t j = 0; j < p->functions[i].length; j++) {
      ZxInstruction *op = &p->functions[i].code[j];
      if (op->op != ZX_OP_NATIVE) {
        continue;
      }
      ZxValue binding = p->strings[op->args[1]];
      if (depth && !zx_guest_native_allowed(binding)) {
        continue;
      }
      ZxHeap *name = binding.heap;
      if (zx_host_binding(name)) {
        continue;
      }
      /* The Android host provides these bindings directly to applications. */
      if (android_window_binding(name)) {
        continue;
      }
      size_t length = 0;
      while (length < name->length && name->text[length] != '.') {
        length++;
      }
      int seen = 0;
      for (size_t k = 0; k < names.heap->length && !seen; k++) {
        ZxHeap *old = names.heap->items[k].heap;
        seen = old->length == length && !memcmp(old->text, name->text, length * 2);
      }
      if (!seen) {
        ZxValue module = zx_string(d->runtime, name->text, length);
        zx_method(d->runtime, names, zx_utf8(d->runtime, "push"), &module, 1);
      }
    }
  }
  if (!include_guests) {
    return;
  }
  for (uint32_t i = 0; i < p->resource_count; i++) {
    const ZxResource *resource = &p->resources[i];
    if (strcmp(resource->mime, "application/vnd.ziran.zx")) {
      continue;
    }
    if (depth >= 8 || resource->length > 16u * 1024u * 1024u) {
      zx_error("embedded ZX image exceeds build limits");
    }
    ZxRuntime child = {0};
    zx_load(&child, resource->bytes, resource->length);
    zx_raise_runtime(d->runtime);
    collect_module_names(d, names, &child.program, 1, depth + 1);
    zx_dispose(&child);
    zx_raise_runtime(d->runtime);
  }
}

static ZxValue module_names(Driver *d, int include_guests) {
  ZxValue names = zx_array(d->runtime, NULL, 0);
  collect_module_names(d, names, &d->runtime->program, include_guests, 0);
  return names;
}

/* The program references NAME when some NATIVE opcode carries it, which is
   how the Lua frontend marks chunks that use the loading functions. */
static int references_native(Driver *d, const char *name) {
  ZxProgram *p = &d->runtime->program;
  ZxValue wanted = zx_utf8(d->runtime, name);
  for (uint32_t i = 0; i < p->function_count; i++) {
    for (uint32_t j = 0; j < p->functions[i].length; j++) {
      ZxInstruction *op = &p->functions[i].code[j];
      if (op->op != ZX_OP_NATIVE) {
        continue;
      }
      ZxHeap *heap = p->strings[op->args[1]].heap;
      if (heap->length == wanted.heap->length &&
          !memcmp(heap->text, wanted.heap->text, heap->length * 2)) {
        return 1;
      }
    }
  }
  return 0;
}

int driver_has_natives(Driver *d) {
  return module_names(d, 1).heap->length > 0;
}

static char *module_directory(Driver *d, ZxValue lock, const char *name,
                              const char **identity) {
  if (!package_component(name, strlen(name))) {
    zx_error("invalid native module name: %s", name);
  }
  char *directory = driver_locked_host(d, lock, name, "native", identity);
  if (directory) {
    return directory;
  }
  if (d->app_root) {
    char *local = host_realpath(d->app_root);
    if (local) {
      const char *leaf = strrchr(local, '/');
      if (leaf && !strcmp(leaf + 1, name) &&
          host_readable(driver_path(d, local, "native.json"))) {
        char *directory = source_text(&d->arena, local, strlen(local));
        free(local);
        return directory;
      }
      free(local);
    }
  }
  char *core = driver_path(d, driver_path(d, d->root, "src/zx"), name);
  if (host_readable(driver_path(d, core, "native.json"))) {
    return core;
  }
  if (d->sdk_lock) {
    zx_error("native module %s is missing from the project packages; add its provider "
             "and run ziran update",
             name);
  }
  return driver_path(d, driver_path(d, d->root, "modules"), name);
}

static char *module_source(Driver *d, const char *directory, const char *value) {
  char *candidate = driver_path(d, directory, value);
  char *resolved = host_realpath(candidate);
  size_t prefix = strlen(directory);
  HostFileInfo status;
  int within =
      resolved && !strncmp(resolved, directory, prefix) && resolved[prefix] == '/';
  /* The built-in Lua module resolves its frontend from the one canonical
     src/compiler/lua implementation; every other provider stays confined
     to its own directory. */
  char *core = driver_path(d, d->root, "src/zx/lua");
  char *frontend = driver_path(d, d->root, "src/compiler/lua");
  char *canonical = host_realpath(frontend);
  size_t edge = canonical ? strlen(canonical) : 0;
  char *encoder = host_realpath(driver_path(d, d->root, "src/compiler/image.c"));
  char *fiber = host_realpath(driver_path(d, d->root, "src/zx/fiber.c"));
  int builtin =
      !strcmp(directory, core) && resolved &&
      ((canonical && !strncmp(resolved, canonical, edge) && resolved[edge] == '/') ||
       (encoder && !strcmp(resolved, encoder)) || (fiber && !strcmp(resolved, fiber)));
  free(fiber);
  free(encoder);
  free(canonical);
  if (!resolved || (!within && !builtin) || host_stat(resolved, 1, &status) ||
      status.kind != HOST_FILE) {
    zx_error("invalid native module source: %s", candidate);
  }
  char *file = source_text(&d->arena, resolved, strlen(resolved));
  free(resolved);
  return file;
}

static void push(Driver *d, ZxValue list, ZxValue value) {
  zx_method(d->runtime, list, zx_utf8(d->runtime, "push"), &value, 1);
}

/* Dependency resolution, service discovery and code generation all use the
   same verified provider within this invocation and project lock. */
typedef struct NativeDescriptor {
  const char *name, *identity;
  char *directory;
  ZxValue descriptor;
  struct NativeDescriptor *next;
} NativeDescriptor;

static NativeDescriptor *native_descriptor(Driver *d, ZxValue lock, const char *name) {
  for (NativeDescriptor *item = d->native_descriptors; item; item = item->next) {
    if (!strcmp(item->name, name)) {
      return item;
    }
  }
  const char *identity = NULL;
  char *directory = module_directory(d, lock, name, &identity);
  char *manifest = driver_path(d, directory, "native.json");
  if (!host_readable(manifest)) {
    zx_error("native module %s has no descriptor: %s", name, manifest);
  }
  size_t length;
  char *bytes = driver_read(d, manifest, &length);
  ZxValue descriptor =
      zx_json_parse(d->runtime, zx_utf8_bytes(d->runtime, bytes, length), 0);
  if (descriptor.type != ZX_OBJECT) {
    zx_error("invalid native descriptor: %s", manifest);
  }
  NativeDescriptor *item = source_alloc(&d->arena, sizeof *item);
  *item =
      (NativeDescriptor){name, identity, directory, descriptor, d->native_descriptors};
  d->native_descriptors = item;
  return item;
}

static int listed(ZxValue names, ZxValue name) {
  for (size_t i = 0; i < names.heap->length; i++) {
    if (zx_lua_raw_equal(names.heap->items[i], name)) {
      return 1;
    }
  }
  return 0;
}

void driver_system_libraries(Driver *d, const char *target, ZxValue provider,
                             const char *name, const char *manifest) {
  ZxValue list = get(d, provider, "libraries");
  if (list.type == ZX_VOID) {
    return;
  }
  int android = !strcmp(target, "android");
  if (!android && strcmp(target, "windows")) {
    zx_error("%s declares system libraries outside an android or windows provider",
             manifest);
  }
  if (list.type != ZX_ARRAY) {
    zx_error("invalid system library list in %s", manifest);
  }
  ZxValue *libraries = android ? &d->android_libraries : &d->windows_libraries;
  if (libraries->type != ZX_ARRAY) {
    *libraries = zx_array(d->runtime, NULL, 0);
  }
  for (size_t k = 0; k < list.heap->length; k++) {
    char *library = text(d, list.heap->items[k], "NDK system library");
    if (!*library ||
        strspn(library, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ"
                        "0123456789_") != strlen(library)) {
      zx_error("invalid system library name %s in %s", library, manifest);
    }
    if (android) {
      /* The Android build checks that each provider's library is in its NDK. */
      size_t size = strlen(library) + strlen(name) + 2;
      char *record = source_alloc(&d->arena, size);
      snprintf(record, size, "%s\t%s", library, name);
      library = record;
    }
    ZxValue value = zx_utf8(d->runtime, library);
    if (!listed(*libraries, value)) {
      push(d, *libraries, value);
    }
  }
}

/* Accept complete arguments so every option passed through -Wl is known. */
static int link_flag(const char *flag) {
  static const char *const flags[] = {"-static",
                                      "-static-libgcc",
                                      "-static-libstdc++",
                                      "-s",
                                      "-Wl,--gc-sections",
                                      "-Wl,--strip-all",
                                      "-Wl,--strip-debug",
                                      "-Wl,--no-insert-timestamp",
                                      "-Wl,--large-address-aware",
                                      NULL};
  for (size_t i = 0; flags[i]; i++) {
    if (!strcmp(flag, flags[i])) {
      return 1;
    }
  }
  return 0;
}

/* Windows has no pkg-config for prebuilt C libraries, so a Windows provider names
   their header and library folders, absolute or relative to the descriptor.
   Providers and executables are compiled and linked with them. The provider can
   also add flags to the executable's link, such as -static, and mark it windowed
   so it starts without a console. */
void driver_link_options(Driver *d, const char *target, ZxValue provider,
                         const char *directory, const char *manifest) {
  static const char *const keys[] = {"includePaths", "libraryPaths", "linkFlags"};
  ZxValue *lists[] = {&d->include_paths, &d->library_paths, &d->link_flags};
  for (size_t i = 0; i < sizeof keys / sizeof *keys; i++) {
    ZxValue list = get(d, provider, keys[i]);
    if (list.type == ZX_VOID) {
      continue;
    }
    if (strcmp(target, "windows")) {
      zx_error("%s declares %s outside a windows provider", manifest, keys[i]);
    }
    if (list.type != ZX_ARRAY) {
      zx_error("invalid %s list in %s", keys[i], manifest);
    }
    if (lists[i]->type != ZX_ARRAY) {
      *lists[i] = zx_array(d->runtime, NULL, 0);
    }
    for (size_t k = 0; k < list.heap->length; k++) {
      char *item = text(d, list.heap->items[k], keys[i]);
      if (i == 2 && !link_flag(item)) {
        zx_error("unsupported link flag %s in %s", item, manifest);
      }
      if (!*item) {
        zx_error("empty folder in %s of %s", keys[i], manifest);
      }
      ZxValue value =
          zx_utf8(d->runtime, i == 2 ? item : driver_path(d, directory, item));
      if (!listed(*lists[i], value)) {
        push(d, *lists[i], value);
      }
    }
  }
  ZxValue windowed = get(d, provider, "windowed");
  if (windowed.type != ZX_VOID) {
    if (strcmp(target, "windows") || windowed.type != ZX_BOOLEAN) {
      zx_error("windowed must be a boolean in a windows provider in %s", manifest);
    }
    d->windowed |= zx_truth(windowed);
  }
}

static void resolve_module(Driver *d, ZxValue lock, ZxValue name, ZxValue path,
                           ZxValue resolved) {
  if (listed(resolved, name)) {
    return;
  }
  char *component = text(d, name, "module name");
  if (listed(path, name)) {
    zx_error("cyclic native dependency on %s", component);
  }
  ZxValue descriptor = native_descriptor(d, lock, component)->descriptor;
  ZxValue dependencies = get(d, descriptor, "dependencies");
  if (dependencies.type != ZX_VOID && dependencies.type != ZX_ARRAY) {
    zx_error("native module %s dependencies must be a list", component);
  }
  push(d, path, name);
  for (size_t i = 0; dependencies.type == ZX_ARRAY && i < dependencies.heap->length;
       i++) {
    resolve_module(d, lock, dependencies.heap->items[i], path, resolved);
  }
  path.heap->length--;
  push(d, resolved, name);
}

static ZxValue resolve_modules(Driver *d, ZxValue names, ZxValue lock) {
  ZxValue resolved = zx_array(d->runtime, NULL, 0);
  ZxValue path = zx_array(d->runtime, NULL, 0);
  for (size_t i = 0; i < names.heap->length; i++) {
    resolve_module(d, lock, names.heap->items[i], path, resolved);
  }
  return resolved;
}

/* A native module hosts the UI core when the program references one of the
   natives named by a conditional source list marked "ui", such as love.ui.open.
   The module then provides the platform layer in place of a window toolkit. */
int driver_native_ui_host(Driver *d, const char *target) {
  ZxValue modules = module_names(d, 0);
  ZxValue lock = modules.heap->length && d->sdk_lock
                     ? package_lock(d->runtime, &d->arena, d->sdk_lock)
                     : zx_void();
  modules = resolve_modules(d, modules, lock);
  for (size_t i = 0; i < modules.heap->length; i++) {
    char *name = text(d, modules.heap->items[i], "module name");
    ZxValue provider = get(d, native_descriptor(d, lock, name)->descriptor, target);
    ZxValue conditional =
        provider.type == ZX_OBJECT ? get(d, provider, "load") : zx_void();
    if (conditional.type != ZX_OBJECT || !zx_truth(get(d, conditional, "ui"))) {
      continue;
    }
    ZxValue when = get(d, conditional, "when");
    for (size_t k = 0; when.type == ZX_ARRAY && k < when.heap->length; k++) {
      if (references_native(d, text(d, when.heap->items[k], "when"))) {
        return 1;
      }
    }
  }
  return 0;
}

/* Host services a native module calls, such as love.audio's "audio", are
   linked like services bound in the image. */
void driver_native_services(Driver *d, ZxValue names) {
  ZxValue modules = module_names(d, 0);
  ZxValue lock = modules.heap->length && d->sdk_lock
                     ? package_lock(d->runtime, &d->arena, d->sdk_lock)
                     : zx_void();
  modules = resolve_modules(d, modules, lock);
  for (size_t i = 0; i < modules.heap->length; i++) {
    char *name = text(d, modules.heap->items[i], "module name");
    ZxValue list = get(d, native_descriptor(d, lock, name)->descriptor, "services");
    for (size_t k = 0; list.type == ZX_ARRAY && k < list.heap->length; k++) {
      ZxValue service = list.heap->items[k];
      text(d, service, "service");
      int seen = 0;
      for (size_t j = 0; j < names.heap->length && !seen; j++) {
        seen = zx_lua_raw_equal(names.heap->items[j], service);
      }
      if (!seen) {
        push(d, names, service);
      }
    }
  }
}

static void native_sources(Driver *d, const char *directory, ZxValue list,
                           ZxValue collected, FILE *sources, int append_sources) {
  for (size_t i = 0; i < list.heap->length; i++) {
    char *file = module_source(d, directory, text(d, list.heap->items[i], "source"));
    if (append_sources) {
      driver_argument(d, file);
    }
    if (sources) {
      fprintf(sources, "%s\n", file);
    }
    if (collected.type == ZX_ARRAY) {
      push(d, collected, zx_utf8(d->runtime, file));
    }
  }
}

/* Provider files are module-owned data mounted in that native namespace. */
static int canonical_file_path(const char *path) {
  if (!*path || *path == '/' || strchr(path, '\\')) {
    return 0;
  }
  for (const char *part = path; *part;) {
    const char *end = strchr(part, '/');
    size_t length = end ? (size_t)(end - part) : strlen(part);
    if (!length || (length == 1 && part[0] == '.') ||
        (length == 2 && part[0] == '.' && part[1] == '.')) {
      return 0;
    }
    if (!end) {
      return 1;
    }
    part = end + 1;
  }
  return 0;
}

void driver_web_files(Driver *d, const char *directory, const char *name,
                      ZxValue provider) {
  ZxValue files = get(d, provider, "files");
  if (files.type == ZX_VOID) {
    return;
  }
  if (files.type != ZX_ARRAY) {
    zx_error("native provider files must be an array");
  }
  size_t prefix_size = strlen(name) + sizeof "/ziran//";
  char *prefix = source_alloc(&d->arena, prefix_size);
  snprintf(prefix, prefix_size, "/ziran/%s/", name);
  for (size_t i = 0; i < files.heap->length; i++) {
    ZxValue item = files.heap->items[i];
    char *source = text(d, get(d, item, "source"), "file source");
    char *path = text(d, get(d, item, "path"), "file path");
    size_t edge = strlen(prefix);
    if (!canonical_file_path(source) || strncmp(path, prefix, edge) ||
        !canonical_file_path(path + edge)) {
      zx_error("native provider file must stay within its module namespace");
    }
    ZxValue keys[] = {zx_utf8(d->runtime, "source"), zx_utf8(d->runtime, "path")};
    ZxValue values[] = {zx_utf8(d->runtime, module_source(d, directory, source)),
                        zx_utf8(d->runtime, path)};
    push(d, d->web_files, zx_object(d->runtime, keys, values, 2));
  }
}

void driver_natives(Driver *d, const char *target, FILE *header, ZxValue initializers,
                    ZxValue packages, FILE *sources, int append_sources,
                    ZxValue collected, ZxValue includes, ZxValue required,
                    HostProviders *providers) {
  ZxValue names = module_names(d, 1);
  for (size_t i = 0; required.type == ZX_ARRAY && i < required.heap->length; i++) {
    ZxValue name = required.heap->items[i];
    if (!listed(names, name)) {
      push(d, names, name);
    }
  }
  ZxValue web = d->web_service_modules;
  if (!strcmp(target, "web") && web.type == ZX_ARRAY) {
    for (size_t i = 0; i < web.heap->length; i++) {
      if (!listed(names, web.heap->items[i])) {
        push(d, names, web.heap->items[i]);
      }
    }
  }
  ZxValue lock = names.heap->length && d->sdk_lock
                     ? package_lock(d->runtime, &d->arena, d->sdk_lock)
                     : zx_void();
  names = resolve_modules(d, names, lock);
  for (size_t i = 0; i < names.heap->length; i++) {
    char *name = text(d, names.heap->items[i], "module name");
    NativeDescriptor *module = native_descriptor(d, lock, name);
    const char *identity = module->identity;
    char *directory = module->directory;
    ZxValue module_sources = providers ? zx_array(d->runtime, NULL, 0) : collected;
    ZxValue module_packages = providers ? zx_array(d->runtime, NULL, 0) : packages;
    push(d, includes, zx_utf8(d->runtime, directory));
    char *manifest = driver_path(d, directory, "native.json");
    ZxValue descriptor = module->descriptor;
    char *initializer = text(d, get(d, descriptor, "register"), "register");
    if (!c_identifier(initializer)) {
      zx_error("invalid native registration function in %s", manifest);
    }
    ZxValue shared = get(d, descriptor, "sources");
    ZxValue provider = get(d, descriptor, target);
    if (shared.type != ZX_VOID && (shared.type != ZX_ARRAY || !shared.heap->length)) {
      zx_error("invalid shared native sources in %s", manifest);
    }
    if (provider.type != ZX_OBJECT &&
        (provider.type != ZX_VOID || shared.type != ZX_ARRAY)) {
      zx_error("native module %s has no %s provider", name, target);
    }
    if (header) {
      fprintf(header, "void %s(ZxRuntime *, void *);\n", initializer);
    }
    push(d, initializers, zx_utf8(d->runtime, initializer));
    HostProvider host = {.name = name,
                         .entry = initializer,
                         .directory = directory,
                         .identity = identity,
                         .native = 1,
                         .sources = module_sources,
                         .packages = module_packages,
                         .dependencies = get(d, descriptor, "dependencies")};
    if (shared.type == ZX_ARRAY) {
      native_sources(d, directory, shared, module_sources, sources, append_sources);
    }
    if (provider.type == ZX_VOID) {
      if (providers) {
        driver_add_provider(providers, host);
      }
      continue;
    }
    ZxValue list = get(d, provider, "sources");
    if (list.type != ZX_ARRAY || !list.heap->length) {
      zx_error("native module %s needs a nonempty %s sources list", name, target);
    }
    native_sources(d, directory, list, module_sources, sources, append_sources);
    if (!strcmp(target, "web") && d->web_files.type == ZX_ARRAY) {
      driver_web_files(d, directory, name, provider);
    }
    driver_system_libraries(d, target, provider, name, manifest);
    driver_link_options(d, target, provider, directory, manifest);
    list = get(d, provider, "packages");
    if (list.type != ZX_VOID && list.type != ZX_ARRAY) {
      zx_error("invalid native package list in %s", manifest);
    }
    for (size_t k = 0; list.type == ZX_ARRAY && k < list.heap->length; k++) {
      text(d, list.heap->items[k], "package");
      push(d, module_packages, list.heap->items[k]);
    }
    ZxValue conditional = get(d, provider, "load");
    if (conditional.type != ZX_VOID) {
      if (conditional.type != ZX_OBJECT) {
        zx_error("invalid conditional sources in %s", manifest);
      }
      ZxValue when = get(d, conditional, "when");
      if (when.type != ZX_ARRAY) {
        zx_error("conditional sources in %s need a when list", manifest);
      }
      int referenced = 0;
      for (size_t k = 0; k < when.heap->length && !referenced; k++) {
        referenced = references_native(d, text(d, when.heap->items[k], "when"));
      }
      if (referenced) {
        host.ui = d->runtime->program.view < 0 && zx_truth(get(d, conditional, "ui"));
        list = get(d, conditional, "sources");
        if (list.type != ZX_ARRAY || !list.heap->length) {
          zx_error("conditional sources in %s need a nonempty list", manifest);
        }
        native_sources(d, directory, list, module_sources, sources, append_sources);
        driver_system_libraries(d, target, conditional, name, manifest);
        driver_link_options(d, target, conditional, directory, manifest);
        list = get(d, conditional, "packages");
        if (list.type != ZX_VOID && list.type != ZX_ARRAY) {
          zx_error("invalid conditional package list in %s", manifest);
        }
        for (size_t k = 0; list.type == ZX_ARRAY && k < list.heap->length; k++) {
          text(d, list.heap->items[k], "package");
          push(d, module_packages, list.heap->items[k]);
        }
      }
    }
    if (providers) {
      driver_add_provider(providers, host);
    }
  }
}
