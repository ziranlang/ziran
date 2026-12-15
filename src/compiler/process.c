#define _GNU_SOURCE
#include "driver.h"
#include "packages.h"
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include "../platform/process.h"
#include <unistd.h>
#include "../platform/compat.h"

void driver_argument(Driver *d, const char *arg) {
  if (d->count + 1 >= d->capacity) {
    d->capacity = d->capacity ? d->capacity * 2 : 64;
    d->args = realloc(d->args, d->capacity * sizeof *d->args);
    if (!d->args) {
      zx_error("out of memory");
    }
  }
  d->args[d->count++] = (char *)arg;
  d->args[d->count] = NULL;
}

static ZiranProcessResult command(Driver *d, int capture) {
  ZiranProcess process = {.argv = (const char *const *)d->args,
                          .capture_output = capture};
  ZiranProcessResult result;
  if (ziran_process_run(&process, &result)) {
    zx_error("cannot start %s: %s", d->args[0], strerror(errno));
  }
  d->count = 0;
  return result;
}

int driver_run_status(Driver *d) {
  ZiranProcessResult result = command(d, 0);
  free(result.output);
  return result.status;
}

void driver_run(Driver *d) {
  int status = driver_run_status(d);
  if (status) {
    zx_error("%s exited with status %d", d->args[0], status);
  }
}

char *driver_capture(Driver *d) {
  ZiranProcessResult result = command(d, 1);
  if (result.status) {
    free(result.output);
    zx_error("%s exited with status %d", d->args[0], result.status);
  }
  char *text = source_text(&d->arena, result.output, result.length);
  free(result.output);
  return text;
}

char *driver_path(Driver *d, const char *directory, const char *name) {
  char *path = host_absolute(name) ? source_text(&d->arena, name, strlen(name))
                                   : package_path(&d->arena, directory, name);
  host_normalize(path);
  return path;
}

char *driver_read(Driver *d, const char *file, size_t *length) {
  FILE *in = host_fopen(file, "rb");
  if (!in) {
    zx_error("cannot read %s", file);
  }
  if (fseek(in, 0, SEEK_END) || ftell(in) < 0) {
    zx_error("cannot size %s", file);
  }
  long n = ftell(in);
  rewind(in);
  char *out = source_alloc(&d->arena, n + 1);
  if (fread(out, 1, n, in) != (size_t)n || fclose(in)) {
    zx_error("cannot read %s", file);
  }
  if (length) {
    *length = n;
  }
  return out;
}

void driver_directory(const char *path) {
  char *copy = strdup(path);
  if (!copy) {
    zx_error("out of memory");
  }
  if (host_parent(copy) && host_mkdirs(copy)) {
    zx_error("cannot create %s: %s", copy, strerror(errno));
  }
  free(copy);
}

CompilerImage driver_encode_zx03(Driver *d) {
  ZxValue android = package_android_entries(d->runtime, &d->arena, d->sdk_lock);
  return zx_encode_graph(&d->runtime->program, d->runtime, android);
}

void driver_write_image(const ZxProgram *p, const char *file) {
  driver_directory(file);
  FILE *out = host_fopen(file, "wb");
  if (!out) {
    zx_error("cannot open %s", file);
  }
  CompilerImage image = zx_encode_graph(p, NULL, zx_void());
  if (fwrite(image.data, 1, image.length, out) != image.length || fclose(out)) {
    zx_error("cannot write %s", file);
  }
  free(image.data);
}

/* Find ownership even for standalone modules without package dependencies. */
const char *driver_project(Driver *d, const char *directory) {
  char *resolved = host_realpath(directory);
  if (!resolved) {
    zx_error("cannot resolve project directory %s", directory);
  }
  char *path = source_text(&d->arena, resolved, strlen(resolved));
  free(resolved);
  const char *original = source_text(&d->arena, path, strlen(path));
  for (;;) {
    if (host_exists(driver_path(d, path, "ziran.toml")) ||
        host_exists(driver_path(d, path, ".git"))) {
      return path;
    }
    if (!host_parent(path)) {
      return original;
    }
  }
}

void driver_remove_build(const char *path) {
  if (host_remove_tree(path)) {
    zx_error("cannot remove build path %s: %s", path, strerror(errno));
  }
}

char *driver_build_scratch(Driver *d) {
  const char *project = d->project_root ? d->project_root : d->root;
  const char *cache = package_project_cache(&d->arena, project);
  char *scratch = driver_path(d, cache, "build/operation-XXXXXX");
  driver_directory(scratch);
  if (host_temp_dir(scratch)) {
    zx_error("cannot create build cache %s: %s", scratch, strerror(errno));
  }
  return scratch;
}
