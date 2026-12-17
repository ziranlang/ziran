#include "zx/heap.h"
#include "zx/distribution.h"
#include "service.h"
#include "../window.h"
#include "../../ui/pinch.h"
#include <emscripten.h>
#include <limits.h>
#include <math.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

/* Values on this side are ordinary ZX values. Only integer handles, numbers
   and addresses of temporary buffers cross the WebAssembly boundary. */
typedef struct {
  ZxRoots roots;
  size_t capacity;
} Handles;

static Handles retained, transient;
static ZxRuntime runtime;
static unsigned scopes;
static int released;
static int program_loaded;

EM_JS(int, host_value, (int kind, unsigned id, const ZxValue *args, size_t count),
      { return Module.zxHostValue(kind, id, args, count); });
#ifdef ZIRAN_WEB_HOST_SUSPENSION
EM_ASYNC_JS(int, host_service, (const ZxValue *args, size_t count),
            { return await Module.zxHostService(args, count); });
EM_JS(void, host_service_finished, (), { Module.zxHostServiceFinished(); });
#endif
EM_JS(void, host_release, (unsigned id), { Module.zxHostRelease(id); });
EM_JS(double, host_now, (), { return Module.zxHostNow(); });
EM_JS(void, host_started, (int success, int error),
      { Module.zxHostStarted(success, error); });
EM_JS(void, host_write, (const char *bytes, size_t length),
      { Module.zxHostWrite(bytes, length); });
EM_JS(int, host_random, (unsigned char *bytes, size_t length),
      { return Module.zxHostRandom(bytes, length); });
EM_JS(int, zx_web_service_resource, (int index),
      { return Module.zxServiceResource(index); });
EM_JS(void, zx_web_request_units, (size_t start, size_t end, uint16_t *units),
      { Module.zxRequestUnits(start, end, units); });
EM_JS(ptrdiff_t, zx_web_request_string, (size_t quote),
      { return Module.zxRequestString(quote); });
EM_JS(int, zx_web_text_slice, (size_t start, size_t end),
      { return Module.zxTextSlice(start, end); });
EM_JS(int, zx_web_text_parse, (size_t start, size_t end),
      { return Module.zxTextParse(start, end); });
EM_JS(int, zx_web_text_new, (const uint16_t *units, size_t length),
      { return Module.zxTextNew(Module.zxUnitsText(units, length)); });
EM_JS(int, zx_web_text_copy, (int text), { return Module.zxTextCopy(text); });
EM_JS(void, zx_web_text_release, (int text), { Module.zxTextRelease(text); });
EM_JS(int, zx_web_text_equal, (int a, int b), { return Module.zxTextEqual(a, b); });
EM_JS(size_t, zx_web_text_length, (int text), { return Module.zxTextLength(text); });
EM_JS(void, zx_web_text_units, (int text, uint16_t *units),
      { Module.zxTextUnits(text, units); });
EM_JS(void, zx_web_reply_texts, (const int *parts, size_t count),
      { Module.zxReplyTexts(parts, count); });
EM_JS(void, zx_web_service_complete,
      (int ticket, const uint16_t *reply, ptrdiff_t length),
      { Module.zxServiceComplete(ticket, reply, length); });

void zx_web_register(ZxRuntime *r);

static void *allocate(size_t bytes) {
  void *result = malloc(bytes ? bytes : 1);
  if (!result) {
    zx_error("out of memory");
  }
  return result;
}

static int add(Handles *handles, ZxValue value) {
  ZxRoots *roots = &handles->roots;
  if (roots->count == handles->capacity) {
    size_t capacity = handles->capacity ? handles->capacity * 2 : 64;
    ZxValue *grown = realloc(roots->values, capacity * sizeof *grown);
    if (!grown) {
      zx_error("out of native handles");
    }
    roots->values = grown;
    handles->capacity = capacity;
  }
  roots->values[roots->count++] = value;
  return (int)roots->count;
}

