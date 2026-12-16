#define _GNU_SOURCE
#include "providers.h"
#include "packages.h"
#include "zx/run_config.h"
#include "zx/sha256.h"
#include "zx2c/emit.h"

#include "platform/files.h"
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include "platform/process.h"
#include "platform/windows/providers.h"
#define LIBRARY_SUFFIX ".dll"
#else
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/utsname.h>
#include <unistd.h>
#define LIBRARY_SUFFIX ".so"
#endif

typedef struct {
  const char *path;
  const char *digest;
} CachedLibrary;

void driver_add_provider(HostProviders *providers, HostProvider provider) {
  if (providers->count == providers->capacity) {
    size_t n = providers->capacity ? providers->capacity * 2 : 8;
    HostProvider *items = realloc(providers->items, n * sizeof *items);
    if (!items) {
      zx_error("out of memory");
    }
    providers->items = items;
    providers->capacity = n;
  }
  providers->items[providers->count++] = provider;
}

static void append(ZxRuntime *r, ZxValue array, ZxValue item) {
  zx_set(r, array, zx_number((double)array.heap->length), item);
}

static void key_text(Driver *d, ZxValue key, const char *value) {
  append(d->runtime, key, zx_utf8(d->runtime, value));
}

static void key_file(Driver *d, ZxValue key, const char *path, const char *name) {
  size_t length;
  char *text = driver_read(d, path, &length);
  char hash[65];
  zx_sha256_hex(text, length, hash);
  key_text(d, key, name);
  key_text(d, key, hash);
}

static int header(const char *name) {
  const char *ext = strrchr(name, '.');
  return ext && (!strcmp(ext, ".h") || !strcmp(ext, ".inc") || !strcmp(ext, ".def"));
}

static void key_headers(Driver *d, ZxValue key, const char *root, const char *prefix) {
  const char *path = *prefix ? driver_path(d, root, prefix) : root;
  char **entries;
  int count = host_list(path, &entries);
  if (count < 0) {
    zx_error("cannot read native include directory %s", path);
  }
  for (int i = 0; i < count; i++) {
    const char *name = entries[i];
    if (name[0] != '.' && strcmp(name, "build") && strcmp(name, "node_modules")) {
      const char *relative = *prefix ? driver_path(d, prefix, name) : name;
      const char *file = driver_path(d, root, relative);
      HostFileInfo status;
      if (host_stat(file, 0, &status)) {
        zx_error("cannot examine native include path %s", file);
      }
      if (status.kind == HOST_DIRECTORY) {
        key_headers(d, key, root, relative);
      } else if ((status.kind == HOST_FILE || status.kind == HOST_LINK) &&
                 header(name)) {
        key_file(d, key, file, relative);
      }
    }
    free(entries[i]);
  }
  free(entries);
}

static char *key_digest(Driver *d, ZxValue key) {
  ZxValue json = zx_json_stringify(d->runtime, key);
  size_t length;
  char *text = zx_to_utf8_bytes(d->runtime, json, &length);
  char digest[65];
  zx_sha256_hex(text, length, digest);
  free(text);
  return source_text(&d->arena, digest, 64);
}

static const char *build_directory(Driver *d) {
  const char *build = driver_environment(d, "BUILD_DIR");
  return build && *build ? build : "build";
}

static const char *provider_compiler(Driver *d) {
  const char *cc = driver_environment(d, "CC");
#ifdef _WIN32
  return cc && *cc ? cc : "gcc.exe";
#else
  return cc && *cc ? cc : "cc";
#endif
}

static char *host_abi(Driver *d) {
  ZxValue key = zx_array(d->runtime, NULL, 0);
#ifdef _WIN32
  key_text(d, key, "zx-windows-native-1");
#if defined(__aarch64__) || defined(_M_ARM64)
  key_text(d, key, "aarch64");
#elif defined(__x86_64__) || defined(_M_X64)
  key_text(d, key, "x86_64");
#else
#error Unsupported Windows provider architecture
#endif
#else
  struct utsname host;
  if (uname(&host)) {
    zx_error("cannot identify the native host");
  }
  key_text(d, key, "zx-linux-native-3");
  key_file(d, key, driver_path(d, d->root, "src/zx/provider_abi.c"), "provider ABI");
  key_text(d, key, host.machine);
#endif
  /* Keep explicitly selected toolchains separate from the prepared SDK. */
  key_text(d, key, provider_compiler(d));
  key_headers(d, key, driver_path(d, d->root, "src"), "");
  key_headers(d, key, driver_path(d, d->root, "modules/host"), "");
  return key_digest(d, key);
}

static const char *string(Driver *d, ZxValue value) {
  return package_string(d->runtime, &d->arena, value, "host provider");
}

