#ifndef ZIRAN_FILESYSTEM_H
#define ZIRAN_FILESYSTEM_H

/* The portable C file namespace lives in the ZX image. Open streams retain
 * the file independently of its name, so rename and unlink preserve handles.
 * Files in the embedding system require the explicit files service. */
typedef struct __c_file {
  char *name;
  unsigned char *data;
  size_t capacity, length, handles;
  int directory;
  long modified, accessed, changed;
  unsigned long ino;
  unsigned mode;
  size_t aliases;
  char *symlink;
  struct __c_file *inode;
  struct __c_file *next;
} __c_file;

__c_file *__c_files;
static char __c_cwd[FILENAME_MAX] = "/";
static __c_file __c_root = {.name = "/", .directory = 1, .mode = 0040755, .ino = 1};
static unsigned long __c_next_ino = 2;

/* Hard links keep the underlying file alive after its original name is gone. */
static inline __c_file *__c_inode(__c_file *entry) {
  return entry && entry->inode ? entry->inode : entry;
}

double __zxv_now(void);

static inline long __c_file_time(void) {
  return (long)(__zxv_now() / 1000.0);
}

static inline __c_file **__c_lookup(const char *path) {
  __c_file **entry = &__c_files;
  while (*entry && strcmp((*entry)->name, path)) {
    entry = &(*entry)->next;
  }
  return entry;
}

static inline __c_file *__c_at(const char *path) {
  return !strcmp(path, "/") ? &__c_root : *__c_lookup(path);
}

/* Resolve each directory while traversing, including before '..'. The final
 * component may be absent when creating or renaming a file. */
static inline int __c_resolve_ex(const char *path, char *out, int follow, int missing,
                                 int depth) {
  if (depth > 40) {
    return -2;
  }
  if (!path || !*path) {
    return -1;
  }
  strcpy(out, *path == '/' ? "/" : __c_cwd);
  size_t used = strlen(out);
  while (*path) {
    while (*path == '/') {
      path++;
    }
    if (!*path) {
      break;
    }
    const char *part = path;
    while (*path && *path != '/') {
      path++;
    }
    size_t n = path - part;
    if (n == 1 && part[0] == '.') {
      continue;
    }
    if (n == 2 && part[0] == '.' && part[1] == '.') {
      while (used > 1 && out[used - 1] != '/') {
        used--;
      }
      if (used > 1) {
        used--;
      }
      out[used] = 0;
      continue;
    }
    size_t parent_len = used;
    if (used > 1) {
      used++;
    }
    if (used >= FILENAME_MAX || n >= FILENAME_MAX - used) {
      return -1;
    }
    out[used - 1] = '/';
    memcpy(out + used, part, n);
    used += n;
    out[used] = 0;
    __c_file *entry = __c_at(out);
    if (entry && entry->symlink && (follow || *path)) {
      const char *target = entry->symlink;
      size_t prefix = target[0] == '/' ? 0 : parent_len;
      size_t length = prefix + strlen(target) + strlen(path) + 2;
      if (length > FILENAME_MAX + 1) {
        return -1;
      }
      char *expanded = malloc(length);
      if (!expanded) {
        return -1;
      }
      memcpy(expanded, out, prefix);
      if (prefix > 1) {
        expanded[prefix++] = '/';
      }
      strcpy(expanded + prefix, target);
      strcat(expanded, path);
      int status = __c_resolve_ex(expanded, out, follow, missing, depth + 1);
      free(expanded);
      return status;
    }
    if (*path && (entry ? !entry->directory : !missing)) {
      return -1;
    }
  }
  return 0;
}

static inline int __c_resolve(const char *path, char *out) {
  return __c_resolve_ex(path, out, 1, 0, 0);
}

static inline int __c_entry_name(const char *path, char *out) {
  return __c_resolve_ex(path, out, 0, 0, 0);
}

static inline __c_file *__c_stat(const char *path) {
  char name[FILENAME_MAX];
  return __c_resolve(path, name) ? NULL : __c_inode(__c_at(name));
}

static inline __c_file *__c_create(const char *name, int directory) {
  __c_file *file = calloc(1, sizeof(__c_file));
  if (!file) {
    return NULL;
  }
  file->name = malloc(strlen(name) + 1);
  if (!file->name) {
    free(file);
    return NULL;
  }
  strcpy(file->name, name);
  file->directory = directory;
  file->modified = file->accessed = file->changed = __c_file_time();
  file->mode = directory ? 0040755 : 0100644;
  file->ino = __c_next_ino++;
  file->next = __c_files;
  __c_files = file;
  return file;
}