static ZxValue value_at(Handles *handles, int id) {
  if (id <= 0 || (size_t)id > handles->roots.count) {
    zx_error("invalid native value handle");
  }
  return handles->roots.values[id - 1];
}

static int put(ZxValue value) {
  return add(&transient, value);
}

static ZxValue get(int id) {
  return value_at(&transient, id);
}

/* Live surfaces use the same width, height and straight RGBA byte layout as
   native image providers. The host copies these bytes before the next call. */
EMSCRIPTEN_KEEPALIVE const unsigned char *zx_web_rgba_image(int id, size_t *size) {
  const ZxImageProvider *provider = zx_image_provider_for(&runtime, id);
  const unsigned char *bytes;
  const char *mime;
  int edge;
  if (!provider || !provider->load(provider->host, id, &bytes, size, &mime, &edge) ||
      edge != 0 || strcmp(mime, "image/x-ziran-rgba")) {
    return NULL;
  }
  return bytes;
}

EMSCRIPTEN_KEEPALIVE size_t zx_web_enter(void) {
  scopes++;
  return transient.roots.count;
}

EMSCRIPTEN_KEEPALIVE void zx_web_leave(size_t checkpoint) {
  transient.roots.count = checkpoint;
  if (!--scopes) {
    zx_safepoint(&runtime);
  }
}

EMSCRIPTEN_KEEPALIVE int zx_web_retain(int id) {
  ZxValue value = get(id);
  if (released) {
    int id = released;
    released = (int)retained.roots.values[id - 1].number;
    retained.roots.values[id - 1] = value;
    return id;
  }
  return add(&retained, value);
}

EMSCRIPTEN_KEEPALIVE int zx_web_retained(int id) {
  return put(value_at(&retained, id));
}

EMSCRIPTEN_KEEPALIVE void zx_web_release(int id) {
  retained.roots.values[id - 1] = (ZxValue){.type = ZX_VOID, .number = released};
  released = id;
}

EMSCRIPTEN_KEEPALIVE void *zx_web_alloc(size_t bytes) {
  return allocate(bytes);
}

EMSCRIPTEN_KEEPALIVE void zx_web_free(void *buffer) {
  free(buffer);
}

/* Each Wasm instance has its own libc environment. Configure it before loading
   the program so Lua's package paths and os.getenv see the host's exact values. */
EMSCRIPTEN_KEEPALIVE int zx_web_set_environment(const char *name, const char *value) {
  return setenv(name, value, 1);
}

/* Resource indexes belong to a program. The browser bridge maps them into
   this runtime's table, which also owns resources created by C providers. */
EMSCRIPTEN_KEEPALIVE uint32_t zx_web_resource_add(int mime, unsigned char *bytes,
                                                  size_t length) {
  ZxValue value = get(mime);
  char *text = zx_check_string(&runtime, &value, 1, 0, NULL, "resource mime");
  uint32_t index = zx_resource_append(&runtime, text, bytes, length);
  free(text);
  return index;
}

EMSCRIPTEN_KEEPALIVE int zx_web_resource_value(uint32_t index) {
  return put(zx_resource(&runtime, index));
}

EMSCRIPTEN_KEEPALIVE int zx_web_resource_index(int id, int registered) {
  ZxValue object = get(id);
  if (object.type != ZX_OBJECT) {
    return -1;
  }
  ZxValue index = zx_get(&runtime, object, zx_utf8(&runtime, "__ziranResource"));
  if (index.type != ZX_NUMBER || index.number < 0 || index.number > INT_MAX ||
      index.number != floor(index.number)) {
    return -1;
  }
  if (registered &&
      (index.number >= runtime.program.resource_count ||
       runtime.program.resources[(int)index.number].value.heap != object.heap)) {
    return -1;
  }
  return (int)index.number;
}

static ZxResource *resource_at(uint32_t index) {
  if (index >= runtime.program.resource_count) {
    zx_error("invalid native resource reference");
  }
  return &runtime.program.resources[index];
}