static size_t dependency(Driver *d, const HostProviders *providers, ZxValue name) {
  const char *wanted = string(d, name);
  for (size_t i = 0; i < providers->count; i++) {
    if (providers->items[i].native && !strcmp(providers->items[i].name, wanted)) {
      return i;
    }
  }
  zx_error("missing native dependency %s", wanted);
}

static void write_bytes(const char *path, const void *bytes, size_t length) {
  FILE *file = host_fopen(path, "wb");
  if (!file || (length && fwrite(bytes, 1, length, file) != length) || fclose(file)) {
    zx_error("cannot write %s", path);
  }
}

static void include_dependencies(Driver *compile, Driver *d,
                                 const HostProviders *providers, size_t index,
                                 unsigned char *included) {
  ZxValue names = providers->items[index].dependencies;
  for (size_t i = 0; names.type == ZX_ARRAY && i < names.heap->length; i++) {
    size_t dep = dependency(d, providers, names.heap->items[i]);
    if (included[dep]) {
      continue;
    }
    included[dep] = 1;
    driver_argument(compile, "-iquote");
    driver_argument(compile, providers->items[dep].directory);
    include_dependencies(compile, d, providers, dep, included);
  }
}

static char *package_flags(Driver *d, ZxValue names, int libraries) {
  if (!names.heap->length) {
    return NULL;
  }
  Driver pkg = {.runtime = d->runtime, .root = d->root};
#ifdef _WIN32
  const char *resolver = driver_environment(d, "ZIRAN_WINDOWS_PKG_CONFIG");
  driver_argument(&pkg, resolver && *resolver ? resolver : "pkg-config.exe");
  driver_argument(&pkg, "--static");
#else
  driver_argument(&pkg, "pkg-config");
#endif
  driver_argument(&pkg, "--cflags");
  if (libraries) {
    driver_argument(&pkg, "--libs");
  }
  for (size_t i = 0; i < names.heap->length; i++) {
    driver_argument(&pkg, string(d, names.heap->items[i]));
  }
  const char *output = driver_capture(&pkg);
  char *flags = source_text(&d->arena, output, strlen(output));
  source_free(&pkg.arena);
  free(pkg.args);
  return flags;
}

static int ready(const char *path) {
  HostFileInfo status;
  if (host_stat(path, 0, &status)) {
    if (errno == ENOENT) {
      return 0;
    }
    zx_error("cannot inspect native cache entry %s", path);
  }
  if (status.kind != HOST_FILE || !status.size) {
    zx_error("invalid native cache entry %s", path);
  }
  return 1;
}

#ifndef _WIN32
static ZxValue arguments(Driver *command) {
  ZxValue args = zx_array(command->runtime, NULL, 0);
  for (size_t i = 0; i < command->count; i++) {
    key_text(command, args, command->args[i]);
  }
  free(command->args);
  return args;
}

#endif

/* The SDK packs the provider key, little-endian length and native bytes for each
   library. Check the whole archive once, and only on a user cache miss. */
typedef struct {
  const char *data;
  size_t length;
  int checked;
} NativePack;

static void open_pack(Driver *d, NativePack *pack) {
  pack->checked = 1;
  const char *directory = driver_path(d, d->root, build_directory(d));
  const char *file = driver_path(d, directory, "ziran-native.pack");
  if (driver_environment(d, "ZIRAN_PREPARE_NATIVE") || !package_exists(file)) {
    return;
  }
  static const char magic[] = "ZIRAN-NATIVE-1\n";
  size_t length;
  const char *data = driver_read(d, file, &length);
  if (length <= sizeof magic - 1 + 64 || memcmp(data, magic, sizeof magic - 1)) {
    zx_error("invalid native SDK archive %s", file);
  }
  pack->data = data + sizeof magic - 1;
  pack->length = length - (sizeof magic - 1) - 64;
  char hash[65];
  zx_sha256_hex(pack->data, pack->length, hash);
  if (memcmp(hash, pack->data + pack->length, 64)) {
    zx_error("native SDK checksum mismatch: %s", file);
  }
}

static HostLock *lock_provider(Driver *d, const char *path) {
  size_t length = strlen(path) - strlen(LIBRARY_SUFFIX);
  char *name = source_alloc(&d->arena, length + sizeof ".lock");
  memcpy(name, path, length);
  strcpy(name + length, ".lock");
  HostLock *lock = host_lock(name, 0, 1);
  if (!lock) {
    zx_error("cannot lock native library %s", path);
  }
  return lock;
}

