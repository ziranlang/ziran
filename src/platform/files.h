#ifndef ZIRAN_PLATFORM_FILES_H
#define ZIRAN_PLATFORM_FILES_H

#include <stdint.h>
#include <stdio.h>

/* Paths are UTF-8. Returned paths use '/' and are freed by the caller.
   Operations return 0 on success and -1 with errno on failure, except for
   predicates, pointer results (NULL on failure), and host_list. */
typedef struct HostLock HostLock;

typedef struct {
  enum { HOST_OTHER, HOST_FILE, HOST_DIRECTORY, HOST_LINK } kind;

  uint64_t size;
  int64_t changed_ns;
#ifndef _WIN32
  uint64_t device, inode;
#endif
} HostFileInfo;

char *host_realpath(const char *path);
char *host_find_program(const char *command);
char *host_executable_path(void);
void host_normalize(char *path);
char *host_home(void);
char *host_cache_home(void);
char *host_config_home(void);
size_t host_root_length(const char *path);
int host_absolute(const char *path);
/* Shorten a path in place. Return false if there is no parent. */
int host_parent(char *path);
int host_stat(const char *path, int follow, HostFileInfo *info);
int host_exists(const char *path);
int host_readable(const char *path);
/* Returns 1 for matching identities, 0 for different or absent files, -1 on error. */
int host_same_file(const char *left, const char *right);
int host_same_mount(const char *left, const char *right);
int host_writable_directory(const char *path);
int host_private_directory(const char *path);

FILE *host_fopen(const char *path, const char *mode);
FILE *host_tmpfile(void);
/* Map only regular files, never following a link in the final component.
   Empty files produce a non-NULL view of length zero. */
const char *host_map_regular(const char *path, size_t *length);
void host_unmap(const char *bytes, size_t length);
HostLock *host_lock(const char *path, int directory, int exclusive);
void host_unlock(HostLock *lock);

/* Templates end in XXXXXX. The generated name replaces the template. */
FILE *host_temp_file(char *pattern);
int host_temp_dir(char *pattern);
int host_mkdir(const char *path, int mode);
int host_mkdirs(const char *path);
int host_rename(const char *from, const char *to);
int host_unlink(const char *path);
int host_rmdir(const char *path);
int host_executable(const char *path);
int host_mode(const char *path, int mode);
int host_copy(const char *from, const char *to, int preserve_mode);
/* Returns the sorted count excluding . and .., or -1. Free names individually
   and then free the array. Tree operations do not traverse symbolic links. */
int host_list(const char *path, char ***names);
#if !defined(_WIN32) && !defined(ZX_PORTABLE)
/* Free the parallel kind array after use. HOST_OTHER needs host_stat. */
int host_list_kinds(const char *path, char ***names, unsigned char **kinds);
#endif
int host_remove_tree(const char *path);
int host_prune_empty(const char *path);
int host_copy_tree(const char *from, const char *to);

#endif
