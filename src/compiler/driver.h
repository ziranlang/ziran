#ifndef ZIRAN_DRIVER_H
#define ZIRAN_DRIVER_H
#include "../zx/image.h"
#include "source.h"
#include "../platform/files.h"

typedef struct {
  Arena arena;
  ZxRuntime *runtime;
  const char *root, *sdk_lock;
  /* The entry's folder; native builds tell the assets service about it. */
  const char *app_root;
  const char *project_root;
  struct NativeDescriptor *native_descriptors;
  CompilerImage web_image;
  ZxValue web_service_modules;
  ZxValue web_files;
  /* NDK system libraries an Android build links, as "name\tmodule" texts. */
  ZxValue android_libraries;
  ZxValue windows_libraries;
  /* Header and library folders of prebuilt C libraries and extra executable
     link flags, from Windows providers. */
  ZxValue include_paths, library_paths, link_flags;
  int windows;
  /* A Windows provider opens its own window: link for the GUI subsystem. */
  int windowed;
  char **args;
  size_t count, capacity;
} Driver;

const char *driver_environment(Driver *, const char *);
void driver_argument(Driver *, const char *);
int driver_run_status(Driver *);
void driver_run(Driver *);
char *driver_capture(Driver *);
char *driver_path(Driver *, const char *, const char *);
char *driver_read(Driver *, const char *, size_t *);
void driver_directory(const char *);
CompilerImage driver_encode_zx03(Driver *);
void driver_write_zx03(Driver *, const char *);
const char *driver_project(Driver *, const char *);
char *driver_build_scratch(Driver *);
void driver_remove_build(const char *);
void driver_write_image(const ZxProgram *, const char *);
void driver_aot(Driver *, const char *output, CompilerImage);
void driver_package_host(Driver *, const char *input, const char *output,
                         CompilerImage);
void driver_native(Driver *, const char *target, const char *output);
void driver_services(Driver *, const char *, const char *, int);
char *driver_web_services(Driver *);
char *driver_web_natives(Driver *);
void driver_web_files(Driver *, const char *directory, const char *name,
                      ZxValue provider);
char *driver_locked_host(Driver *d, ZxValue lock, const char *name, const char *kind,
                         const char **identity);
int driver_has_natives(Driver *);
int driver_native_ui_host(Driver *, const char *target);
void driver_native_services(Driver *, ZxValue names);
void driver_system_libraries(Driver *, const char *target, ZxValue provider,
                             const char *name, const char *manifest);
void driver_link_options(Driver *, const char *target, ZxValue provider,
                         const char *directory, const char *manifest);
void driver_search_paths(Driver *, Driver *compile, Driver *link);
typedef struct HostProviders HostProviders;
void driver_natives(Driver *, const char *target, FILE *header, ZxValue initializers,
                    ZxValue packages, FILE *sources, int append_sources,
                    ZxValue collected, ZxValue includes, ZxValue required,
                    HostProviders *);
void driver_inspect(Driver *, const ZxImageLayout *, const unsigned char *);
void driver_inspect_html(const char *, size_t);
void driver_declarations(Driver *, const char *, const char *, size_t);
#endif