static void install_provider(Driver *d, const char *path, const char *data,
                             size_t length) {
  /* Share the compiler cache's lock, and publish only a complete library. */
  HostLock *lock = lock_provider(d, path);
  if (!ready(path)) {
    size_t size = strlen(path) + sizeof ".XXXXXX";
    char *temporary = source_alloc(&d->arena, size);
    snprintf(temporary, size, "%s.XXXXXX", path);
    FILE *output = host_temp_file(temporary);
    if (!output) {
      zx_error("cannot stage native library %s", path);
    }
    int failed = fwrite(data, 1, length, output) != length;
    if (fclose(output) || failed || host_rename(temporary, path)) {
      host_unlink(temporary);
      zx_error("cannot install native library %s", path);
    }
  }
  host_unlock(lock);
}

static int restore_provider(Driver *d, NativePack *pack, const char *digest,
                            const char *path) {
  if (!pack->checked) {
    open_pack(d, pack);
  }
  const char *entry = pack->data;
  for (size_t left = pack->length; left;) {
    if (left < 68) {
      zx_error("truncated native SDK entry");
    }
    const unsigned char *p = (const unsigned char *)entry + 64;
    size_t size = p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24);
    if (!size || size > left - 68) {
      zx_error("invalid native SDK entry size");
    }
    if (!memcmp(entry, digest, 64)) {
      install_provider(d, path, entry + 68, size);
      return 1;
    }
    entry += 68 + size;
    left -= 68 + size;
  }
  return 0;
}

#ifdef _WIN32
static int builtin_provider(Driver *d, const HostProvider *provider) {
  if (!provider->native) {
    return 0;
  }
  for (size_t i = 0; i < WINDOWS_BUILTIN_COUNT; i++) {
    if (!strcmp(provider->entry, windows_builtins[i].entry)) {
      const char *sdk = driver_path(d, d->root, windows_builtins[i].directory);
      return host_same_file(sdk, provider->directory) == 1;
    }
  }
  return 0;
}

/* MinGW links the runner's exported runtime through its import library.
 * Stage with the final basename so dependent DLLs import that exact name. */
static void build_dll(Driver *d, const char *path, Driver *compile, Driver *sources,
                      Driver *link) {
  HostLock *lock = lock_provider(d, path);
  if (ready(path)) {
    host_unlock(lock);
    return;
  }
  const char *directory = driver_path(d, d->root, build_directory(d));
  driver_argument(link, driver_path(d, directory, "libziran-run.a"));
  driver_argument(link, "-lbcrypt");
  ZxValue libraries = d->windows_libraries;
  for (size_t i = 0; libraries.type == ZX_ARRAY && i < libraries.heap->length; i++) {
    const char *name = string(d, libraries.heap->items[i]);
    size_t size = strlen(name) + sizeof "-l";
    char *flag = source_alloc(&d->arena, size);
    snprintf(flag, size, "-l%s", name);
    driver_argument(link, flag);
  }
  for (size_t i = 0; i < sources->count; i++) {
    driver_argument(compile, sources->args[i]);
  }
  for (size_t i = 0; i < link->count; i++) {
    driver_argument(compile, link->args[i]);
  }
  char *cache = source_text(&d->arena, path, strlen(path));
  if (!host_parent(cache)) {
    zx_error("invalid provider cache path %s", path);
  }
  char *scratch = driver_path(d, cache, "build-XXXXXX");
  if (host_temp_dir(scratch)) {
    zx_error("cannot stage Windows provider %s: %s", path, strerror(errno));
  }
  const char *output = driver_path(d, scratch, strrchr(path, '/') + 1);
  driver_argument(compile, "-o");
  driver_argument(compile, output);
  ZiranProcess process = {.argv = (const char *const *)compile->args};
  ZiranProcessResult result;
  int failed = ziran_process_run(&process, &result);
  int error = errno;
  int installed = !failed && !result.status && !host_rename(output, path);
  if (!installed && !failed && !result.status) {
    error = errno;
  }
  driver_remove_build(scratch);
  host_unlock(lock);
  if (failed) {
    zx_error("cannot start %s: %s", compile->args[0], strerror(error));
  }
  if (result.status) {
    zx_error("Windows provider build exited with status %d", result.status);
  }
  if (!installed) {
    zx_error("cannot install Windows provider %s: %s", path, strerror(error));
  }
}
#endif

/* Only cache misses enter the build plan. Compile independent C files together
   and link libraries in the dependency order established by the driver. */
