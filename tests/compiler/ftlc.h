#ifndef ZIRAN_TESTS_COMPILER_FTLC_H
#define ZIRAN_TESTS_COMPILER_FTLC_H

/* Linux calls that FTLC's C library does not declare (rysana-os/ftlc issues
 * 51, 598 and 600). Include this before every source of an FTLC build. The
 * private names keep working when a later FTLC adds its own declarations.
 * The compiler needs FTLC 0.4.28 or later, which has scandir. */

#ifndef __FTLC__
#error "ftlc.h is only for FTLC builds"
#endif
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif

#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/types.h>
#include <unistd.h>

/* FTLC 0.4.28 exposes only part of the Linux x86-64 errno ABI. The
 * compiler needs the complete public names, including aliases, when
 * constructing an image's errno table. Keep kernel numbering here. */
#if defined(__linux__) && defined(__x86_64__)
#define EDEADLOCK EDEADLK
#define ECHRNG 44
#define EL2NSYNC 45
#define EL3HLT 46
#define EL3RST 47
#define ELNRNG 48
#define EUNATCH 49
#define ENOCSI 50
#define EL2HLT 51
#define EBADE 52
#define EBADR 53
#define EXFULL 54
#define ENOANO 55
#define EBADRQC 56
#define EBADSLT 57
#define EBFONT 59
#define ENOPKG 65
#define EREMOTE 66
#define EADV 68
#define ESRMNT 69
#define ECOMM 70
#define EDOTDOT 73
#define ENOTUNIQ 76
#define EBADFD 77
#define EREMCHG 78
#define ELIBACC 79
#define ELIBBAD 80
#define ELIBSCN 81
#define ELIBMAX 82
#define ELIBEXEC 83
#define ERESTART 85
#define ESTRPIPE 86
#define EUSERS 87
#define ETOOMANYREFS 109
#define EUCLEAN 117
#define ENOTNAM 118
#define ENAVAIL 119
#define EISNAM 120
#define EREMOTEIO 121
#define ENOMEDIUM 123
#define EMEDIUMTYPE 124
#define ENOKEY 126
#define EKEYEXPIRED 127
#define EKEYREVOKED 128
#define EKEYREJECTED 129
#define ERFKILL 132
#endif

#ifndef SYS_mkdirat
#ifdef __x86_64__
#define SYS_mkdirat 258
#else
#define SYS_mkdirat 34
#endif
#endif
#ifndef SYS_renameat2
#ifdef __x86_64__
#define SYS_renameat2 316
#else
#define SYS_renameat2 276
#endif
#endif

static inline int zx_ftlc_mkdirat(int directory, const char *path, mode_t mode) {
  return (int)syscall(SYS_mkdirat, directory, path, mode);
}

static inline int zx_ftlc_renameat(int from, const char *source, int to,
                                   const char *target) {
  return (int)syscall(SYS_renameat2, from, source, to, target, 0);
}

static inline int zx_ftlc_close_range(unsigned first, unsigned last, int flags) {
  return (int)syscall(SYS_close_range, first, last, flags);
}

/* telldir reports the entry this thread read last, so call it directly after
 * readdir. seekdir needs a stream that has not been read yet. */
static _Thread_local long zx_ftlc_directory_position;

static inline struct dirent *zx_ftlc_readdir(DIR *directory) {
  struct dirent *entry = readdir(directory);
  if (entry) {
    zx_ftlc_directory_position = (long)entry->d_off;
  }
  return entry;
}

static inline long zx_ftlc_telldir(DIR *directory) {
  (void)directory;
  return zx_ftlc_directory_position;
}

static inline void zx_ftlc_seekdir(DIR *directory, long position) {
  lseek(dirfd(directory), position, SEEK_SET);
}

#define mkdirat zx_ftlc_mkdirat
#define renameat zx_ftlc_renameat
#define close_range zx_ftlc_close_range
#define readdir zx_ftlc_readdir
#define telldir zx_ftlc_telldir
#define seekdir zx_ftlc_seekdir

#endif