EMSCRIPTEN_KEEPALIVE uint32_t zx_web_resource_count(void) {
  return runtime.program.resource_count;
}

EMSCRIPTEN_KEEPALIVE int zx_web_resource_mime(uint32_t index) {
  return put(zx_utf8(&runtime, resource_at(index)->mime));
}

EMSCRIPTEN_KEEPALIVE size_t zx_web_resource_length(uint32_t index) {
  return resource_at(index)->length;
}

EMSCRIPTEN_KEEPALIVE const unsigned char *zx_web_resource_bytes(uint32_t index) {
  return resource_at(index)->bytes;
}

EMSCRIPTEN_KEEPALIVE int zx_web_make(int type, double number, size_t length) {
  switch (type) {
  case ZX_VOID:
    return put(zx_void());
  case ZX_NULL:
    return put(zx_null());
  case ZX_NUMBER:
    return put(zx_number(number));
  case ZX_BOOLEAN:
    return put(zx_boolean(number != 0));
  case ZX_STRING:
    return put(zx_heap_value(&runtime, ZX_STRING, length));
  case ZX_ARRAY:
    return put(zx_array(&runtime, NULL, 0));
  case ZX_OBJECT:
    return put(zx_object(&runtime, NULL, NULL, 0));
  default:
    zx_error("cannot create browser native value of type %d", type);
  }
}

EMSCRIPTEN_KEEPALIVE int zx_web_type(int id) {
  return get(id).type;
}

EMSCRIPTEN_KEEPALIVE double zx_web_number(int id) {
  ZxValue value = get(id);
  return zx_is_reference(value) ? 0 : value.number;
}

EMSCRIPTEN_KEEPALIVE ZxHeap *zx_web_heap(int id) {
  ZxValue value = get(id);
  return zx_is_reference(value) ? value.heap : NULL;
}

EMSCRIPTEN_KEEPALIVE size_t zx_web_length(int id) {
  return get(id).heap->length;
}

EMSCRIPTEN_KEEPALIVE size_t zx_web_string(int id) {
  return (size_t)get(id).heap->text;
}

EMSCRIPTEN_KEEPALIVE int zx_web_item(int id, size_t index) {
  return put(get(id).heap->items[index]);
}

EMSCRIPTEN_KEEPALIVE int zx_web_key(int id, size_t index) {
  return put(get(id).heap->keys[index]);
}

EMSCRIPTEN_KEEPALIVE void zx_web_set(int id, int key, int item) {
  zx_set(&runtime, get(id), get(key), get(item));
}

EMSCRIPTEN_KEEPALIVE void zx_web_clear(int id) {
  ZxValue value = get(id);
  if (value.type == ZX_OBJECT) {
    zx_object_clear_index(value.heap);
  }
  value.heap->length = 0;
}

/* The JavaScript caller supplies Object.entries(), whose keys are unique. */
EMSCRIPTEN_KEEPALIVE void zx_web_write_object(int id, const int *entries,
                                              size_t count) {
  ZxHeap *heap = get(id).heap;
  zx_object_clear_index(heap);
  zx_reserve_values(&runtime, heap, count);
  for (size_t i = 0; i < count; i++) {
    heap->keys[i] = get(entries[i * 2]);
    heap->items[i] = get(entries[i * 2 + 1]);
  }
  heap->length = count;
}

EMSCRIPTEN_KEEPALIVE int zx_web_object_unchanged(int id, const int *entries,
                                                 size_t count) {
  ZxHeap *heap = get(id).heap;
  if (heap->length != count) {
    return 0;
  }
  for (size_t i = 0; i < count; i++) {
    ZxValue before = get(entries[i * 2 + 1]);
    ZxValue after = heap->items[i];
    if (get(entries[i * 2]).heap != heap->keys[i].heap || before.type != after.type ||
        (zx_is_reference(before)
             ? before.heap != after.heap
             : memcmp(&before.number, &after.number, sizeof before.number))) {
      return 0;
    }
  }
  return 1;
}

