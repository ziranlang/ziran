#ifndef ZIRAN_POSIX_IMAGE_H
#define ZIRAN_POSIX_IMAGE_H

#include "zx/runtime.h"
#include "zx/image.h"
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

/* File-backed pages can be reclaimed while the decoder constructs the VM.
 * No input buffer or mapping remains live during execution. */
static inline void *zx_posix_map_file(int fd, const char *path, size_t *length) {
  struct stat status;
  if (fd < 0 || fstat(fd, &status) || !S_ISREG(status.st_mode) || status.st_size <= 0 ||
      (uintmax_t)status.st_size > SIZE_MAX) {
    zx_error("cannot read %s", path);
  }
  *length = (size_t)status.st_size;
  void *bytes = mmap(NULL, *length, PROT_READ, MAP_PRIVATE, fd, 0);
  close(fd);
  if (bytes == MAP_FAILED) {
    zx_error("cannot map %s", path);
  }
  return bytes;
}

static inline void zx_posix_load_image(ZxRuntime *r, int fd, const char *path,
                                       const ZxImageBindings *bindings) {
  size_t length;
  void *bytes = zx_posix_map_file(fd, path, &length);
  zx_load_image(r, bytes, length, NULL, bindings);
  munmap(bytes, length);
}

#endif
