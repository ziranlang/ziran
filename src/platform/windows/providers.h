#ifndef ZIRAN_WINDOWS_PROVIDERS_H
#define ZIRAN_WINDOWS_PROVIDERS_H

/* Entries linked by tools/runner/register.c. An application can supply its
 * own version of a module, in which case its DLL provides that entry. */
static const struct {
  const char *directory, *entry;
} windows_builtins[] = {{"modules/math", "zx_math_register"},
                        {"modules/json", "zx_json_register"},
                        {"modules/time", "zx_time_register"},
                        {"modules/host", "zx_host_register"}};

enum { WINDOWS_BUILTIN_COUNT = sizeof windows_builtins / sizeof *windows_builtins };

#endif