EMSCRIPTEN_KEEPALIVE void zx_web_write_array(int id, const int *entries, size_t count) {
  ZxHeap *heap = get(id).heap;
  zx_reserve_values(&runtime, heap, count);
  heap->length = count;
  for (size_t i = 0; i < count; i++) {
    heap->items[i] = get(entries[i]);
  }
}

/* A typed array from the browser becomes a real numeric view so C code
 * reads its bytes like any other ZX typed array. */
EMSCRIPTEN_KEEPALIVE int zx_web_put_view(int kind, const void *bytes, size_t count) {
  return put(zx_numeric_array(&runtime, kind, bytes, count));
}

EMSCRIPTEN_KEEPALIVE void zx_web_write_numbers(int id, const double *entries,
                                               size_t count) {
  ZxHeap *heap = get(id).heap;
  zx_reserve_values(&runtime, heap, count);
  heap->length = count;
  for (size_t i = 0; i < count; i++) {
    heap->items[i] = (ZxValue){ZX_NUMBER, .number = entries[i]};
  }
}

EMSCRIPTEN_KEEPALIVE int zx_web_read_numbers(int id, double *entries) {
  ZxHeap *heap = get(id).heap;
  for (size_t i = 0; i < heap->length; i++) {
    if (heap->items[i].type != ZX_NUMBER) {
      return 0;
    }
    entries[i] = heap->items[i].number;
  }
  return 1;
}

EMSCRIPTEN_KEEPALIVE void zx_web_read_entries(int id, int *entries) {
  ZxValue value = get(id);
  ZxHeap *heap = value.heap;
  bool object = value.type == ZX_OBJECT;
  for (size_t i = 0; i < heap->length; i++) {
    if (object) {
      *entries++ = put(heap->keys[i]);
    }
    *entries++ = put(heap->items[i]);
  }
}

EMSCRIPTEN_KEEPALIVE int zx_web_argument(const ZxValue *args, size_t index) {
  return put(args[index]);
}

static ZxValue receive(int handle) {
  if (handle < 0) {
    zx_throw(&runtime, get(-handle));
  }
  return get(handle);
}

static ZxValue call_host(int kind, unsigned id, const ZxValue *args, size_t count) {
  if (scopes) {
    return receive(host_value(kind, id, args, count));
  }
  /* The C executor can call the browser directly, including after resuming
     a fiber. Keep its temporary handles live through any reentry into Wasm. */
  size_t checkpoint = transient.roots.count;
  scopes++;
  int handle = host_value(kind, id, args, count);
  ZxValue result = get(handle < 0 ? -handle : handle);
  transient.roots.count = checkpoint;
  scopes--;
  if (handle < 0) {
    zx_throw(&runtime, result);
  }
  return result;
}

typedef struct {
  char *name;
  ZxWebService call;
  ZxWebAsyncService async_call;
  ZxWebServiceDispose dispose;
  void *state;
  int disposed;
} WebService;

static WebService *web_services;
static size_t web_service_count;
static const uint16_t *service_output;

typedef struct WebValueService {
  struct WebValueService *next;
  const char *name;
  ZxWebValueService call;
  void *state;
  ZxWebServiceDispose dispose;
} WebValueService;

static WebValueService *web_value_services;

void zx_web_register_value_service(const char *name, ZxWebValueService call,
                                   void *state, ZxWebServiceDispose dispose) {
  for (WebValueService *s = web_value_services; s; s = s->next) {
    if (!strcmp(s->name, name)) {
      zx_error("duplicate browser value service: %s", name);
    }
  }
  WebValueService *service = malloc(sizeof *service);
  if (!service) {
    zx_error("out of memory");
  }
  *service = (WebValueService){web_value_services, name, call, state, dispose};
  web_value_services = service;
}

static int service_name(const char *known, const uint16_t *name, size_t length) {
  size_t at = 0;
  while (at < length && known[at] && name[at] == (unsigned char)known[at]) {
    at++;
  }
  return at == length && !known[at];
}