static void plan_library(Driver *d, const HostProviders *providers,
                         const CachedLibrary *libraries, size_t index, const char *path,
                         char *flags_from_packages, ZxValue plan) {
  const HostProvider *provider = &providers->items[index];
  Driver compile = {.runtime = d->runtime, .root = d->root, .windows = d->windows};
  driver_argument(&compile, provider_compiler(d));
  const char *flags[] = {"-std=gnu11",
                         "-O2",
                         "-Wall",
                         "-Wextra",
                         "-DZIRAN_NATIVE",
#ifdef _WIN32
                         "-DWIN32_LEAN_AND_MEAN",
#else
                         "-fPIC",
#endif
                         "-I"};
  for (size_t i = 0; i < sizeof flags / sizeof *flags; i++) {
    driver_argument(&compile, flags[i]);
  }
  driver_argument(&compile, driver_path(d, d->root, "src"));
  driver_argument(&compile, "-I");
  driver_argument(&compile, driver_path(d, d->root, "modules/host"));
  driver_argument(&compile, "-iquote");
  driver_argument(&compile, provider->directory);
  ZxValue dependencies = provider->dependencies;
  if (dependencies.type == ZX_ARRAY && dependencies.heap->length) {
    unsigned char *included = calloc(providers->count, 1);
    if (!included) {
      zx_error("out of memory");
    }
    include_dependencies(&compile, d, providers, index, included);
    free(included);
  }
  Driver sources = {.runtime = d->runtime, .root = d->root};
  Driver link = {.runtime = d->runtime, .root = d->root, .windows = d->windows};
  driver_argument(&link, "-shared");
#ifdef __linux__
  driver_argument(&sources, driver_path(d, d->root, "src/zx/provider_abi.c"));
#endif
  for (size_t i = 0; i < provider->sources.heap->length; i++) {
    driver_argument(&sources, string(d, provider->sources.heap->items[i]));
  }
#ifdef _WIN32
  const char *clipboard = driver_windows_clipboard_source(provider->entry);
  if (clipboard) {
    driver_argument(&sources, driver_path(d, d->root, clipboard));
  }
  driver_argument(&link, "-Wl,--export-all-symbols");
  driver_argument(&link, "-static");
#else
  if (provider->ui) {
    driver_ui_sources(&sources);
    driver_ui_libraries(&compile, &link);
  }
#endif
  for (size_t j = 0; dependencies.type == ZX_ARRAY && j < dependencies.heap->length;
       j++) {
    size_t dep = dependency(d, providers, dependencies.heap->items[j]);
    if (libraries[dep].path) {
      driver_argument(&link, libraries[dep].path);
    }
  }
  if (flags_from_packages) {
    driver_package_flags(&compile, package_flags(d, provider->packages, 0));
    driver_package_flags(&link, flags_from_packages);
  }
  driver_search_paths(d, &compile, &link);
#ifdef _WIN32
  (void)plan;
  build_dll(d, path, &compile, &sources, &link);
  free(compile.args);
  free(sources.args);
  free(link.args);
#else
  const char *name = strrchr(path, '/') + 1;
  char soname[128];
  snprintf(soname, sizeof soname, "-Wl,-soname,%s", name);
  driver_argument(&link, soname);
  driver_argument(&link, "-Wl,-rpath,$ORIGIN");
  driver_argument(&link, "-lm");
  ZxValue job[] = {zx_utf8(d->runtime, path), arguments(&compile), arguments(&sources),
                   arguments(&link)};
  append(d->runtime, plan, zx_array(d->runtime, job, 4));
#endif
  source_free(&compile.arena);
  source_free(&sources.arena);
  source_free(&link.arena);
}

#ifndef _WIN32
static void build_libraries(Driver *d, ZxValue plan) {
  if (!plan.heap->length) {
    return;
  }
  const char *scratch = driver_build_scratch(d);
  const char *file = driver_path(d, scratch, "providers.json");
  size_t length;
  char *bytes =
      zx_to_utf8_bytes(d->runtime, zx_json_stringify(d->runtime, plan), &length);
  write_bytes(file, bytes, length);
  free(bytes);
  const char *cache = package_project_cache(&d->arena, d->root);
  driver_argument(d, "python3");
  driver_argument(d, driver_path(d, d->root, "tools/compiler-cache.py"));
  driver_argument(d, "--providers");
  driver_argument(d, driver_path(d, cache, "compiler/providers"));
  driver_argument(d, file);
  int status = driver_run_status(d);
  driver_remove_build(scratch);
  if (status) {
    zx_error("native provider build exited with status %d", status);
  }
}

#endif