static inline int __c_link(const char *target, const char *name, int symbolic) {
  char path[FILENAME_MAX];
  if (!*target || __c_entry_name(name, path) || __c_at(path)) {
    return -1;
  }
  __c_file *inode = symbolic ? NULL : __c_stat(target);
  if (!symbolic && (!inode || inode->directory)) {
    return -1;
  }
  char *dest = NULL;
  if (symbolic) {
    dest = malloc(strlen(target) + 1);
    if (!dest) {
      return -1;
    }
    strcpy(dest, target);
  }
  __c_file *entry = __c_create(path, 0);
  if (!entry) {
    free(dest);
    return -1;
  }
  if (symbolic) {
    entry->symlink = dest;
    entry->mode = 0120777;
    entry->length = strlen(target);
  } else {
    entry->inode = inode;
    inode->aliases++;
    inode->changed = __c_file_time();
  }
  return 0;
}

static inline int __c_mkdir(const char *path) {
  char name[FILENAME_MAX];
  if (__c_entry_name(path, name) || __c_at(name)) {
    return -1;
  }
  return __c_create(name, 1) ? 0 : -1;
}

static inline int __c_chdir(const char *path) {
  __c_file *dir = __c_stat(path);
  if (!dir || !dir->directory) {
    return -1;
  }
  strcpy(__c_cwd, dir->name);
  return 0;
}

static inline int __c_below(const char *name, const char *parent) {
  size_t n = strlen(parent);
  return !strncmp(name, parent, n) && name[n] == '/';
}

static inline const char *__c_child(const char *name, const char *parent) {
  const char *leaf;
  if (!strcmp(parent, "/")) {
    leaf = name + 1;
  } else if (__c_below(name, parent)) {
    leaf = name + strlen(parent) + 1;
  } else {
    return NULL;
  }
  return strchr(leaf, '/') ? NULL : leaf;
}

static inline void __c_dispose(__c_file *file) {
  if (!file->name && !file->handles && !file->aliases) {
    free(file->symlink);
    free(file->data);
    free(file);
  }
}

static inline int remove(const char *path) {
  char name[FILENAME_MAX];
  if (__c_entry_name(path, name)) {
    return -1;
  }
  __c_file **entry = __c_lookup(name), *file = *entry;
  if (!file) {
    return -1;
  }
  if (file->directory) {
    if (!strcmp(name, __c_cwd)) {
      return -1;
    }
    for (__c_file *p = __c_files; p; p = p->next) {
      if (__c_below(p->name, name)) {
        return -1;
      }
    }
  }
  *entry = file->next;
  free(file->name);
  file->name = NULL;
  file->next = NULL;
  if (file->inode) {
    file->inode->aliases--;
    file->inode->changed = __c_file_time();
    __c_dispose(file->inode);
  }
  __c_dispose(file);
  return 0;
}

/* Prepare all replacement names first. A failed allocation must leave the
 * original tree, current directory and any destination untouched. */
static inline int rename(const char *from, const char *to) {
  char src[FILENAME_MAX], dst[FILENAME_MAX], cwd[FILENAME_MAX];
  if (__c_entry_name(from, src) || __c_entry_name(to, dst)) {
    return -1;
  }
  __c_file *file = *__c_lookup(src), *existing = __c_at(dst);
  if (!file || (existing && existing->directory != file->directory)) {
    return -1;
  }
  if (__c_inode(file) == __c_inode(existing)) {
    return 0;
  }
  if (__c_below(dst, src) || existing == &__c_root) {
    return -1;
  }
  size_t a = strlen(src), b = strlen(dst), count = 0;
  strcpy(cwd, __c_cwd);
  if (!strcmp(src, cwd) || __c_below(cwd, src)) {
    if (b + strlen(cwd + a) >= FILENAME_MAX) {
      return -1;
    }
    strcpy(cwd, dst);
    strcat(cwd, __c_cwd + a);
  }
  for (__c_file *p = __c_files; p; p = p->next) {
    if (p == file || __c_below(p->name, src)) {
      count++;
    }
  }
  char **names = calloc(count, sizeof(char *));
  if (!names) {
    return -1;
  }
  size_t i = 0;
  for (__c_file *p = __c_files; p; p = p->next) {
    if (p != file && !__c_below(p->name, src)) {
      continue;
    }
    size_t n = b + strlen(p->name + a);
    if (n >= FILENAME_MAX || !(names[i] = malloc(n + 1))) {
      break;
    }
    strcpy(names[i], dst);
    strcat(names[i], p->name + a);
    i++;
  }
  if (i < count || (existing && remove(dst))) {
    while (i) {
      free(names[--i]);
    }
    free(names);
    return -1;
  }
  i = 0;
  for (__c_file *p = __c_files; p; p = p->next) {
    if (p == file || __c_below(p->name, src)) {
      free(p->name);
      p->name = names[i++];
    }
  }
  strcpy(__c_cwd, cwd);
  free(names);
  return 0;
}
#endif