static ZxValue call_service(ZxRuntime *r, ZxValue name, ZxValue request) {
  if (service_name("distribution", name.heap->text, name.heap->length)) {
    return zx_distribution_state(r, request);
  }
  ZxValue args[] = {name, request};
#ifdef ZIRAN_WEB_HOST_SUSPENSION
  for (size_t i = 0; i < web_service_count; i++) {
    WebService *service = &web_services[i];
    if (service->async_call &&
        service_name(service->name, name.heap->text, name.heap->length)) {
      /* Keep the result and argument handles rooted across the suspended C
         stack. Provider callbacks themselves return without suspending. */
      size_t checkpoint = transient.roots.count;
      unsigned parent_scopes = scopes;
      scopes++;
      int handle = host_service(args, 2);
      ZxValue result = get(handle < 0 ? -handle : handle);
      if (!parent_scopes) {
        transient.roots.count = checkpoint;
      }
      scopes--;
      host_service_finished();
      if (handle < 0) {
        zx_throw(&runtime, result);
      }
      return result;
    }
  }
#endif
  return call_host(1, 0, args, 2);
}

static ZxValue call_value_service(ZxRuntime *r, ZxValue name, ZxValue request) {
  for (WebValueService *s = web_value_services; s; s = s->next) {
    if (service_name(s->name, name.heap->text, name.heap->length)) {
      return s->call(r, s->state, request);
    }
  }
  ZxValue args[] = {name, request};
  return call_host(2, 0, args, 2);
}

void zx_web_register_service(const char *name, ZxWebService call,
                             ZxWebServiceDispose dispose, void *state) {
  WebService *grown = realloc(web_services, (web_service_count + 1) * sizeof *grown);
  if (!grown) {
    zx_error("out of memory");
  }
  web_services = grown;
  char *copy = strdup(name);
  if (!copy) {
    zx_error("out of memory");
  }
  web_services[web_service_count++] =
      (WebService){.name = copy, .call = call, .dispose = dispose, .state = state};
}

void zx_web_register_async_service(const char *name, ZxWebAsyncService call,
                                   ZxWebServiceDispose dispose, void *state) {
  zx_web_register_service(name, NULL, dispose, state);
  web_services[web_service_count - 1].async_call = call;
}

static void dispose_web_service(WebService *service) {
  if (!service->disposed && service->dispose) {
    service->dispose(service->state);
  }
  service->disposed = 1;
}

/* Stop I/O before releasing a runtime whose C stack may still be suspended. */
EMSCRIPTEN_KEEPALIVE void zx_web_services_close(void) {
  for (size_t i = 0; i < web_service_count; i++) {
    dispose_web_service(&web_services[i]);
  }
}

static void dispose_web_services(void) {
  for (size_t i = 0; i < web_service_count; i++) {
    dispose_web_service(&web_services[i]);
    free(web_services[i].name);
  }
  free(web_services);
  web_services = NULL;
  web_service_count = 0;
  service_output = NULL;
  while (web_value_services) {
    WebValueService *service = web_value_services;
    web_value_services = service->next;
    if (service->dispose) {
      service->dispose(service->state);
    }
    free(service);
  }
}

EMSCRIPTEN_KEEPALIVE int zx_web_service_find(size_t length) {
  uint16_t small[64];
  uint16_t *name = small;
  if (length > sizeof small / sizeof *small) {
    if (length > SIZE_MAX / sizeof *name) {
      zx_error("service name size overflow");
    }
    name = malloc(length * sizeof *name);
    if (!name) {
      zx_error("out of memory");
    }
  }
  zx_web_request_units(0, length, name);
  int index = -1;
  for (size_t i = 0; i < web_service_count; i++) {
    if (service_name(web_services[i].name, name, length)) {
      index = (int)i;
      break;
    }
  }
  if (name != small) {
    free(name);
  }
  return index;
}

