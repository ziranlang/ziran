#include "native_emit.h"
#include "../zx/json.h"
#include "../zx/opcodes.h"
#include "providers.h"
#include "packages.h"
#include <ctype.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>

static ZxValue get(Driver *d, ZxValue object, const char *name) {
  return zx_get(d->runtime, object, zx_utf8(d->runtime, name));
}

static char *text(Driver *d, ZxValue value) {
  if (value.type != ZX_STRING) {
    zx_error("service descriptor requires a string");
  }
  size_t length;
  char *p = zx_to_utf8_bytes(d->runtime, value, &length);
  if (memchr(p, 0, length)) {
    zx_error("unexpected null byte in a service descriptor string");
  }
  char *result = source_text(&d->arena, p, length);
  free(p);
  return result;
}

static int service_name(const char *name) {
  if (name[0] < 'a' || name[0] > 'z' || strlen(name) > 63) {
    return 0;
  }
  for (size_t i = 1; name[i]; i++) {
    char c = name[i];
    if (!(c >= 'a' && c <= 'z') && !(c >= '0' && c <= '9') && c != '-') {
      return 0;
    }
  }
  return 1;
}

static int external_service(Driver *d, ZxValue descriptor, const char *path) {
  if (descriptor.type != ZX_OBJECT) {
    zx_error("invalid service descriptor: %s", path);
  }
  ZxValue external = get(d, descriptor, "external");
  if (external.type == ZX_VOID) {
    return 0;
  }
  if (descriptor.heap->length != 1 || external.type != ZX_BOOLEAN || !external.number) {
    zx_error("invalid external service contract: %s", path);
  }
  return 1;
}

