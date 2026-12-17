#ifndef ZIRAN_COMPILER_AOT_CACHE_H
#define ZIRAN_COMPILER_AOT_CACHE_H

/* Linux ZX01 sidecars share the private native cache and its per-key locks.
 * Never put host instructions, profile data or cache paths in the image. */
static int aot_checksum(const char *path, char digest[65]) {
  FILE *file = host_fopen(path, "rb");
  if (!file) {
    return 0;
  }
  ZxSha256 hash = zx_sha256_begin();
  char buffer[65536];
  size_t n;
  while ((n = fread(buffer, 1, sizeof buffer, file))) {
    zx_sha256_update(&hash, buffer, n);
  }
  int failed = ferror(file);
  if (fclose(file) || failed) {
    return 0;
  }
  zx_sha256_finish(hash, digest);
  return 1;
}

static void aot_key_file(Driver *d, ZxValue key, const char *path, const char *name) {
  char digest[65];
  if (!aot_checksum(path, digest)) {
    zx_error("cannot hash AOT input %s", path);
  }
  key_text(d, key, name);
  key_text(d, key, digest);
}

static const char *aot_cache_path(Driver *d, Driver *cc, const char *scratch) {
  const char *setting = driver_environment(d, "ZIRAN_ZX01_AOT_CACHE");
  if (setting && !strcmp(setting, "0")) {
    return NULL;
  }
  /* User toolchain wrappers and include overrides may have hidden inputs. */
  if (strcmp(cc->args[0], "clang") || getenv("CPATH") || getenv("C_INCLUDE_PATH") ||
      getenv("GCC_EXEC_PREFIX") || getenv("COMPILER_PATH") || getenv("LIBRARY_PATH")) {
    return NULL;
  }
  char *compiler = host_find_program(cc->args[0]);
  if (!compiler) {
    return NULL;
  }
  ZxValue key = zx_array(d->runtime, NULL, 0);
  key_text(d, key, "zx-llvm-aot-1");
  key_text(d, key, host_abi(d));
  aot_key_file(d, key, compiler, compiler);
  free(compiler);
  Driver probe = {0};
  driver_argument(&probe, cc->args[0]);
  driver_argument(&probe, "-dumpmachine");
  key_text(d, key, driver_capture(&probe));
  /* Include the target's enabled ISA macros and toolchain version. The AOT
   * command never uses -march=native. Runtime-dispatched kernels stay portable. */
  driver_argument(&probe, cc->args[0]);
  driver_argument(&probe, "-dM");
  driver_argument(&probe, "-E");
  driver_argument(&probe, "-x");
  driver_argument(&probe, "c");
  driver_argument(&probe, "/dev/null");
  key_text(d, key, driver_capture(&probe));
  source_free(&probe.arena);
  free(probe.args);
  /* The IR contains both image and training digests. The runtime adapter
   * is also an input even when its ABI headers have not changed. */
  aot_key_file(d, key, driver_path(d, d->root, "src/zx/compiled.c"), "compiled.c");
  aot_key_file(d, key, driver_path(d, d->root, "src/zx/instructions.def"),
               "instructions.def");
  size_t prefix = strlen(scratch);
  for (size_t i = 0; i < cc->count; ++i) {
    const char *arg = cc->args[i];
    if (!strncmp(arg, scratch, prefix) && arg[prefix] == '/') {
      aot_key_file(d, key, arg, arg + prefix + 1);
    } else {
      key_text(d, key, arg);
    }
  }
  char name[80];
  snprintf(name, sizeof name, "aot-%s.so", key_digest(d, key));
  return driver_path(d, cache_directory(d), name);
}

static int aot_valid(const char *path, const char *receipt) {
  HostFileInfo st;
  if (host_stat(path, 0, &st) || st.kind != HOST_FILE || !st.size ||
      host_stat(receipt, 0, &st) || st.kind != HOST_FILE || st.size != 64) {
    return 0;
  }
  FILE *file = host_fopen(receipt, "rb");
  if (!file) {
    return 0;
  }
  char expected[64], actual[65];
  size_t n = fread(expected, 1, sizeof expected, file);
  return !fclose(file) && n == sizeof expected && aot_checksum(path, actual) &&
         !memcmp(expected, actual, sizeof expected);
}

static char *aot_stage(Driver *d, const char *path) {
  size_t size = strlen(path) + sizeof ".XXXXXX";
  char *temporary = source_alloc(&d->arena, size);
  snprintf(temporary, size, "%s.XXXXXX", path);
  FILE *file = host_temp_file(temporary);
  if (!file || fclose(file)) {
    zx_error("cannot stage AOT library %s", path);
  }
  return temporary;
}

static int aot_compile(Driver *d, Driver *cc, const char *scratch, const char *output) {
  const char *path = aot_cache_path(d, cc, scratch);
  driver_argument(cc, "-o");
  if (!path) {
    driver_argument(cc, output);
    return driver_run_status(cc);
  }
  size_t size = strlen(path) + sizeof ".sha256";
  char *receipt = source_alloc(&d->arena, size);
  snprintf(receipt, size, "%s.sha256", path);
  HostLock *lock = lock_provider(d, path);
  if (!aot_valid(path, receipt)) {
    char *temporary = aot_stage(d, path);
    driver_argument(cc, temporary);
    int status = driver_run_status(cc);
    char digest[65];
    if (status || !aot_checksum(temporary, digest) || host_rename(temporary, path)) {
      host_unlink(temporary);
      host_unlock(lock);
      return status ? status : 1;
    }
    char *next = aot_stage(d, receipt);
    FILE *file = host_fopen(next, "wb");
    int failed = !file || fwrite(digest, 1, 64, file) != 64;
    if ((file && fclose(file)) || failed || host_rename(next, receipt)) {
      host_unlink(next);
      host_unlock(lock);
      return 1;
    }
  }
  char *copy = aot_stage(d, output);
  int failed = host_copy(path, copy, 1) || host_rename(copy, output);
  if (failed) {
    host_unlink(copy);
  }
  host_unlock(lock);
  return failed;
}
#endif