static CachedLibrary cache_provider(Driver *d, const HostProviders *providers,
                                    const CachedLibrary *libraries, size_t index,
                                    const char *directory, const char *abi,
                                    NativePack *pack, ZxValue plan) {
  const HostProvider *provider = &providers->items[index];
#ifdef _WIN32
  if (builtin_provider(d, provider)) {
    return (CachedLibrary){NULL, provider->entry};
  }
#endif
  ZxValue key = zx_array(d->runtime, NULL, 0);
  key_text(d, key, abi);
  key_text(d, key, provider->name);
  key_text(d, key, provider->entry);
  append(d->runtime, key, provider->packages);
  char *flags_from_packages = package_flags(d, provider->packages, 1);
  if (flags_from_packages) {
    key_text(d, key, "pkg-config-runtime-paths");
    key_text(d, key, flags_from_packages);
  }
  ZxValue searched[] = {d->include_paths, d->library_paths};
  for (size_t i = 0; i < 2; i++) {
    if (searched[i].type == ZX_ARRAY) {
      key_text(d, key, i ? "library-paths" : "include-paths");
      append(d->runtime, key, searched[i]);
    }
  }
  if (provider->identity) {
    key_text(d, key, provider->identity);
  } else {
    key_text(d, key, provider->directory);
    key_file(d, key,
             driver_path(d, provider->directory,
                         provider->native ? "native.json" : "service.json"),
             "descriptor");
    key_headers(d, key, provider->directory, "");
  }
  for (size_t i = 0; i < provider->sources.heap->length; i++) {
    const char *file = string(d, provider->sources.heap->items[i]);
    const char *leaf = strrchr(file, '/');
    if (provider->identity) {
      size_t base = strlen(provider->directory);
      key_text(d, key,
               !strncmp(file, provider->directory, base) && file[base] == '/'
                   ? file + base + 1
               : leaf ? leaf + 1
                      : file);
    } else {
      key_file(d, key, file, leaf ? leaf + 1 : file);
    }
  }
#ifdef _WIN32
  const char *clipboard = driver_windows_clipboard_source(provider->entry);
  if (clipboard) {
    key_file(d, key, driver_path(d, d->root, clipboard), clipboard);
  }
#else
  if (provider->ui) {
    key_text(d, key, "custom-ui");
    Driver ui = {.runtime = d->runtime, .root = d->root};
    driver_ui_sources(&ui);
    for (size_t i = 0; i < ui.count; i++) {
      key_file(d, key, ui.args[i], ui.args[i] + strlen(d->root));
    }
    source_free(&ui.arena);
    free(ui.args);
  }
#endif
  ZxValue dependencies = provider->dependencies;
  for (size_t i = 0; dependencies.type == ZX_ARRAY && i < dependencies.heap->length;
       i++) {
    size_t dep = dependency(d, providers, dependencies.heap->items[i]);
    key_text(d, key, libraries[dep].digest);
  }
  char *digest = key_digest(d, key);
  char output[80];
  snprintf(output, sizeof output, "%s" LIBRARY_SUFFIX, digest);
  const char *path = driver_path(d, directory, output);
  if (!ready(path) && !restore_provider(d, pack, digest, path)) {
    plan_library(d, providers, libraries, index, path, flags_from_packages, plan);
  }
  return (CachedLibrary){path, digest};
}

/* Native modules are collected in dependency order. Build them before services
   that link against them, while preserving the runner's registration order. */
static CachedLibrary *cache_providers(Driver *d, const HostProviders *providers,
                                      const char *directory, const char *abi) {
  CachedLibrary *libraries = calloc(providers->count, sizeof *libraries);
  if (!libraries) {
    zx_error("cannot prepare native cache");
  }
  NativePack pack = {0};
  ZxValue plan = zx_array(d->runtime, NULL, 0);
  for (size_t i = 0; i < providers->count; i++) {
    if (providers->items[i].native) {
      libraries[i] =
          cache_provider(d, providers, libraries, i, directory, abi, &pack, plan);
    }
  }
  for (size_t i = 0; i < providers->count; i++) {
    if (!providers->items[i].native) {
      libraries[i] =
          cache_provider(d, providers, libraries, i, directory, abi, &pack, plan);
    }
  }
#ifndef _WIN32
  build_libraries(d, plan);
#endif
  return libraries;
}

static const char *cache_directory(Driver *d) {
  char *base = host_cache_home();
  if (!base) {
    zx_error("cannot locate the native module cache");
  }
  const char *directory = driver_path(d, base, "ziran/native");
  free(base);
  driver_directory(directory);
  if (host_mkdir(directory, 0700) && errno != EEXIST) {
    zx_error("cannot create native module cache %s", directory);
  }
  if (!host_private_directory(directory)) {
    zx_error("native module cache has invalid ownership or permissions: %s", directory);
  }
  return directory;
}

#ifndef _WIN32
static int memory_file(const char *name, const void *data, size_t length) {
  int fd = memfd_create(name, 0);
  if (fd < 0) {
    zx_error("cannot allocate %s", name);
  }
  if (fd <= STDERR_FILENO) {
    int moved = fcntl(fd, F_DUPFD, STDERR_FILENO + 1);
    if (moved < 0) {
      zx_error("cannot retain %s descriptor", name);
    }
    close(fd);
    fd = moved;
  }
  const unsigned char *bytes = data;
  while (length) {
    ssize_t n = write(fd, bytes, length);
    if (n < 0 && errno == EINTR) {
      continue;
    }
    if (n <= 0) {
      zx_error("cannot write %s", name);
    }
    bytes += n;
    length -= (size_t)n;
  }
  if (lseek(fd, 0, SEEK_SET) < 0) {
    zx_error("cannot rewind %s", name);
  }
  return fd;
}