static int external_service_file(Driver *d, const char *path) {
  if (!host_exists(path) && errno == ENOENT) {
    return 0;
  }
  return external_service(d, package_json(d->runtime, &d->arena, path), path);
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

static char *service_source(Driver *d, const char *directory, const char *value) {
  char *candidate = driver_path(d, directory, value);
  char *resolved = host_realpath(candidate);
  size_t prefix = strlen(directory);
  HostFileInfo status;
  if (!resolved || strncmp(resolved, directory, prefix) || resolved[prefix] != '/' ||
      host_stat(resolved, 1, &status) || status.kind != HOST_FILE ||
      !host_readable(resolved)) {
    zx_error("invalid service source: %s", candidate);
  }
  char *file = source_text(&d->arena, resolved, strlen(resolved));
  free(resolved);
  return file;
}

static char *locked_file(Driver *d, const char *root, const char *relative) {
  if (host_absolute(relative)) {
    zx_error("invalid package host path: %s", relative);
  }
  const char *part = relative;
  for (;;) {
    const char *slash = strchr(part, '/');
    size_t length = slash ? (size_t)(slash - part) : strlen(part);
    if (!length || (length == 1 && part[0] == '.') ||
        (length == 2 && !memcmp(part, "..", 2)) || strcspn(part, "\r\n\\") < length) {
      zx_error("invalid package host path: %s", relative);
    }
    if (!slash) {
      break;
    }
    part = slash + 1;
  }
  char *path = driver_path(d, root, relative);
  char *real = host_realpath(path);
  if (!real || strcmp(path, real)) {
    zx_error("invalid package host file: %s; run ziran install", path);
  }
  free(real);
  return path;
}

static void verify_source_members(Driver *d, ZxValue files, const char *folder,
                                  ZxValue sources) {
  if (sources.type != ZX_ARRAY) {
    zx_error("invalid package provider sources list");
  }
  for (size_t i = 0; i < sources.heap->length; i++) {
    const char *source = text(d, sources.heap->items[i]);
    const char *member = *folder ? driver_path(d, folder, source) : source;
    if (host_absolute(source) || get(d, files, member).type != ZX_STRING) {
      zx_error("source is missing from the package host bundle: %s", member);
    }
  }
}

static char *verify_locked_host(Driver *d, const char *package, ZxValue record,
                                const char *relative, const char *kind,
                                const char *record_key) {
  const char *commit = text(d, get(d, record, "commit"));
  char *path = package_directory(&d->arena, d->sdk_lock, package);
  char *root = host_realpath(path);
  if (!root || strpbrk(root, "\r\n")) {
    zx_error("package directory missing or invalid: %s; run ziran install", path);
  }
  const char *manifest_hash = text(d, get(d, record, "manifest_sha256"));
  size_t length;
  /* Source pins contain the Git tree and record all file hashes in the lock.
     Published bundles keep the commit and host hashes in their manifest. */
  int source_pin = get(d, record, "source").type == ZX_STRING;
  const char *manifest_name = source_pin ? "zx-package.json" : "manifest.json";
  char *bytes = package_verified(&d->arena, locked_file(d, root, manifest_name),
                                 manifest_hash, &length);
  ZxValue manifest =
              zx_json_parse(d->runtime, zx_utf8_bytes(d->runtime, bytes, length), 0),
          hosts = get(d, manifest, "hosts"),
          files = get(d, source_pin ? record : hosts, "files");
  if (strcmp(package, text(d, get(d, manifest, "name"))) ||
      (!source_pin && strcmp(commit, text(d, get(d, manifest, "commit")))) ||
      (record_key && strcmp(relative, text(d, get(d, hosts, kind)))) ||
      files.type != ZX_OBJECT || get(d, files, relative).type != ZX_STRING) {
    zx_error("locked %s provider differs from its publication: %s", kind, package);
  }
  for (size_t i = 0; i < files.heap->length; i++) {
    const char *name = text(d, files.heap->keys[i]);
    package_verify(locked_file(d, root, name), text(d, files.heap->items[i]));
  }
  char *descriptor = locked_file(d, root, relative);
  char *slash = strrchr(descriptor, '/');
  const char *filename = !strcmp(kind, "native") ? "native.json" : "service.json";
  if (strcmp(slash + 1, filename)) {
    zx_error("invalid locked package provider descriptor: %s", descriptor);
  }
  bytes = driver_read(d, descriptor, &length);
  ZxValue provider =
      zx_json_parse(d->runtime, zx_utf8_bytes(d->runtime, bytes, length), 0);
  if (provider.type != ZX_OBJECT) {
    zx_error("invalid package provider descriptor: %s", descriptor);
  }
  if (!strcmp(kind, "service")) {
    int external = record_key && !strcmp(record_key, "external_service");
    if (external_service(d, provider, descriptor) != external ||
        (external && get(d, hosts, "link_service").type != ZX_VOID)) {
      zx_error("locked service kind differs from its publication: %s", package);
    }
  }
  if (!record_key && (get(d, provider, "android").type != ZX_OBJECT ||
                      get(d, provider, "c").type != ZX_VOID)) {
    zx_error("project Android service requires an Android provider: %s", descriptor);
  }
  const char *leaf = strrchr(relative, '/');
  const char *folder =
      leaf ? source_text(&d->arena, relative, (size_t)(leaf - relative)) : "";
  if (record_key && !strcmp(record_key, "c_service")) {
    ZxValue sources = get(d, get(d, provider, "c"), "sources");
    if (sources.type != ZX_ARRAY || !sources.heap->length) {
      zx_error("locked provider does not declare portable C sources: %s", descriptor);
    }
    verify_source_members(d, files, folder, sources);
  } else {
    int native = !strcmp(kind, "native");
    const char *targets[] = {"native", "android", "windows", "web"};
    const char *lists[] = {"sources", "java"};
    ZxValue shared = get(d, provider, "sources");
    if (native && shared.type != ZX_VOID) {
      verify_source_members(d, files, folder, shared);
    }
    for (size_t i = 0; i < (native ? 4u : 3u); i++) {
      ZxValue target = get(d, provider, targets[i]);
      if (target.type == ZX_VOID) {
        continue;
      }
      if (target.type != ZX_OBJECT) {
        zx_error("invalid %s package provider in %s", targets[i], descriptor);
      }
      for (size_t j = 0; j < 2; j++) {
        ZxValue sources = get(d, target, lists[j]);
        if (sources.type != ZX_VOID) {
          verify_source_members(d, files, folder, sources);
        }
      }
      ZxValue conditional = get(d, target, "load");
      if (native && conditional.type != ZX_VOID) {
        verify_source_members(d, files, folder, get(d, conditional, "sources"));
      }
    }
    ZxValue web = get(d, provider, "web");
    if (web.type == ZX_OBJECT) {
      ZxValue data = get(d, web, "files");
      if (data.type != ZX_VOID && data.type != ZX_ARRAY) {
        zx_error("invalid browser provider files in %s", descriptor);
      }
      for (size_t i = 0; data.type == ZX_ARRAY && i < data.heap->length; i++) {
        ZxValue source = get(d, data.heap->items[i], "source");
        verify_source_members(d, files, folder, zx_array(d->runtime, &source, 1));
      }
    }
    if (!native && web.type == ZX_OBJECT) {
      ZxValue adapter = get(d, web, "adapter");
      verify_source_members(d, files, folder, get(d, web, "sources"));
      verify_source_members(d, files, folder, zx_array(d->runtime, &adapter, 1));
    } else if (!native && web.type != ZX_VOID && web.type != ZX_NULL) {
      verify_source_members(d, files, folder, zx_array(d->runtime, &web, 1));
    }
  }
  free(root);
  *slash = 0;
  return descriptor;
}

static char *locked_host(Driver *d, ZxValue lock, const char *name, const char *kind,
                         const char **identity, int *external) {
  if (identity) {
    *identity = NULL;
  }
  if (lock.type != ZX_OBJECT) {
    return NULL;
  }
  const char *keys[] = {"native_module", "c_service", "host_service"};
  int native = !strcmp(kind, "native");
  size_t first = native ? 0 : 1, end = native ? 1 : 3;
  const char *package = NULL, *descriptor = NULL, *record_key = NULL;
  ZxValue selected = zx_void();
  const char *links_root = NULL;
  ZxValue links = zx_void();
  if (d->sdk_lock) {
    links_root = package_lock_root(&d->arena, d->sdk_lock);
    links = package_links(d->runtime, &d->arena, links_root);
  }
  char *local = NULL;
  for (size_t i = 0; i < lock.heap->length; i++) {
    ZxValue record = lock.heap->items[i];
    const char *id = text(d, lock.heap->keys[i]);
    const char *link =
        package_link_path(d->runtime, &d->arena, links_root, links, id);
    if (link) {
      ZxValue manifest =
          package_json(d->runtime, &d->arena, driver_path(d, link, "zx-package.json"));
      ZxValue hosts = package_field(d->runtime, manifest, "hosts");
      ZxValue host = package_field(d->runtime, hosts, kind);
      if (host.type != ZX_STRING) {
        continue;
      }
      const char *file = text(d, host);
      if (!package_subpath(file)) {
        zx_error("invalid linked provider descriptor: %s", file);
      }
      if (strcmp(name, package_provider_name(&d->arena, id, file))) {
        continue;
      }
      char *path = driver_path(d, link, file);
      if (external && external_service_file(d, path)) {
        const char *slash = strrchr(path, '/');
        if (strcmp(slash + 1, "service.json") ||
            get(d, hosts, "link_service").type != ZX_VOID) {
          zx_error("invalid linked external service contract: %s", path);
        }
        *external = 1;
        continue;
      }
      if (package) {
        zx_error("multiple packages provide the %s %s", kind, name);
      }
      package = id;
      local = path;
      char *slash = strrchr(local, '/');
      *slash = 0;
      /* Link paths join relative to the project and may contain "..", but
         service sources are validated by canonical prefix, so canonicalize
         here like the installed-package route does in verify_locked_host. */
      char *canonical = host_realpath(local);
      if (!canonical || strpbrk(canonical, "\r\n")) {
        zx_error("local package link directory missing: %s", local);
      }
      local = canonical;
      continue;
    }
    if (external) {
      ZxValue contract = get(d, record, "external_service");
      if (contract.type != ZX_VOID &&
          !strcmp(name, text(d, get(d, contract, "name")))) {
        const char *file = text(d, get(d, contract, "descriptor"));
        if (!package_subpath(file) ||
            strcmp(name, package_provider_name(&d->arena, id, file))) {
          zx_error("invalid locked external service descriptor: %s", file);
        }
        verify_locked_host(d, id, record, file, kind, "external_service");
        *external = 1;
      }
    }
    for (size_t j = first; j < end; j++) {
      ZxValue provider = get(d, record, keys[j]);
      if (provider.type == ZX_VOID || strcmp(text(d, get(d, provider, "name")), name)) {
        continue;
      }
      if (package) {
        zx_error("multiple packages provide the locked %s %s", kind, name);
      }
      package = text(d, lock.heap->keys[i]);
      descriptor = text(d, get(d, provider, "descriptor"));
      record_key = keys[j];
      selected = record;
    }
  }
  if (local) {
    return local;
  }
  if (!package) {
    return NULL;
  }
  char *directory =
      verify_locked_host(d, package, selected, descriptor, kind, record_key);
  if (identity) {
    *identity = text(d, get(d, selected, "manifest_sha256"));
  }
  return directory;
}

char *driver_locked_host(Driver *d, ZxValue lock, const char *name, const char *kind,
                         const char **identity) {
  return locked_host(d, lock, name, kind, identity, NULL);
}

static void c_service_sources(Driver *d, ZxValue c, const char *directory,
                              FILE *sources, int append_sources, ZxValue collected) {
  ZxValue list = get(d, c, "sources");
  if (list.type != ZX_ARRAY || !list.heap->length) {
    zx_error("C service requires a nonempty sources list: %s", directory);
  }
  for (size_t i = 0; i < list.heap->length; i++) {
    const char *source = text(d, list.heap->items[i]);
    size_t length = strlen(source);
    if (length <= 2 || strcmp(source + length - 2, ".c")) {
      zx_error("C service source must end in .c: %s", source);
    }
    char *file = service_source(d, directory, source);
    if (append_sources) {
      driver_argument(d, file);
    }
    if (collected.type == ZX_ARRAY) {
      zx_set(d->runtime, collected, zx_number((double)collected.heap->length),
             zx_utf8(d->runtime, file));
    }
    if (sources) {
      fprintf(sources, "%s\n", file);
    }
  }
}

/* The project's [services] and installed packages supply providers. An external
   contract permits the host to bind the name at runtime. Outside a project,
   the SDK's modules folder supplies the descriptor. */
static char *service_directory(Driver *d, ZxValue locked, const char *name,
                               const char **identity) {
  int external = 0;
  char *directory = locked_host(d, locked, name, "service", identity, &external);
  if (!d->sdk_lock) {
    directory = driver_path(d, driver_path(d, d->root, "modules"), name);
    return external_service_file(d, driver_path(d, directory, "service.json"))
               ? NULL
               : directory;
  }
  const char *root = package_lock_root(&d->arena, d->sdk_lock);
  char *declared = package_service_directory(d->runtime, &d->arena, root, name);
  if (declared && directory) {
    zx_error("host service %s is both declared in %s and provided by a package", name,
             PACKAGE_MANIFEST);
  }
  if (declared) {
    if (external_service_file(d, driver_path(d, declared, "service.json"))) {
      zx_error("host service %s needs a provider in [services] in %s", name,
               PACKAGE_MANIFEST);
    }
    if (identity) {
      *identity = NULL;
    }
    return declared;
  }
  if (!directory && !external) {
    zx_error("host service %s is missing: declare its provider folder under [services] "
             "in %s, or add the package that provides it and run ziran update",
             name, PACKAGE_MANIFEST);
  }
  return directory;
}

static char *android_service_entry(Driver *d, ZxValue lock, const char *name,
                                   ZxValue entry) {
  const char *path = text(d, entry);
  const char *owner = strchr(path, '/');
  const char *file = owner ? strchr(owner + 1, '/') : NULL;
  if (!file || !package_subpath(file + 1)) {
    zx_error("invalid Android service path for %s: %s", name, path);
  }
  const char *package = source_text(&d->arena, path, (size_t)(file - path));
  if (strcmp(package_provider_name(&d->arena, package, file + 1), name)) {
    zx_error("Android service name does not match its descriptor: %s", path);
  }
  ZxValue record = get(d, lock, package);
  // A linked package owns its Android entries as well as its native module.
  // Mixing the two revisions can leave Java receivers out of the APK.
  const char *links_root = package_lock_root(&d->arena, d->sdk_lock);
  ZxValue links = package_links(d->runtime, &d->arena, links_root);
  const char *link =
      package_link_path(d->runtime, &d->arena, links_root, links, package);
  if (link && record.type == ZX_OBJECT) {
    char *descriptor = locked_file(d, link, file + 1);
    char *slash = strrchr(descriptor, '/');
    ZxValue provider = package_json(d->runtime, &d->arena, descriptor);
    if (strcmp(slash + 1, "service.json") ||
        external_service(d, provider, descriptor) ||
        get(d, provider, "android").type != ZX_OBJECT ||
        get(d, provider, "c").type != ZX_VOID) {
      zx_error("project Android service requires an Android provider: %s", descriptor);
    }
    *slash = 0;
    return descriptor;
  }
  if (record.type != ZX_OBJECT || package_local_record(d->runtime, record)) {
    zx_error("Android service %s requires an installed package: %s", name, package);
  }
  return verify_locked_host(d, package, record, file + 1, "service", NULL);
}

static ZxValue service_names(Driver *d) {
  ZxProgram *p = &d->runtime->program;
  ZxValue names = zx_array(d->runtime, NULL, 0);
  for (uint32_t i = 0; i < p->function_count; i++) {
    for (uint32_t j = 0; j < p->functions[i].length; j++) {
      ZxInstruction *op = &p->functions[i].code[j];
      if (op->op != ZX_OP_SERVICE && op->op != ZX_OP_VALUE_SERVICE) {
        continue;
      }
      ZxValue name = p->strings[op->args[1]];
      int seen = 0;
      for (size_t k = 0; k < names.heap->length; k++) {
        ZxValue old = names.heap->items[k];
        if (old.heap->length == name.heap->length &&
            !memcmp(old.heap->text, name.heap->text, name.heap->length * 2)) {
          seen = 1;
        }
      }
      if (!seen) {
        zx_method(d->runtime, names, zx_utf8(d->runtime, "push"), &name, 1);
      }
    }
  }
  driver_native_services(d, names);
  return names;
}

static ZxValue service_lock(Driver *d) {
  return d->sdk_lock ? package_lock(d->runtime, &d->arena, d->sdk_lock) : zx_void();
}

static void collect_web_service_modules(Driver *d, const char *directory,
                                        const char *service) {
  char *path = driver_path(d, directory, "service.json");
  if (!host_exists(path) && errno == ENOENT) {
    return;
  }
  ZxValue descriptor = package_json(d->runtime, &d->arena, path);
  ZxValue web = get(d, descriptor, "web");
  if (web.type == ZX_OBJECT) {
    driver_web_files(d, directory, service, web);
  }
  ZxValue modules = get(d, descriptor, "webNatives");
  if (modules.type == ZX_VOID) {
    return;
  }
  if (modules.type != ZX_ARRAY || (web.type != ZX_STRING && web.type != ZX_OBJECT)) {
    zx_error("webNatives needs a list of native modules and a web entry in %s", path);
  }
  for (size_t i = 0; i < modules.heap->length; i++) {
    ZxValue name = modules.heap->items[i];
    const char *key = text(d, name);
    if (!package_component(key, strlen(key))) {
      zx_error("invalid web native module in %s", path);
    }
    ZxValue list = d->web_service_modules;
    zx_set(d->runtime, list, zx_number((double)list.heap->length), name);
  }
}

char *driver_web_services(Driver *d) {
  d->web_service_modules = zx_array(d->runtime, NULL, 0);
  d->web_files = zx_array(d->runtime, NULL, 0);
  ZxValue names = service_names(d), directories = zx_object(d->runtime, NULL, NULL, 0);
  if (names.heap->length) {
    ZxValue locked = service_lock(d);
    ZxValue android_entries =
        package_android_entries(d->runtime, &d->arena, d->sdk_lock);
    for (size_t i = 0; i < names.heap->length; i++) {
      ZxValue key = names.heap->items[i];
      const char *name = text(d, key);
      if (!service_name(name)) {
        zx_error("invalid host service name");
      }
      if (!strcmp(name, "apps")) {
        continue;
      }
      /* An Android-only entry stays unbound in the browser. */
      if (package_field(d->runtime, android_entries, name).type != ZX_VOID) {
        zx_set(d->runtime, directories, key, zx_null());
        continue;
      }
      char *directory = service_directory(d, locked, name, NULL);
      zx_set(d->runtime, directories, key,
             directory ? zx_utf8(d->runtime, directory) : zx_null());
      if (directory) {
        collect_web_service_modules(d, directory, name);
      }
    }
  }
  return text(d, zx_json_stringify(d->runtime, directories));
}

char *driver_web_natives(Driver *d) {
  ZxRuntime *r = d->runtime;
  ZxValue initializers = zx_array(r, NULL, 0), sources = zx_array(r, NULL, 0),
          packages = zx_array(r, NULL, 0), includes = zx_array(r, NULL, 0);
  driver_natives(d, "web", NULL, initializers, packages, NULL, 0, sources, includes,
                 zx_void(), NULL);
  ZxValue features = zx_array(r, NULL, 0);
  int c_executor = driver_native_ui_host(d, "web");
  if (c_executor) {
    driver_ui_core_sources(d, sources);
  }
  for (size_t i = 0; i < initializers.heap->length; i++) {
    char *name = zx_to_utf8(r, zx_get(r, initializers, zx_number(i)));
    if (!strcmp(name, "zx_lua_register")) {
      c_executor = 1;
      zx_set(r, features, zx_number(features.heap->length), zx_utf8(r, "lua-fibers"));
    }
    if (!strcmp(name, "zx_love_register")) {
      /* love.open returns a live ZX table. Keep the entry and its callbacks
       * in the same C executor even when the caller is C or TypeScript. */
      c_executor |= compiler_uses_native(&r->program, "love.open");
      zx_set(r, features, zx_number(features.heap->length), zx_utf8(r, "webgl2"));
    }
    free(name);
  }
  if (c_executor) {
    zx_set(r, features, zx_number(features.heap->length), zx_utf8(r, "c-executor"));
  }
  if (compiler_ui_features(&r->program) & COMPILER_UI_3D) {
    zx_set(r, initializers, zx_number(initializers.heap->length),
           zx_utf8(r, "zx_three_web_register"));
    static const char *const three[] = {
        "modules/three/web.c",       "modules/three/renderer.c",
        "modules/three/surface.c",   "modules/three/png.c",
        "src/zx/scene3d_values.c",   "src/zx/events.c",
        "src/ui/scene3d.c",          "src/ui/scene3d_layout.c",
        "src/ui/scene3d_geometry.c", "src/ui/scene3d_math.c",
        "src/ui/scene3d_color.c"};
    for (size_t i = 0; i < sizeof three / sizeof *three; i++) {
      zx_set(r, sources, zx_number(sources.heap->length),
             zx_utf8(r, driver_path(d, d->root, three[i])));
    }
    zx_set(r, features, zx_number(features.heap->length), zx_utf8(r, "webgl2"));
    zx_set(r, packages, zx_number(packages.heap->length), zx_utf8(r, "libpng"));
  }
  ZxValue keys[] = {zx_utf8(r, "initializers"), zx_utf8(r, "sources"),
                    zx_utf8(r, "includes"),     zx_utf8(r, "ports"),
                    zx_utf8(r, "features"),     zx_utf8(r, "files")};
  ZxValue values[] = {initializers, sources,  includes,
                      packages,     features, d->web_files};
  return text(d, zx_json_stringify(r, zx_object(r, keys, values, 6)));
}

/* DLL and executable builds must link the same host implementation. */
const char *driver_windows_clipboard_source(const char *initializer) {
  if (!strcmp(initializer, "zx_timed_clipboard_prepare") ||
      !strcmp(initializer, "zx_love_register")) {
    return "src/platform/windows/clipboard.c";
  }
  return NULL;
}

/* Carry an intentionally unbound service into the launch descriptor. The
 * runner still checks every import before running the application. */
static void record_unbound_service(ZxRuntime *r, HostProviders *providers,
                                   ZxValue name) {
  if (!providers) {
    return;
  }
  if (providers->external_services.type != ZX_ARRAY) {
    providers->external_services = zx_array(r, NULL, 0);
  }
  ZxValue key = zx_utf8(r, "external");
  ZxValue contract = zx_object(r, &key, &name, 1);
  zx_method(r, providers->external_services, zx_utf8(r, "push"), &contract, 1);
}

static int services(Driver *d, const char *target, const char *output,
                    int append_sources, HostProviders *providers) {
  ZxProgram *p = &d->runtime->program;
  ZxValue names = service_names(d);
  int natives = driver_has_natives(d);
  if (!names.heap->length && !natives && strcmp(target, "android")) {
    return 0;
  }
  FILE *header = NULL;
  if (output) {
    driver_directory(output);
    header = host_fopen(output, "wb");
    if (!header) {
      zx_error("cannot write %s", output);
    }
    /* -include also reaches preprocessed assembly in native providers. */
    fputs("#ifndef __ASSEMBLER__\n"
          "typedef struct ZxRuntime ZxRuntime;\n",
          header);
  }
  int has_c_service = 0;
  /* The model provider constructs shared scene geometry even when the caller
   * only builds a component tree and never presents an application view. */
  int needs_view = p->view < 0 && !strcmp(target, "native") &&
                   compiler_uses_native(p, "three.SkinnedModel") &&
                   !driver_native_ui_host(d, target);
  ZxValue initializers = zx_array(d->runtime, NULL, 0),
          packages = zx_array(d->runtime, NULL, 0),
          includes = zx_array(d->runtime, NULL, 0),
          required = zx_array(d->runtime, NULL, 0);
  FILE *sources = NULL, *java = NULL, *permissions = NULL, *package_file = NULL,
       *include_file = NULL, *library_file = NULL, *provider_file = NULL;
  if (!strcmp(target, "android")) {
    char *directory = source_text(&d->arena, output, strlen(output));
    if (!host_parent(directory)) {
      directory = ".";
    }
    sources = host_fopen(driver_path(d, directory, "services.sources"), "wb");
    java = host_fopen(driver_path(d, directory, "services.java"), "wb");
    permissions = host_fopen(driver_path(d, directory, "services.permissions"), "wb");
    package_file = host_fopen(driver_path(d, directory, "services.packages"), "wb");
    include_file = host_fopen(driver_path(d, directory, "services.includes"), "wb");
    library_file = host_fopen(driver_path(d, directory, "services.libraries"), "wb");
    provider_file = host_fopen(driver_path(d, directory, "services.providers"), "wb");
    if (!sources || !java || !permissions || !package_file || !include_file ||
        !library_file || !provider_file) {
      zx_error("cannot write Android service files");
    }
    if (names.heap->length) {
      fprintf(sources, "%s/modules/host/services.c\n%s/modules/host/android.c\n",
              d->root, d->root);
    }
  }
  ZxValue locked = names.heap->length ? service_lock(d) : zx_void();
  if (names.heap->length && d->sdk_lock) {
    /* The installed modules/ tree contains ZX images. Provider headers such as
       "ziran/host/services.h" live in the snapshot for this exact lock. */
    const char *root = package_snapshot_root(&d->arena, d->sdk_lock);
    ZxValue modules = zx_utf8(d->runtime, root);
    zx_method(d->runtime, includes, zx_utf8(d->runtime, "push"), &modules, 1);
  }
  ZxValue android_entries =
      names.heap->length ? package_android_entries(d->runtime, &d->arena, d->sdk_lock)
                         : zx_void();
  for (size_t i = 0; i < names.heap->length; i++) {
    char *name = text(d, names.heap->items[i]);
    if (!service_name(name)) {
      zx_error("invalid host service name");
    }
    int app_registry = !strcmp(name, "apps");
    ZxValue entry = package_field(d->runtime, android_entries, name);
    /* Android entries are optional on Linux. Only link the same descriptor's
       native provider when the package explicitly supplies one. */
    if (strcmp(target, "android") &&
        (app_registry || (entry.type != ZX_VOID && strcmp(target, "native")))) {
      continue;
    }
    const char *identity = NULL;
    char *directory;
    if (app_registry) {
      directory = driver_path(d, d->root, "modules/app/apps");
    } else if (entry.type != ZX_VOID) {
      directory = android_service_entry(d, locked, name, entry);
    } else {
      directory = service_directory(d, locked, name, providers ? &identity : NULL);
    }
    if (!directory) {
      record_unbound_service(d->runtime, providers, names.heap->items[i]);
      continue;
    }
    HostProvider host = {.name = name, .directory = directory, .identity = identity};
    if (providers) {
      host.sources = zx_array(d->runtime, NULL, 0);
      host.packages = zx_array(d->runtime, NULL, 0);
    }
    char *manifest = driver_path(d, directory, "service.json");
    if (!host_readable(manifest)) {
      if (app_registry) {
        zx_error("Android installed-application provider is missing: %s", manifest);
      }
      /* No provider descriptor: the name resolves through the shared
         installed-application registry at call time, so nothing links. */
      continue;
    }
    size_t length;
    char *bytes = driver_read(d, manifest, &length);
    ZxValue descriptor =
                zx_json_parse(d->runtime, zx_utf8_bytes(d->runtime, bytes, length), 0),
            c = get(d, descriptor, "c"), provider = get(d, descriptor, target),
            prepare = get(d, descriptor, "prepare"),
            dependencies = get(d, descriptor, "dependencies");
    if (c.type != ZX_VOID) {
      ZxValue abi = get(d, c, "abi");
      if (c.type != ZX_OBJECT || c.heap->length != 3 || abi.type != ZX_NUMBER ||
          abi.number != 1 || prepare.type != ZX_VOID || dependencies.type != ZX_VOID ||
          get(d, descriptor, "native").type != ZX_VOID ||
          get(d, descriptor, "android").type != ZX_VOID ||
          get(d, descriptor, "windows").type != ZX_VOID ||
          get(d, descriptor, "web").type != ZX_VOID ||
          get(d, descriptor, "ui").type != ZX_VOID) {
        zx_error("invalid C service descriptor: %s", manifest);
      }
      char *entry = text(d, get(d, c, "entry"));
      if (!c_identifier(entry)) {
        zx_error("invalid C service entry: %s", manifest);
      }
      c_service_sources(d, c, directory, sources, append_sources, host.sources);
      if (providers) {
        host.entry = entry;
        host.string_service = 1;
        driver_add_provider(providers, host);
        continue;
      }
      if (!has_c_service) {
        char *bridge = driver_path(d, d->root, "modules/host/c_service.c");
        if (sources) {
          fprintf(sources, "%s\n", bridge);
        }
        if (append_sources) {
          driver_argument(d, bridge);
        }
        /* The prelude is force-included before each source can set its feature
           macros. Do not include system headers here. */
        fputs("typedef __INT32_TYPE__ ZxCReplyLength;\n"
              "typedef __UINT32_TYPE__ ZxCBufferLength;\n"
              "typedef ZxCReplyLength (*ZxCEntry)(const char *, ZxCBufferLength, "
              "char *, ZxCBufferLength);\n"
              "void zx_register_c_service(ZxRuntime *, const char *, ZxCEntry);\n",
              header);
        has_c_service = 1;
      }
      fprintf(header,
              "extern ZxCReplyLength %s(const char *, ZxCBufferLength, char *, "
              "ZxCBufferLength);\n"
              "static inline void zx_c_prepare_%zu(ZxRuntime *r, void *p) "
              "{(void)p; zx_register_c_service(r,\"%s\",%s);}\n",
              entry, i, name, entry);
      char initializer[64];
      snprintf(initializer, sizeof initializer, "zx_c_prepare_%zu", i);
      ZxValue function = zx_utf8(d->runtime, initializer);
      zx_method(d->runtime, initializers, zx_utf8(d->runtime, "push"), &function, 1);
      continue;
    }
    if (!strcmp(target, "native") && provider.type == ZX_NULL) {
      /* An explicit null declares this service unavailable on this host. */
      record_unbound_service(d->runtime, providers, names.heap->items[i]);
      continue;
    }
    if (!strcmp(target, "native") && entry.type != ZX_VOID &&
        provider.type == ZX_VOID) {
      continue;
    }
    if (p->view < 0 && driver_native_ui_host(d, target)) {
      /* A program that conditionally loads a UI provider (ui: true under
         load) needs the graphical runner even without its own view. */
      needs_view = 1;
    }
    if (zx_truth(get(d, descriptor, "ui")) && p->view < 0 &&
        !driver_native_ui_host(d, target)) {
      /* A console entry or callable library may import UI components. Link
       * the real host, but only an explicit view starts the window loop. */
      if (strcmp(target, "native")) {
        zx_error("host service %s requires an application view", name);
      }
      needs_view = 1;
    }
    if (provider.type != ZX_OBJECT) {
      zx_error("host service %s has no %s provider", name, target);
    }
    if (dependencies.type != ZX_VOID) {
      if (dependencies.type != ZX_ARRAY) {
        zx_error("invalid native dependencies in %s", manifest);
      }
      for (size_t j = 0; j < dependencies.heap->length; j++) {
        ZxValue dependency = dependencies.heap->items[j];
        const char *component = text(d, dependency);
        if (!package_component(component, strlen(component))) {
          zx_error("invalid native dependency in %s", manifest);
        }
        zx_method(d->runtime, required, zx_utf8(d->runtime, "push"), &dependency, 1);
      }
      host.dependencies = dependencies;
    }
    driver_system_libraries(d, target, provider, name, manifest);
    driver_link_options(d, target, provider, directory, manifest);
    char *initializer = text(d, prepare);
    if (!c_identifier(initializer)) {
      zx_error("invalid service initializer");
    }
    if (header) {
      fprintf(header, "void %s(ZxRuntime *,void *);\n", initializer);
    }
    zx_method(d->runtime, initializers, zx_utf8(d->runtime, "push"), &prepare, 1);
    static const char *lists[] = {"sources", "java", "permissions", "packages"};
    for (size_t j = 0; j < 4; j++) {
      ZxValue list = get(d, provider, lists[j]);
      if (list.type == ZX_VOID) {
        continue;
      }
      if (list.type != ZX_ARRAY) {
        zx_error("invalid service list in %s", manifest);
      }
      for (size_t k = 0; k < list.heap->length; k++) {
        char *value = text(d, list.heap->items[k]);
        if (j < 2) {
          char *file = service_source(d, directory, value);
          if (j == 0) {
            if (providers) {
              zx_set(d->runtime, host.sources,
                     zx_number((double)host.sources.heap->length),
                     zx_utf8(d->runtime, file));
            }
            if (append_sources) {
              driver_argument(d, file);
            }
            if (sources) {
              fprintf(sources, "%s\n", file);
            }
          } else if (java) {
            fprintf(java, "%s\n", file);
          }
        } else if (j == 2 && permissions) {
          fprintf(permissions, "%s\n", value);
        } else if (j == 3) {
          zx_method(d->runtime, providers ? host.packages : packages,
                    zx_utf8(d->runtime, "push"), &list.heap->items[k], 1);
        }
      }
    }
    if (provider_file) {
      ZxValue entries = get(d, provider, "providers");
      if (entries.type != ZX_VOID && entries.type != ZX_ARRAY) {
        zx_error("invalid Android providers in %s", manifest);
      }
      for (size_t j = 0; entries.type == ZX_ARRAY && j < entries.heap->length; j++) {
        if (entries.heap->items[j].type != ZX_OBJECT) {
          zx_error("invalid Android provider in %s", manifest);
        }
        fprintf(provider_file, "%s\n",
                text(d, zx_json_stringify(d->runtime, entries.heap->items[j])));
      }
    }
    if (providers) {
      host.entry = initializer;
      driver_add_provider(providers, host);
    }
  }
  if (natives || required.heap->length) {
    driver_natives(d, target, header, initializers, packages, sources, append_sources,
                   zx_void(), includes, required, providers);
  }
  if (providers) {
    return needs_view;
  }
  fputs("static inline void zx_prepare_services(ZxRuntime *r,void "
        "*platform){(void)r;(void)platform;\n",
        header);
  const char *clipboard = NULL;
  for (size_t i = 0; i < initializers.heap->length; i++) {
    const char *initializer = text(d, initializers.heap->items[i]);
    fprintf(header, "%s(r,platform);\n", initializer);
    if (d->windows && !clipboard) {
      clipboard = driver_windows_clipboard_source(initializer);
    }
  }
  fputs("}\n#define ZIRAN_PREPARE_SERVICES zx_prepare_services\n#endif\n", header);
  if (fclose(header)) {
    zx_error("cannot write service header");
  }
  if (sources) {
    for (size_t i = 0; i < packages.heap->length; i++) {
      fprintf(package_file, "%s\n", text(d, packages.heap->items[i]));
    }
    for (size_t i = 0; i < includes.heap->length; i++) {
      fprintf(include_file, "%s\n", text(d, includes.heap->items[i]));
    }
    ZxValue libraries = d->android_libraries;
    for (size_t i = 0; libraries.type == ZX_ARRAY && i < libraries.heap->length; i++) {
      fprintf(library_file, "%s\n", text(d, libraries.heap->items[i]));
    }
    if (fclose(sources) || fclose(java) || fclose(permissions) ||
        fclose(package_file) || fclose(include_file) || fclose(library_file) ||
        fclose(provider_file)) {
      zx_error("cannot finish Android service files");
    }
  }
  if (append_sources) {
    if (clipboard) {
      driver_argument(d, driver_path(d, d->root, clipboard));
    }
    driver_argument(d, "-I");
    driver_argument(d, driver_path(d, d->root, "modules/host"));
    for (size_t i = 0; i < includes.heap->length; i++) {
      driver_argument(d, "-iquote");
      driver_argument(d, text(d, includes.heap->items[i]));
    }
    /* The locked Host native descriptor can already supply the service
       registry. Do not also link the SDK checkout's copy of that registry. */
    const char *sdk_registry = driver_path(d, d->root, "modules/host/services.c");
    const char *host_registry =
        d->sdk_lock ? driver_path(d, package_snapshot_root(&d->arena, d->sdk_lock),
                                  "ziran/host/services.c")
                    : sdk_registry;
    int registry_linked = 0;
    for (size_t i = 0; i < d->count; i++) {
      if (!strcmp(d->args[i], host_registry) || !strcmp(d->args[i], sdk_registry)) {
        registry_linked = 1;
      }
    }
    if (!registry_linked) {
      driver_argument(d, sdk_registry);
    }
    driver_argument(d, "-include");
    driver_argument(d, output);
    if (packages.heap->length) {
      Driver pkg = {.root = d->root, .runtime = d->runtime};
      const char *config = d->windows ? getenv("ZIRAN_WINDOWS_PKG_CONFIG") : NULL;
      if (d->windows && !config) {
        zx_error("set ZIRAN_WINDOWS_PKG_CONFIG to the Windows dependency resolver");
      }
      driver_argument(&pkg, config ? config : "pkg-config");
      driver_argument(&pkg, "--cflags");
      driver_argument(&pkg, "--libs");
      for (size_t i = 0; i < packages.heap->length; i++) {
        driver_argument(&pkg, text(d, packages.heap->items[i]));
      }
      char *flags = driver_capture(&pkg);
      char *copy = source_text(&d->arena, flags, strlen(flags));
      source_free(&pkg.arena);
      free(pkg.args);
      driver_package_flags(d, copy);
    }
  }
  return needs_view;
}

int driver_services(Driver *d, const char *target, const char *output,
                    int append_sources) {
  return services(d, target, output, append_sources, NULL);
}

int driver_standalone(Driver *d) {
  const ZxProgram *p = &d->runtime->program;
  /* The distribution descriptor rides in every emitted image and is
     rebuilt from build inputs alone, so it does not block a cached run. */
  uint32_t resources = p->resource_count;
  for (uint32_t i = 0; i < p->resource_count; i++) {
    if (!strcmp(p->resources[i].mime, "application/vnd.ziran.distribution+json")) {
      resources--;
    }
  }
  return p->view < 0 && !resources && !service_names(d).heap->length &&
         !driver_has_natives(d);
}

int driver_host_providers(Driver *d, HostProviders *providers) {
  return services(d, d->windows ? "windows" : "native", NULL, 0, providers);
}
