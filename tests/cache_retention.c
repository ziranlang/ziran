#define _GNU_SOURCE
#define CACHE_HIGH UINT64_C(32768)
#define CACHE_SCAN_PAUSE (getenv("RETENTION_PAUSE") ? 3600 : 0)
#define CACHE_LOW UINT64_C(16384)
#define CACHE_COMPILER_NAME "retention-legacy"
#define CACHE_BOOTSTRAP_NAME "retention-bootstrap.py"
#define CACHE_TRANSLATOR_NAME "retention-translator"
#include <dirent.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <time.h>
static struct dirent *retention_readdir(DIR *dir);
static int retention_flock(int fd, int operation);
static int retention_fstatvfs(int fd, struct statvfs *fs);
static time_t retention_time(time_t *result);
#undef readdir
#define readdir retention_readdir
#define flock retention_flock
#define fstatvfs retention_fstatvfs
#define time retention_time
#include "../src/compiler/driver/cache_retention.h"
#undef readdir
#ifdef __FTLC__
#define readdir zx_ftlc_readdir
#endif
#undef flock
#undef fstatvfs
#undef time

/* Change times cannot be set, so let the policy run some hours later. */
static time_t retention_time(time_t *result) {
  const char *hours = getenv("RETENTION_HOURS_LATER");
  return time(result) + (hours ? atoi(hours) * 3600 : 0);
}

/* A filesystem mounted without access times. */
static int retention_fstatvfs(int fd, struct statvfs *fs) {
  int status = fstatvfs(fd, fs);
  if (!status && getenv("RETENTION_NOATIME")) {
    fs->f_flag |= CACHE_NOATIME;
  }
  return status;
}

static int pause_scan;
static int slow_scan;
static int fail_scan;
static struct stat pause_directory;
static int pause_delete, count_leases, leases;
static struct stat pause_lease;

/* Suspend between candidate discovery and exclusive acquisition. */
static int retention_flock(int fd, int operation) {
  struct stat st;
  if ((pause_delete || count_leases) && (operation & LOCK_EX) && !fstat(fd, &st) &&
      st.st_dev == pause_lease.st_dev && st.st_ino == pause_lease.st_ino) {
    ++leases;
    if (!pause_delete) {
      return flock(fd, operation);
    }
    pause_delete = 0;
    puts("ready");
    fflush(stdout);
    getchar();
  }
  return flock(fd, operation);
}

/* Pause real enumeration under its actual maintenance lease. */
static struct dirent *retention_readdir(DIR *dir) {
  struct stat st;
  if (fail_scan && !fstat(dirfd(dir), &st) && st.st_dev == pause_directory.st_dev &&
      st.st_ino == pause_directory.st_ino) {
    fail_scan = 0;
    errno = EIO;
    return NULL;
  }
  if (slow_scan && !fstat(dirfd(dir), &st) && st.st_dev == pause_directory.st_dev &&
      st.st_ino == pause_directory.st_ino) {
    struct timespec delay = {0, 1000000};
    nanosleep(&delay, NULL);
  }
  if (pause_scan && !fstat(dirfd(dir), &st) && st.st_dev == pause_directory.st_dev &&
      st.st_ino == pause_directory.st_ino) {
    pause_scan = 0;
    puts("ready");
    fflush(stdout);
    getchar();
  }
  return readdir(dir);
}
#ifdef __linux__
#include <sys/prctl.h>
#endif

int main(int argc, char **argv) {
  if (argc > 1 && !strncmp(argv[1], "legacy", 6)) {
#ifdef __linux__
    if (!strcmp(argv[1], "legacy-private")) {
      prctl(PR_SET_DUMPABLE, 0);
    }
#endif
    puts("ready");
    fflush(stdout);
    getchar();
    return 0;
  }
  if (argc > 2 && !strcmp(argv[1], "pause-scan")) {
    if (stat(argv[2], &pause_directory)) {
      return 1;
    }
    pause_scan = 1;
    cache_force = 1;
  }
  if (argc > 1 && !strcmp(argv[1], "maintain")) {
    cache_force = 1;
  }
  if (argc > 2 && (!strcmp(argv[1], "slow") || !strcmp(argv[1], "slow-maintain"))) {
    if (stat(argv[2], &pause_directory)) {
      return 1;
    }
    slow_scan = 1;
    cache_force = !strcmp(argv[1], "slow-maintain");
  }
  if (argc > 2 && !strcmp(argv[1], "fail-once")) {
    if (stat(argv[2], &pause_directory)) {
      return 1;
    }
    fail_scan = 1;
  }
  if (argc > 2 && (!strcmp(argv[1], "pause-delete") || !strcmp(argv[1], "leases"))) {
    if (stat(argv[2], &pause_lease)) {
      return 1;
    }
    count_leases = !strcmp(argv[1], "leases");
    pause_delete = !count_leases;
    cache_force = 1;
  }
  cache_begin();
  if (count_leases) {
    printf("%d\n", leases);
  }
  cache_force = 0;
  if (argc > 1 && (!strcmp(argv[1], "once") || !strcmp(argv[1], "fail-once"))) {
    _exit(0);
  }
  if (argc > 1 && !strcmp(argv[1], "hold")) {
    puts("ready");
    fflush(stdout);
    getchar();
  }
  if (argc > 1 && !strcmp(argv[1], "descendant")) {
    pid_t pid = fork();
    if (pid < 0) {
      return 1;
    }
    if (!pid) {
      puts("ready");
      fflush(stdout);
      getchar();
      _exit(0);
    }
  }
  return 0;
}
