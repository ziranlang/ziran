#include "services.h"
#include <stdlib.h>
#include <string.h>

typedef struct Service {
  struct Service *next;
  char *name;
  ZxServiceCall call;
  void *state;
  void (*dispose)(void *);
} Service;

static ZxValue dispatch(ZxRuntime *r, ZxValue name, ZxValue request) {
  for (Service *s = r->service_host; s; s = s->next) {
    size_t n = strlen(s->name);
    if (n != name.heap->length) {
      continue;
    }
    size_t i = 0;
    while (i < n && name.heap->text[i] == (unsigned char)s->name[i]) {
      i++;
    }
    if (i == n) {
      return s->call(r, s->state, request);
    }
  }
  return zx_void();
}

static void close_services(ZxRuntime *r) {
  Service *s = r->service_host;
  while (s) {
    Service *next = s->next;
    if (s->dispose) {
      s->dispose(s->state);
    }
    free(s->name);
    free(s);
    s = next;
  }
  r->service_host = NULL;
}

void zx_register_service(ZxRuntime *r, const char *name, ZxServiceCall call,
                         void *state, void (*dispose)(void *)) {
  for (Service *s = r->service_host; s; s = s->next) {
    if (!strcmp(s->name, name)) {
      zx_error("duplicate host service: %s", name);
    }
  }
  if (r->call_service && r->call_service != dispatch) {
    zx_error("host service dispatcher already installed");
  }
  Service *s = calloc(1, sizeof *s);
  if (!s || !(s->name = strdup(name))) {
    zx_error("out of memory");
  }
  s->call = call;
  s->state = state;
  s->dispose = dispose;
  s->next = r->service_host;
  r->service_host = s;
  r->call_service = dispatch;
  r->close_services = close_services;
}
