/* The launch digest store for resident image launches: `<apps root>/verified/`
   holds one marker file per verified digest. A digest enters the store when a
   launch fully checks its image; later launches of the same image skip the
   checked decode. The store lives under the application root, the same trust
   domain as the installed-app registry, so marker presence means the runtime
   itself completed a checked launch of exactly those bytes. */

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

int zx_digest_verified(const char digest[65]) {
  char path[4200];
  const char *root = verified_root();
  if (!root || snprintf(path, sizeof path, "%s/verified/%s", root, digest) >=
                   (int)sizeof path) {
    return 0;
  }
  struct stat status;
  return !stat(path, &status) && S_ISREG(status.st_mode);
}

void zx_digest_record(const char digest[65]) {
  char path[4200];
  const char *root = verified_root();
  if (!root || snprintf(path, sizeof path, "%s/verified/%s", root, digest) >=
                   (int)sizeof path) {
    return;
  }
  /* Create the store directory, then drop an exclusive marker. Races are
     harmless: another process recording the same digest loses the O_EXCL
     race and the marker already says what this one would. */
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
  int fd = open(path, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW, 0600);
  if (fd >= 0) {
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
