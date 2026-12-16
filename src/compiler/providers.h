#ifndef ZIRAN_COMPILER_PROVIDERS_H
#define ZIRAN_COMPILER_PROVIDERS_H
#include "driver.h"

typedef struct {
  const char *name, *entry, *directory, *identity;
  ZxValue sources, packages, dependencies;
  int string_service, native, ui;
} HostProvider;

struct HostProviders {
  HostProvider *items;
  ZxValue external_services;
  size_t count, capacity;
};

void driver_add_provider(HostProviders *, HostProvider);
int driver_standalone(Driver *);
int driver_host_providers(Driver *, HostProviders *);
const char *driver_windows_clipboard_source(const char *initializer);
void driver_ui_core_sources(Driver *, ZxValue sources);
void driver_ui_sources(Driver *);
void driver_ui_libraries(Driver *compile, Driver *link);
int driver_web(Driver *, const char *output);
void driver_package_flags(Driver *, char *);
_Noreturn void driver_run_image(Driver *, const char *, CompilerImage, char **,
                                HostLock *);

#endif