static void pass_descriptors(Driver *d, int image_fd, ZxValue modules) {
  ZxRuntime *r = d->runtime;
  ZxValue keys[] = {zx_utf8(r, "root"), zx_utf8(r, "libraries"), zx_utf8(r, "imageFd")};
  ZxValue values[] = {zx_utf8(r, d->app_root ? d->app_root : "."), modules,
                      zx_number(image_fd)};
  ZxValue config = zx_json_stringify(r, zx_object(r, keys, values, 3));
  size_t length;
  char *bytes = zx_to_utf8_bytes(r, config, &length);
  int fd = memory_file("ziran-launch", bytes, length);
  free(bytes);
  char number[32];
  snprintf(number, sizeof number, "%d", fd);
  if (unsetenv(ZIRAN_RUN_CONFIG) || setenv(ZIRAN_RUN_CONFIG_FD, number, 1)) {
    zx_error("cannot pass ZX launch configuration");
  }
}

#endif

#ifndef _WIN32
/* The source launcher defers host library discovery until a runner needs
 * rebuilding or a provider actually queries pkg-config. */
static void native_environment(Driver *d) {
  driver_argument(d, "sh");
  driver_argument(d, driver_path(d, d->root, "tools/native-env"));
  driver_argument(d, "--print-pkg-config-path");
  const char *path = driver_capture(d);
  if (setenv("PKG_CONFIG_PATH", path, 1)) {
    zx_error("cannot set the host package search path");
  }
}

static int make_runner(Driver *d, const char *name, const char *flags) {
  driver_argument(d, "make");
  driver_argument(d, flags);
  driver_argument(d, "-C");
  driver_argument(d, d->root);
  driver_argument(d, driver_path(d, build_directory(d), name));
  return driver_run_status(d);
}
#endif

static const char *prepare_runner(Driver *d, int *discover, HostProviders *providers) {
  (void)discover;
#ifdef _WIN32
  d->windows = 1;
  if (d->runtime->program.view >= 0) {
    zx_error("the Windows runner has no graphical host");
  }
  driver_host_providers(d, providers);
  const char *name = "ziran-run.exe";
#else
  int needs_view = driver_host_providers(d, providers);
  const char *name =
      d->runtime->program.view >= 0 || needs_view ? "ziran-ui" : "ziran-run";
  /* The checkout launcher execs us after checking both binaries.
     A subprocess, an independent compiler invocation or a graphical runner
     still needs its own dependency check. */
  const char *checked = getenv("ZIRAN_RUNNER_CHECKED");
  char pid[32];
  snprintf(pid, sizeof pid, "%ld", (long)getpid());
  int current = checked && !strcmp(checked, pid) && !strcmp(name, "ziran-run");
  if (checked && unsetenv("ZIRAN_RUNNER_CHECKED")) {
    zx_error("cannot clear runner build status");
  }
  int status = current ? 0 : *discover ? make_runner(d, name, "-srq") : 1;
  if (status == 1) {
    if (*discover) {
      native_environment(d);
      *discover = 0;
    }
    status = make_runner(d, name, "-sr");
  }
  if (status) {
    zx_error("make exited with status %d", status);
  }
#endif
  const char *directory = driver_path(d, d->root, build_directory(d));
  const char *runner = driver_path(d, directory, name);
  if (!host_readable(runner)) {
    zx_error("cannot read ZX runner %s", runner);
  }
  return runner;
}

/* A package receives its own copies of the exact same providers used by run.
 * Only package paths are relative to the launch configuration. */
