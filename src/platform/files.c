#include "files.h"
#include <errno.h>
#include <stdlib.h>
#include <string.h>

int host_absolute(const char *path) {
  return host_root_length(path) != 0;
}

int host_parent(char *path) {
  host_normalize(path);
  size_t root = host_root_length(path), end = strlen(path);
  while (end > root && path[end - 1] == '/') {
    end--;
  }
  if (end == root) {
    return 0;
  }
  while (end > root && path[end - 1] != '/') {
    end--;
  }
  while (end > root && path[end - 1] == '/') {
    end--;
  }
  if (!end) {
    return 0;
  }
  path[end] = 0;
  return 1;
}

int host_exists(const char *path) {
  HostFileInfo info;
  return !host_stat(path, 1, &info);
}

int host_mkdirs(const char *path) {
  char *copy = malloc(strlen(path) + 1);
  if (!copy) {
    return -1;
  }
  strcpy(copy, path);
  host_normalize(copy);
  size_t root = host_root_length(copy);
  for (char *p = copy + root;; p++) {
    if (*p && *p != '/') {
      continue;
    }
    char end = *p;
    *p = 0;
    if (p != copy + root && p[-1] != '/' && host_mkdir(copy, 0755)) {
      HostFileInfo info;
      if (errno != EEXIST || host_stat(copy, 1, &info) || info.kind != HOST_DIRECTORY) {
        free(copy);
        return -1;
      }
    }
    if (!end) {
      break;
    }
    *p = end;
  }
  free(copy);
  return 0;
}

static char *child_path(const char *dir, const char *name) {
  size_t size = strlen(dir) + strlen(name) + 2;
  char *path = malloc(size);
  if (path) {
    snprintf(path, size, "%s/%s", dir, name);
  }
  return path;
}

enum TreeAction { REMOVE_TREE, PRUNE_EMPTY, COPY_TREE };

/* Install transactions contain only directories and verified regular files.
   Refuse unexpected links during a cross-volume copy. Cleanup removes links
   themselves, never their targets. */
static int walk(const char *path, const char *to, enum TreeAction action) {
  HostFileInfo info;
  if (host_stat(path, 0, &info)) {
    return action == REMOVE_TREE && errno == ENOENT ? 0 : -1;
  }
  if (info.kind != HOST_DIRECTORY) {
    if (action == COPY_TREE) {
      if (info.kind != HOST_FILE) {
        errno = EINVAL;
        return -1;
      }
      return host_copy(path, to, 1);
    }
    return action == REMOVE_TREE ? host_unlink(path) : 0;
  }
  if (action == COPY_TREE && host_mkdir(to, 0755)) {
    return -1;
  }
  char **names;
  int count = host_list(path, &names);
  if (count < 0) {
    return -1;
  }
  int error = 0;
  for (int i = 0; i < count; i++) {
    if (!error) {
      char *child = child_path(path, names[i]);
      char *target = to ? child_path(to, names[i]) : NULL;
      if (!child || (to && !target)) {
        error = ENOMEM;
      } else if (walk(child, target, action)) {
        error = errno ? errno : EIO;
      }
      free(child);
      free(target);
    }
    free(names[i]);
  }
  free(names);
  if (error) {
    errno = error;
    return -1;
  }
  if (action == COPY_TREE || !host_rmdir(path)) {
    return 0;
  }
  return action == PRUNE_EMPTY && (errno == ENOTEMPTY || errno == EEXIST) ? 0 : -1;
}

int host_remove_tree(const char *path) {
  return walk(path, NULL, REMOVE_TREE);
}

int host_prune_empty(const char *path) {
  return walk(path, NULL, PRUNE_EMPTY);
}

int host_copy_tree(const char *from, const char *to) {
  return walk(from, to, COPY_TREE);
}
