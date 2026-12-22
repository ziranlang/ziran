/* Host file loading for load.c. Memory-only ports do not include this file. */
#include "image.h"
#ifdef _WIN32
#include "windows/host.h"
#else
#include "posix/image.h"
#include <fcntl.h>
#include <sched.h>
#endif

static void release_image_file(const unsigned char *bytes, size_t size) {
#ifdef _WIN32
  (void)size;
  UnmapViewOfFile(bytes);
#else
  munmap((void *)(uintptr_t)bytes, size);
#endif
}

/* Launches a mapped image file. The launch digest store decides whether this
   image skips the header checks: a recorded digest had its headers checked
   when the image was first launched. Function bodies are checked on their
   first call in every launch, so a body the first launch never ran is still
   checked before it runs. */
static void launch_image(ZxRuntime *r, const unsigned char *bytes, size_t size,
                         const char *name, const ZxImageBindings *bindings) {
  (void)name;
  /* Retain ownership even if validation throws before creating the reader. */
  r->program.mapped = bytes;
  r->program.mapped_size = size;
  r->program.release_image = release_image_file;
#if defined(__linux__) && !defined(__ANDROID__)
  char digest[65];
  zx_sha256_hex((const char *)bytes, size, digest);
  if (zx_digest_verified(digest)) {
    zx_load_resident_trusted(r, bytes, size, bindings);
    return;
  }
  zx_load_resident(r, bytes, size, bindings);
  zx_digest_record(digest);
#else
  /* No digest store on this host: every launch runs the checked decode. */
  zx_load_resident(r, bytes, size, bindings);
#endif
}

void zx_load_image_fd(ZxRuntime *r, int fd, const char *name,
                      const ZxImageBindings *bindings) {
#ifdef _WIN32
  (void)fd;
  zx_load_image_file(r, name, bindings);
#else
  size_t size = 0;
  unsigned char *bytes = zx_posix_map_file(fd, name, &size);
  launch_image(r, bytes, size, name, bindings);
#endif
}

void zx_load_image_file(ZxRuntime *r, const char *path,
                        const ZxImageBindings *bindings) {
#ifdef _WIN32
  size_t size;
  const void *bytes = zx_windows_map_file(path, &size);
  if (!bytes) {
    zx_error("cannot open %s", path);
  }
  launch_image(r, bytes, size, path, bindings);
#else
  int fd = open(path, O_RDONLY);
  if (fd < 0) {
    zx_error("cannot open %s", path);
  }
  zx_load_image_fd(r, fd, path, bindings);
#endif
}

void zx_load_file(ZxRuntime *r, const char *path) {
#ifdef _WIN32
  size_t length;
  const void *bytes = zx_windows_map_file(path, &length);
  if (!bytes) {
    zx_error("cannot open %s", path);
  }
  zx_load(r, bytes, length);
  UnmapViewOfFile(bytes);
#else
  FILE *f = fopen(path, "rb");
  if (!f) {
    zx_error("cannot open %s", path);
  }
  if (fseek(f, 0, SEEK_END) || ftell(f) < 0) {
    zx_error("cannot read %s", path);
  }
  long n = ftell(f);
  if (fseek(f, 0, SEEK_SET)) {
    zx_error("cannot read %s", path);
  }
  unsigned char *bytes = alloc((size_t)n, 1);
  if (fread(bytes, 1, (size_t)n, f) != (size_t)n || fclose(f)) {
    zx_error("cannot read %s", path);
  }
  zx_load(r, bytes, (size_t)n);
  free(bytes);
#endif
}
