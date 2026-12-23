/* The launch digest store for resident image launches: `<apps root>/verified/`
   holds one marker file per verified digest. A digest enters the store when a
   launch fully checks its image; later launches of the same image skip the
   checked decode, as long as the same program reads it. The store lives under the
   application root, the same trust domain as the installed-app registry, so marker
   presence means the runtime itself completed a checked launch of exactly those bytes.
 */

#include "runtime.h"

#if defined(__linux__) && !defined(__ANDROID__)

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

/* The application root, shared with the installed-app registry (see
   src/zx/apps.c): an explicit ZIRAN_APPS_ROOT, or the XDG data home. */
static const char *verified_root(void) {
  static char root[4096];
  const char *override_root = getenv("ZIRAN_APPS_ROOT");
  if (override_root && *override_root) {
    return override_root;
  }
  const char *xdg = getenv("XDG_DATA_HOME");
  if (xdg && *xdg) {
    if (snprintf(root, sizeof root, "%s/ziran/apps", xdg) < (int)sizeof root) {
      return root;
    }
  }
  const char *home = getenv("HOME");
  if (!home || !*home) {
    return NULL;
  }
  if (snprintf(root, sizeof root, "%s/.local/share/ziran/apps", home) >=
      (int)sizeof root) {
    return NULL;
  }
  return root;
}

static int marker_path(const char digest[65], char *path, size_t size) {
  const char *root = verified_root();
  return root && snprintf(path, size, "%s/verified/%s", root, digest) < (int)size;
}

/* Names this program's file. Another reader may refuse what this one took, so a
   marker holds only for the file that wrote it. An update changes the time of the
   last change even when it keeps the file's own date. */
static int reader_identity(char *text, size_t size) {
  struct stat status;
  if (stat("/proc/self/exe", &status)) {
    return 0;
  }
  int length = snprintf(
      text, size, "%llx %llx %llx %llx %lx\n", (unsigned long long)status.st_dev,
      (unsigned long long)status.st_ino, (unsigned long long)status.st_size,
      (unsigned long long)status.st_ctim.tv_sec, (unsigned long)status.st_ctim.tv_nsec);
  return length > 0 && length < (int)size ? length : 0;
}

int zx_digest_verified(const char digest[65]) {
  char path[4200], reader[128], marker[128];
  int length = reader_identity(reader, sizeof reader);
  if (!length || !marker_path(digest, path, sizeof path)) {
    return 0;
  }
  int fd = open(path, O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC);
  if (fd < 0) {
    return 0;
  }
  ssize_t count = read(fd, marker, sizeof marker);
  close(fd);
  return count == length && !memcmp(marker, reader, (size_t)length);
}

void zx_digest_record(const char digest[65]) {
  char path[4200], reader[128];
  int length = reader_identity(reader, sizeof reader);
  const char *root = verified_root();
  if (!length || !marker_path(digest, path, sizeof path)) {
    return;
  }
  char store[4096];
  if (snprintf(store, sizeof store, "%s/verified", root) >= (int)sizeof store) {
    return;
  }
  if (mkdir(root, 0700) && errno != EEXIST) {
    return;
  }
  if (mkdir(store, 0700) && errno != EEXIST) {
    return;
  }
  /* A marker that is cut short, or mixed from two programs, vouches for nothing. */
  int fd = open(
      path, O_WRONLY | O_CREAT | O_TRUNC | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC, 0600);
  if (fd >= 0) {
    ssize_t written = write(fd, reader, (size_t)length);
    (void)written;
    close(fd);
  }
}

#else

/* No digest store on this host: every launch runs the checked decode. */
int zx_digest_verified(const char digest[65]) {
  (void)digest;
  return 0;
}

void zx_digest_record(const char digest[65]) {
  (void)digest;
}

#endif