static ZxValue prepare_providers(Driver *d, const char *output, int discover,
                                 HostProviders providers) {
  ZxRuntime *r = d->runtime;
  ZxValue modules = providers.external_services.type == ZX_ARRAY
                        ? providers.external_services
                        : zx_array(r, NULL, 0);
  if (!providers.count) {
    free(providers.items);
    return modules;
  }
#ifndef _WIN32
  for (size_t i = 0; discover && i < providers.count; i++) {
    if (providers.items[i].packages.heap->length) {
      native_environment(d);
      break;
    }
  }
#else
  (void)discover;
  int dynamic = 0;
  for (size_t i = 0; i < providers.count; i++) {
    if (providers.items[i].ui) {
      zx_error("the Windows runner has no graphical host for %s",
               providers.items[i].name);
    }
    dynamic |= !builtin_provider(d, &providers.items[i]);
  }
  if (!dynamic) {
    free(providers.items);
    return modules;
  }
#endif
  const char *directory = cache_directory(d), *abi = host_abi(d);
  CachedLibrary *libraries = cache_providers(d, &providers, directory, abi);
  ZxValue keys[] = {zx_utf8(r, "path"), zx_utf8(r, "name"), zx_utf8(r, "entry"),
                    zx_utf8(r, "stringService"), zx_utf8(r, "ui")};
  for (size_t i = 0; i < providers.count; i++) {
    HostProvider *provider = &providers.items[i];
    const char *path = libraries[i].path;
    if (!path) {
      continue;
    }
    if (output) {
      const char *relative = driver_path(d, "providers", strrchr(path, '/') + 1);
      if (host_copy(path, driver_path(d, output, relative), 0)) {
        zx_error("cannot package native provider %s: %s", path, strerror(errno));
      }
      path = relative;
    }
    ZxValue values[] = {zx_utf8(r, path), zx_utf8(r, provider->name),
                        zx_utf8(r, provider->entry),
                        zx_boolean(provider->string_service), zx_boolean(provider->ui)};
    append(r, modules, zx_object(r, keys, values, 5));
  }
  free(libraries);
  free(providers.items);
  return modules;
}

static const char *image_filename(Driver *d, const char *input) {
  char *path = source_text(&d->arena, input, strlen(input));
  host_normalize(path);
  const char *base = strrchr(path, '/');
  base = base ? base + 1 : path;
  const char *dot = strrchr(base, '.');
  size_t length = dot ? (size_t)(dot - base) : strlen(base);
  char *name = source_alloc(&d->arena, length + sizeof ".zx");
  memcpy(name, base, length);
  strcpy(name + length, ".zx");
  return name;
}

static const char *write_launch(Driver *d, const char *directory, const char *root,
                                const char *image, ZxValue libraries, int aot) {
  ZxRuntime *r = d->runtime;
  ZxValue keys[] = {zx_utf8(r, "root"), zx_utf8(r, "image"), zx_utf8(r, "libraries"),
                    zx_utf8(r, "aot")};
  ZxValue values[] = {zx_utf8(r, root), zx_utf8(r, image), libraries,
                      zx_utf8(r, "program.so")};
  ZxValue json = zx_json_stringify(r, zx_object(r, keys, values, aot ? 4 : 3));
  size_t length;
  char *bytes = zx_to_utf8_bytes(r, json, &length);
  const char *file = driver_path(d, directory, "launch.json");
  write_bytes(file, bytes, length);
  free(bytes);
  return file;
}

_Noreturn void driver_run_image(Driver *d, const char *input, CompilerImage image,
                                char **args, HostLock *package_lock) {
  int discover = 1;
  HostProviders providers = {0};
  const char *runner = prepare_runner(d, &discover, &providers);
  ZxValue modules = prepare_providers(d, NULL, discover, providers);

#ifdef _WIN32
  /* The Windows child opens its own files. Keep the configuration out of
   * the app's arguments, and remove both files after it has finished. */
  const char *scratch = driver_build_scratch(d);
  const char *name = image_filename(d, input);
  const char *file = driver_path(d, scratch, name);
  write_bytes(file, image.data, image.length);
  char *cwd = d->app_root ? NULL : host_realpath(".");
  if (!d->app_root && !cwd) {
    zx_error("cannot resolve application root");
  }
  const char *config =
      write_launch(d, scratch, d->app_root ? d->app_root : cwd, name, modules, 0);
  free(cwd);
  size_t size = sizeof(ZIRAN_RUN_CONFIG "=") + strlen(config);
  char *setting = source_alloc(&d->arena, size);
  snprintf(setting, size, ZIRAN_RUN_CONFIG "=%s", config);
  const char *environment[] = {setting, NULL};
  driver_argument(d, runner);
  driver_argument(d, file);
#else
  int image_fd = memory_file("ziran-image", image.data, image.length);
  pass_descriptors(d, image_fd, modules);
  driver_argument(d, input);
#endif
  for (size_t i = 0; args[i]; i++) {
    driver_argument(d, args[i]);
  }
  host_unlock(package_lock);
#ifdef _WIN32
  ZiranProcess process = {.argv = (const char *const *)d->args,
                          .environment = environment};
  ZiranProcessResult result;
  int failed = ziran_process_run(&process, &result);
  int error = errno;
  driver_remove_build(scratch);
  if (failed) {
    zx_error("cannot start %s: %s", runner, strerror(error));
  }
  exit(result.status);
#else
  execv(runner, d->args);
  zx_error("cannot start %s: %s", runner, strerror(errno));
#endif
}

