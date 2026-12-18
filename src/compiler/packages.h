#ifndef ZIRAN_COMPILER_PACKAGES_H
#define ZIRAN_COMPILER_PACKAGES_H

#include "source.h"
#include "../platform/files.h"
#include "../zx/json.h"
#include "../zx/sha256.h"

#define PACKAGE_MANIFEST "ziran.toml"
#define PACKAGE_ROOT_MANIFEST "zx-package.json"
#define PACKAGE_LOCK "ziran.lock"
#define PACKAGE_LINKS "ziran.local.toml"
#define PACKAGE_STAMP ".ziran-installed"
#define PACKAGE_FORMAT 3

ZxValue package_field(ZxRuntime *runtime, ZxValue object, const char *name);
char *package_string(ZxRuntime *runtime, Arena *arena, ZxValue value,
                     const char *field);
int package_component(const char *text, size_t length);
const char *package_slug(const char *name);
int package_subpath(const char *path);
int package_hex(const char *text, size_t length);
/* A published version: "<commit>" or "<commit>+<toolchain build>". */
int package_version(const char *text);
char *package_path(Arena *arena, const char *directory, const char *name);
char *package_read(Arena *arena, const char *path, size_t *length);
char *package_verified(Arena *arena, const char *path, const char *expected,
                       size_t *length);
void package_check_image(const char *path, const char *bytes, size_t length);
void package_check_format(ZxRuntime *, Arena *, ZxValue manifest, const char *name);
void package_verify(const char *path, const char *expected);
int package_exists(const char *path);
char *package_find_root(Arena *arena, const char *directory);
char *package_project_cache(Arena *arena, const char *root);
const char *package_toml_table(const char *text, const char *name, const char **body,
                               const char **end);
HostLock *package_guard(const char *root, int exclusive);
ZxValue package_json(ZxRuntime *runtime, Arena *arena, const char *path);
ZxValue package_manifest_dependencies(ZxRuntime *runtime, ZxValue manifest,
                                      const char *name);
ZxValue package_map(ZxRuntime *, Arena *, const char *root, const char *table);
void package_validate_imports(ZxRuntime *, Arena *, const char *root, ZxValue imports,
                              ZxValue records, ZxValue links);
void package_validate_globals(ZxRuntime *, Arena *, const char *root, ZxValue globals,
                              ZxValue records, ZxValue links);
ZxValue package_requests(ZxRuntime *runtime, Arena *arena, const char *root);
ZxValue package_android_entries(ZxRuntime *, Arena *, const char *lock);
/* The [entries] table of a project's ziran.toml: output name to source path. */
ZxValue package_build_entries(ZxRuntime *, Arena *, const char *root);
const char *package_run_entry(ZxRuntime *, Arena *, const char *folder);
ZxValue package_locked(ZxRuntime *runtime, Arena *arena, const char *path,
                       ZxValue requests);
ZxValue package_lock(ZxRuntime *runtime, Arena *arena, const char *path);
char *package_lock_root(Arena *arena, const char *lock);
const char *package_provider_name(Arena *arena, const char *package,
                                  const char *descriptor);
char *package_snapshot_root(Arena *arena, const char *lock);
char *package_directory(Arena *arena, const char *lock, const char *name);
char *package_snapshot_directory(Arena *arena, const char *root, const char *stamp);
char *package_image_path(ZxRuntime *, Arena *, const char *directory, ZxValue record,
                         const char *file);
void package_install_stamp(Arena *arena, const char *lock, size_t length,
                           char digest[65]);
/* The provider folder ziran.toml [services] declares for NAME, or NULL. */
char *package_service_directory(ZxRuntime *runtime, Arena *arena, const char *root,
                                const char *name);
ZxValue package_links(ZxRuntime *runtime, Arena *arena, const char *root);
int package_local_record(ZxRuntime *runtime, ZxValue record);
ZxValue package_link_manifest(ZxRuntime *runtime, Arena *arena, const char *name,
                              const char *path);
char *package_link_path(ZxRuntime *runtime, Arena *arena, const char *root,
                        ZxValue links, const char *name);
void package_check(ZxRuntime *runtime, Arena *arena, const char *root, int announce);

typedef enum { PACKAGE_RESOURCE, PACKAGE_SOURCE, PACKAGE_TYPES } PackageImport;

typedef struct PackageSource {
  const char *name, *directory;
  int linked;
  struct PackageSource *next;
} PackageSource;

void package_source_roots(Frontend *frontend);
int package_has_mapping(Frontend *frontend, const char *import);
/* The locked [globals] table: free names mapped to package entries. */
ZxValue package_globals(Frontend *frontend);
int package_project_source(Frontend *frontend, const char *path);
char *package_resolve(Frontend *frontend, const char *import, PackageImport kind);
char *package_type_interface(Frontend *frontend, const char *image,
                             const char **image_origin);
int package_command(int argc, char **argv);

#endif