EMSCRIPTEN_KEEPALIVE ptrdiff_t zx_web_service_invoke(int index, ptrdiff_t length) {
  if (index < 0 || (size_t)index >= web_service_count) {
    return -1;
  }
  WebService *service = &web_services[index];
  return service->call ? service->call(service->state, length, &service_output) : -1;
}

EMSCRIPTEN_KEEPALIVE int zx_web_service_async(int index) {
  return index >= 0 && (size_t)index < web_service_count &&
         web_services[index].async_call != NULL;
}

EMSCRIPTEN_KEEPALIVE void zx_web_service_start(int index, ptrdiff_t length,
                                               int ticket) {
  if (index < 0 || (size_t)index >= web_service_count ||
      !web_services[index].async_call) {
    zx_web_service_complete(ticket, NULL, -1);
    return;
  }
  WebService *service = &web_services[index];
  service->async_call(service->state, length, ticket);
}

EMSCRIPTEN_KEEPALIVE const uint16_t *zx_web_service_output(void) {
  return service_output;
}

EMSCRIPTEN_KEEPALIVE void zx_web_service_dispose(int index) {
  if (index >= 0 && (size_t)index < web_service_count) {
    dispose_web_service(&web_services[index]);
  }
}

/* UI queries use the same host callbacks as frontend UI builtins. */
static ZxValue viewport(ZxRuntime *r) {
  (void)r;
  return call_host(3, 0, NULL, 0);
}

static ZxValue bounds(ZxRuntime *r, const char *id) {
  ZxValue arg = zx_utf8(r, id);
  return call_host(4, 0, &arg, 1);
}

static void focus(ZxRuntime *r, const char *id, int caret, int has_caret) {
  ZxValue args[] = {zx_utf8(r, id), zx_number(caret)};
  call_host(5, 0, args, has_caret ? 2 : 1);
}

/* Native providers use the same scoped browser storage as the TS runtime. */
static ZxValue read_data(ZxRuntime *r, const char *name, const char *key,
                         ZxValue initial) {
  ZxValue args[] = {zx_utf8(r, name), zx_utf8(r, key), initial};
  return call_host(6, 0, args, 3);
}

static void write_data(ZxRuntime *r, const char *name, const char *key, ZxValue value) {
  ZxValue args[] = {zx_utf8(r, name), zx_utf8(r, key), value};
  call_host(7, 0, args, 3);
}

static void release_callback(void *data) {
  host_release((unsigned)(uintptr_t)data);
}

static const ZxClass callback_class = {.name = "browser callback",
                                       .finalize = release_callback};

static ZxValue call_callback(ZxRuntime *r, ZxValue self, const ZxValue *args,
                             size_t count) {
  (void)r;
  unsigned id = (unsigned)(uintptr_t)self.heap->items[0].heap->data;
  return call_host(0, id, args, count);
}

EMSCRIPTEN_KEEPALIVE int zx_web_callback(unsigned id) {
  ZxValue token =
      zx_userdata(&runtime, &callback_class, (void *)(uintptr_t)id, zx_void());
  return put(zx_native_closure(&runtime, call_callback, &token, 1));
}

EMSCRIPTEN_KEEPALIVE unsigned zx_web_callback_id(int id) {
  ZxValue fn = get(id);
  if (fn.heap->builtin != ZX_HEAP_NATIVE ||
      runtime.natives[fn.heap->function].function != call_callback) {
    return 0;
  }
  return (unsigned)(uintptr_t)fn.heap->items[0].heap->data;
}

static int call(ZxValue fn, const ZxValue *args, size_t count) {
  ZxValue result;
  int ok = zx_protected_call(&runtime, fn, args, count, &result);
  return ok ? put(zx_lua_text(&runtime, zx_lua_first(result)))
            : -put(zx_lua_text(&runtime, result));
}

static ZxValue find_native(ZxRuntime *r, ZxValue self, const ZxValue *args,
                           size_t count) {
  (void)self;
  (void)count;
  return zx_native(r, args[0]);
}

