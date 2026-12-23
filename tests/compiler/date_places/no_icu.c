/* Preloaded, it hides ICU from a program, or every ICU but the one ONLY_ICU names. */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <stdlib.h>
#include <string.h>

void *dlopen(const char *name, int flags) {
  void *(*open)(const char *, int) =
      (void *(*)(const char *, int))dlsym(RTLD_NEXT, "dlopen");
  const char *only = getenv("ONLY_ICU");
  if (name && strstr(name, "icu") && (!only || !strstr(name, only))) {
    return NULL;
  }
  return open(name, flags);
}