#ifdef __linux__
#include "aot_cache.h"
#endif

void driver_aot(Driver *d, const char *output, CompilerImage image) {
#ifdef __linux__
  if (image.length < 4 || memcmp(image.data, "ZX03", 4)) {
    zx_error("AOT requires a linked ZX03 image");
  }
  driver_directory(output);
  const ZxProgram *program = &d->runtime->program;
  char digest[65], profile_digest[65];
  zx_sha256_hex((const char *)image.data, image.length, digest);
  signed char *heat = compiler_aot_profile(program, digest, profile_digest);
  const char *scratch = driver_build_scratch(d);
  const char *table = driver_path(d, scratch, "bindings.c");
  FILE *index = host_fopen(table, "wb");
  if (!index) {
    zx_error("cannot create AOT binding table");
  }
  if (heat) {
    fprintf(index,
            "__attribute__((visibility(\"default\")))\n"
            "const char zx_aot_profile_sha256[] = \"%s\";\n",
            profile_digest);
  }
  fprintf(index,
          "#include \"zx/native_abi.h\"\n"
          "__attribute__((visibility(\"default\")))\n"
          "int zx_bind_aot_v2(ZxRuntime *r, const char *digest, const uint32_t "
          "*layout, size_t bytes) {\n"
          "  if (!zx_same_native_layout(layout, bytes) || strcmp(digest, \"%s\") ||\n"
          "      r->program.function_count != %u) return 0;\n",
          digest, program->function_count);
  Driver cc = {0};
  driver_argument(&cc, provider_compiler(d));
  driver_argument(&cc, "-std=gnu11");
  driver_argument(&cc, heat ? "-O2" : "-O1");
  driver_argument(&cc, "-fPIC");
  driver_argument(&cc, "-fvisibility=hidden");
  driver_argument(&cc, "-shared");
  driver_argument(&cc, "-I");
  driver_argument(&cc, driver_path(d, d->root, "src"));
  driver_argument(&cc, table);
  for (uint32_t first = 0; first < program->function_count;) {
    uint32_t end = first;
    size_t ops = 0;
    do {
      ops += program->functions[end++].length;
    } while (end < program->function_count && ops < 4096);
    char name[48];
    snprintf(name, sizeof name, "functions-%u.c", first);
    const char *source = driver_path(d, scratch, name);
    FILE *file = host_fopen(source, "wb");
    if (!file) {
      zx_error("cannot create AOT source");
    }
    compiler_emit_group(file, program, first, end, heat);
    if (ferror(file) || fclose(file)) {
      zx_error("cannot finish AOT source");
    }
    driver_argument(&cc, source);
    fprintf(index,
            "  extern const ZxNative zx_group_%u[];\n"
            "  extern const ZxNative zx_numeric_group_%u[];\n"
            "  for (uint32_t i = %u; i < %u; ++i) {\n"
            "    r->program.functions[i].native = zx_group_%u[i - %u];\n"
            "    r->program.functions[i].numeric = zx_numeric_group_%u[i - %u];\n"
            "  }\n",
            first, first, first, end, first, first, first, first);
    first = end;
  }
  free(heat);
  fputs("  return 1;\n}\n", index);
  if (ferror(index) || fclose(index)) {
    zx_error("cannot finish AOT binding table");
  }
  driver_argument(&cc, "-lm");
  int status = aot_compile(d, &cc, scratch, output);
  free(cc.args);
  driver_remove_build(scratch);
  if (status) {
    zx_error("AOT compilation failed with status %d", status);
  }
#else
  (void)d;
  (void)output;
  (void)image;
  zx_error("ZX03 AOT packaging requires Linux");
#endif
}

void driver_package_host(Driver *d, const char *input, const char *output,
                         CompilerImage image) {
  int discover = 0;
  HostProviders providers = {0};
  const char *runner = prepare_runner(d, &discover, &providers);
  if (host_mkdirs(driver_path(d, output, "providers"))) {
    zx_error("cannot create package directory %s: %s", output, strerror(errno));
  }
  ZxValue libraries = prepare_providers(d, output, discover, providers);
  const char *copy = driver_path(d, output, strrchr(runner, '/') + 1);
  if (host_copy(runner, copy, 0) || host_executable(copy)) {
    zx_error("cannot package runner %s: %s", runner, strerror(errno));
  }
  const char *name = image_filename(d, input);
  const char *file = driver_path(d, output, name);
  write_bytes(file, image.data, image.length);
#ifdef __linux__
  driver_aot(d, driver_path(d, output, "program.so"), image);
  write_launch(d, output, ".", name, libraries, 1);
#else
  write_launch(d, output, ".", name, libraries, 0);
#endif
  puts(output);
}