static ZxValue find_guest_native(ZxRuntime *r, ZxValue self, const ZxValue *args,
                                 size_t count) {
  (void)self;
  (void)count;
  return zx_guest_native(r, args[0]);
}

static ZxValue get_property(ZxRuntime *r, ZxValue self, const ZxValue *args,
                            size_t count) {
  (void)self;
  (void)count;
  return zx_get(r, args[0], args[1]);
}

static ZxValue set_property(ZxRuntime *r, ZxValue self, const ZxValue *args,
                            size_t count) {
  (void)self;
  (void)count;
  zx_set(r, args[0], args[1], args[2]);
  return zx_void();
}

EMSCRIPTEN_KEEPALIVE int zx_web_assign(int target, int key, int value) {
  ZxValue args[] = {get(target), get(key), get(value)};
  return call(zx_native_closure(&runtime, set_property, NULL, 0), args, 3);
}

EMSCRIPTEN_KEEPALIVE int zx_web_find(int name) {
  ZxValue arg = get(name);
  return call(zx_native_closure(&runtime, find_native, NULL, 0), &arg, 1);
}

static ZxValue find_export(ZxRuntime *r, ZxValue self, const ZxValue *args,
                           size_t count) {
  (void)self;
  (void)count;
  unsigned module = (unsigned)args[0].number;
  unsigned index = (unsigned)args[1].number;
  if (!program_loaded || module >= r->program.module_count ||
      index >= r->program.modules[module].export_count) {
    zx_error("unknown portable export");
  }
  zx_initialize(r);
  return *zx_global(r, module, r->program.modules[module].exports[index].slot);
}

ZxRuntime *zx_web_runtime(void) {
  return &runtime;
}

EMSCRIPTEN_KEEPALIVE int zx_web_view(void) {
  return put(runtime.root);
}

EMSCRIPTEN_KEEPALIVE int zx_web_styles(void) {
  return put(runtime.styles);
}

EMSCRIPTEN_KEEPALIVE int zx_web_export(unsigned module, unsigned index) {
  ZxValue args[] = {zx_number(module), zx_number(index)};
  return call(zx_native_closure(&runtime, find_export, NULL, 0), args, 2);
}

EMSCRIPTEN_KEEPALIVE int zx_web_find_guest(int name) {
  ZxValue arg = get(name);
  return call(zx_native_closure(&runtime, find_guest_native, NULL, 0), &arg, 1);
}

static ZxValue registered_value_service(ZxRuntime *r, ZxValue self, const ZxValue *args,
                                        size_t count) {
  (void)self;
  (void)count;
  if (args[0].type == ZX_STRING) {
    for (WebValueService *s = web_value_services; s; s = s->next) {
      if (service_name(s->name, args[0].heap->text, args[0].heap->length)) {
        return s->call(r, s->state, args[1]);
      }
    }
  }
  return zx_void();
}

EMSCRIPTEN_KEEPALIVE int zx_web_value_service(int name, int request) {
  ZxValue args[] = {get(name), get(request)};
  return call(zx_native_closure(&runtime, registered_value_service, NULL, 0), args, 2);
}

EMSCRIPTEN_KEEPALIVE int zx_web_get(int target, int key) {
  ZxValue args[] = {get(target), get(key)};
  return call(zx_native_closure(&runtime, get_property, NULL, 0), args, 2);
}

EMSCRIPTEN_KEEPALIVE int zx_web_call(int fn, const int *ids, size_t count) {
  ZxValue local[8];
  ZxValue *args =
      count <= sizeof local / sizeof local[0] ? local : allocate(count * sizeof *args);
  for (size_t i = 0; i < count; i++) {
    args[i] = get(ids[i]);
  }
  int result = call(get(fn), args, count);
  if (args != local) {
    free(args);
  }
  return result;
}

