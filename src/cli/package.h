#ifndef ZIRAN_PACKAGE_H
#define ZIRAN_PACKAGE_H

#include <stddef.h>

#include "bundle_internal.h"

/* A loaded application bundle: parsed model plus the original bytes. */
typedef struct {
  Bundle b;
  unsigned char *data;
  size_t len;
} PkgBundle;

PkgBundle *pkg_load(const char *path);
const char *pkg_meta(const Bundle *b, const char *key);
const char *pkg_require(const Bundle *b, const char *key);
const Asset *pkg_asset(const Bundle *b, int id);
const char *asset_extension(int format);

void pkg_write(const char *path, const void *data, size_t len, int mode);
void pkg_copy(const char *from, const char *to, int mode);
void pkg_mkdir_p(const char *path);
char *pkg_temp_dir(const char *prefix);
void pkg_remove_tree(const char *path);
char *pkg_path(char *buf, size_t cap, const char *left, const char *right);
void pkg_resolve_output(const char *path, char *abs, size_t cap);

int pkg_have_command(const char *name);
char **pkg_env(const char *key, const char *value, ...);
int pkg_run(char *const argv[], char *const envp[]);
char *pkg_capture(char *const argv[], int *status, int merge_stderr);

#endif