EMSCRIPTEN_KEEPALIVE int zx_web_call_number(int fn, double argument) {
  ZxValue value = zx_number(argument);
  return call(value_at(&retained, fn), &value, 1);
}

EMSCRIPTEN_KEEPALIVE int zx_web_call_small(int fn, size_t count, int a, int b, int c) {
  int ids[] = {a, b, c};
  ZxValue args[3];
  if (count > sizeof args / sizeof args[0]) {
    zx_error("too many arguments for a small native call");
  }
  for (size_t i = 0; i < count; i++) {
    args[i] = get(ids[i]);
  }
  return call(value_at(&retained, fn), args, count);
}

static double now(void *host) {
  (void)host;
  return host_now();
}

static void write(void *host, const char *bytes, size_t length) {
  (void)host;
  host_write(bytes, length);
}

static int random_bytes(void *host, unsigned char *bytes, size_t length) {
  (void)host;
  return host_random(bytes, length);
}

static ZxValue register_modules(ZxRuntime *r, ZxValue self, const ZxValue *args,
                                size_t count) {
  (void)self;
  (void)count;
  /* JS-executed images keep the program in the browser VM. */
  if (program_loaded ? r->program.view >= 0 : args[0].number != 0) {
    zx_register_unsupported_window(r);
  }
  zx_web_register(r);
  return zx_void();
}

/* Load the original ZX image before native registration creates runtime values. */
EMSCRIPTEN_KEEPALIVE int zx_web_program_load(const unsigned char *bytes, size_t size) {
  char message[1024];
  int loaded = zx_protected_load(&runtime, bytes, size, message, sizeof message);
  program_loaded = loaded;
  return loaded ? put(zx_void()) : -put(zx_utf8(&runtime, message));
}

static ZxValue start_program(ZxRuntime *r, ZxValue self, const ZxValue *args,
                             size_t count) {
  (void)self;
  (void)args;
  (void)count;
  if (!program_loaded) {
    zx_error("no ZX image loaded");
  }
  return zx_start(r);
}

/* A fiber switch unwinds an exported call before its result is available.
   Report completion from the resumed C stack instead of returning that value. */
EMSCRIPTEN_KEEPALIVE void zx_web_start(void) {
  ZxValue result;
  int ok = zx_protected_call(
      &runtime, zx_native_closure(&runtime, start_program, NULL, 0), NULL, 0, &result);
  host_started(ok, ok ? 0 : add(&retained, result));
}

EMSCRIPTEN_KEEPALIVE int zx_web_init(int has_view) {
  transient.roots.parent = &retained.roots;
  runtime.roots = &transient.roots;
  runtime.write = write;
  runtime.now = now;
  runtime.random_bytes = random_bytes;
  runtime.call_service = call_service;
  runtime.call_value_service = call_value_service;
  runtime.viewport = viewport;
  runtime.bounds = bounds;
  runtime.focus = focus;
  runtime.read_data = read_data;
  runtime.write_data = write_data;
  runtime.explicit_services = 1;
  ZxValue view = zx_boolean(has_view);
  return call(zx_native_closure(&runtime, register_modules, NULL, 0), &view, 1);
}

EMSCRIPTEN_KEEPALIVE void zx_web_dispose(void) {
  dispose_web_services();
  zx_dispose(&runtime);
  free(transient.roots.values);
  free(retained.roots.values);
  transient = retained = (Handles){0};
  released = 0;
  program_loaded = 0;
}

EMSCRIPTEN_KEEPALIVE void *zx_web_pinch_new(void) {
  return calloc(1, sizeof(UiPinch));
}

EMSCRIPTEN_KEEPALIVE int zx_web_pinch_update(UiPinch *s, double *points, int count,
                                             int changed, int phase, double *out) {
  UiPinchEvent e = ui_pinch_update(s, points, count, changed, phase);
  out[0] = e.phase;
  out[1] = e.x;
  out[2] = e.y;
  out[3] = e.scale;
  out[4] = e.dx;
  out[5] = e.dy;
  return e.phase;
}
