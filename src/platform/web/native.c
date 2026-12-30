#include "zx/heap.h"
#include "zx/distribution.h"
#include "zx/opcodes.h"
#include "service.h"
#include "../window.h"
#include <emscripten.h>
#include <limits.h>
#include <math.h>
#include <stdbool.h>
#include <stdio.h>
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
EM_ASYNC_JS(int, resume_host_value, (), { return await Module.zxResumeHostValue(); });
EM_JS(void, host_service_finished, (), { Module.zxHostServiceFinished(); });
#endif
EM_JS(void, host_release, (unsigned id), { Module.zxHostRelease(id); });
EM_JS(double, host_now, (), { return Module.zxHostNow(); });
/* The Web engine has a private linear memory. The guest word is compared
 * in C. Only this agent can access it, so a private futex suffices to park
 * the agent until its deadline. A browser main thread must refuse the wait. */
EM_JS(int, host_park_isolated, (double milliseconds), {
  if (typeof SharedArrayBuffer != "function" ||
      HEAPU8.buffer instanceof SharedArrayBuffer) {
    return 0;
  }
  try {
    const gate = new Int32Array(new SharedArrayBuffer(4));
    return Atomics.wait(gate, 0, 0, milliseconds) == "timed-out";
  } catch (error) {
    if (error instanceof TypeError) {
      return 0;
    }
    throw error;
  }
});

/* A worker has no page. */
EM_JS(int, host_page, (), { return typeof document != "undefined"; });
EM_JS(void, host_started, (int success, int error),
      { Module.zxHostStarted(success, error); });
#ifndef ZX_NO_ASYNC
EM_JS(void, host_async_failed, (int error, int rejection),
      { Module.zxHostAsyncFailed(error, rejection); });
EM_JS(void, host_async_stepped, (int progress, double delay),
      { Module.zxHostAsyncStepped(progress, delay); });
EM_JS(void, host_request_frame, (), { Module.zxHostRequestFrame(); });
#endif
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
#ifdef ZX_LIVE_CODE
void zx_live_release(void);
#endif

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
  ZX_ONLY_WITH(ZX_PART_HOSTED);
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

/* Where the last failure that the page was told about began. */
static ZxTrace failure;

/* Keeps an error that nothing in the program took, in the program's own words. */
static int keep_failure(ZxValue error) {
  const ZxTrace *first = zx_trace_of(&runtime, error);
#ifndef ZX_NO_ASYNC
  const ZxTrace *body = zx_async_trace(&runtime, error);
  first = body ? body : first;
#endif
  /* Finding the words can run code that throws other errors. */
  failure = first ? *first : (ZxTrace){0};
  return add(&retained, zx_error_words(&runtime, error));
}

EMSCRIPTEN_KEEPALIVE int zx_web_error_trace(void) {
  return put(failure.count ? zx_trace_text(&runtime, &failure) : zx_void());
}

static bool holds_fields(ZxValue error) {
  return error.type == ZX_OBJECT || error.type == ZX_USERDATA;
}

/* What an error says of itself, "TypeError: message" for one of the language. */
EMSCRIPTEN_KEEPALIVE int zx_web_error_text(int id) {
  ZxValue error = value_at(&retained, id);
  bool other = holds_fields(error) &&
               !(error.type == ZX_OBJECT && ZX_ERROR_CONSTRUCTOR(error.heap->builtin));
  return put(other ? zx_utf8(&runtime, "uncaught object value")
                   : zx_text(&runtime, error));
}

/* The message of an error that is an object with one, else undefined. */
EMSCRIPTEN_KEEPALIVE int zx_web_error_message(int id) {
  ZxValue error = value_at(&retained, id), key = zx_utf8(&runtime, "message");
  ZxValue message = holds_fields(error) && zx_has(&runtime, error, key)
                        ? zx_get(&runtime, error, key)
                        : zx_void();
  return put(message.type == ZX_STRING ? message : zx_void());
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
   the program so host providers see the configured values. */
EMSCRIPTEN_KEEPALIVE int zx_web_set_environment(const char *name, const char *value) {
  ZX_ONLY_WITH(ZX_PART_HOSTED);
  return setenv(name, value, 1);
}

/* Resource indexes belong to a program. The browser bridge maps them into
   this runtime's table, which also owns resources created by C providers. */
EMSCRIPTEN_KEEPALIVE uint32_t zx_web_resource_add(int mime, unsigned char *bytes,
                                                  size_t length) {
  ZX_ONLY_WITH(ZX_PART_HOSTED);
  ZxValue value = get(mime);
  char *text = zx_check_string(&runtime, &value, 1, 0, NULL, "resource mime");
  uint32_t index = zx_resource_append(&runtime, text, bytes, length);
  free(text);
  return index;
}

EMSCRIPTEN_KEEPALIVE int zx_web_resource_value(uint32_t index) {
  ZX_ONLY_WITH(ZX_PART_HOSTED);
  return put(zx_resource(&runtime, index));
}

EMSCRIPTEN_KEEPALIVE int zx_web_resource_index(int id, int registered) {
  ZX_ONLY_WITH(ZX_PART_HOSTED);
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
  ZX_ONLY_WITH(ZX_PART_HOSTED);
  return runtime.program.resource_count;
}

EMSCRIPTEN_KEEPALIVE int zx_web_resource_mime(uint32_t index) {
  ZX_ONLY_WITH(ZX_PART_HOSTED);
  return put(zx_utf8(&runtime, resource_at(index)->mime));
}

EMSCRIPTEN_KEEPALIVE size_t zx_web_resource_length(uint32_t index) {
  ZX_ONLY_WITH(ZX_PART_HOSTED);
  return resource_at(index)->length;
}

EMSCRIPTEN_KEEPALIVE const unsigned char *zx_web_resource_bytes(uint32_t index) {
  ZX_ONLY_WITH(ZX_PART_HOSTED);
  return resource_at(index)->bytes;
}

EMSCRIPTEN_KEEPALIVE int zx_web_make(int type, double number, size_t length) {
  ZX_ONLY_WITH(ZX_PART_HOSTED);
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
  ZX_ONLY_WITH(ZX_PART_HOSTED);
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
  ZX_ONLY_WITH(ZX_PART_HOSTED);
  return put(get(id).heap->items[index]);
}

EMSCRIPTEN_KEEPALIVE int zx_web_key(int id, size_t index) {
  ZX_ONLY_WITH(ZX_PART_HOSTED);
  return put(get(id).heap->keys[index]);
}

EMSCRIPTEN_KEEPALIVE void zx_web_set(int id, int key, int item) {
  ZX_ONLY_WITH(ZX_PART_HOSTED);
  zx_set(&runtime, get(id), get(key), get(item));
}

EMSCRIPTEN_KEEPALIVE void zx_web_clear(int id) {
  ZX_ONLY_WITH(ZX_PART_HOSTED);
  ZxValue value = get(id);
  if (value.type == ZX_OBJECT) {
    zx_object_clear_index(value.heap);
  }
  value.heap->length = 0;
}

/* The JavaScript caller supplies Object.entries(), whose keys are unique. */
EMSCRIPTEN_KEEPALIVE void zx_web_write_object(int id, const int *entries,
                                              size_t count) {
  ZX_ONLY_WITH(ZX_PART_HOSTED);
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
  ZX_ONLY_WITH(ZX_PART_HOSTED);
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
  ZX_ONLY_WITH(ZX_PART_HOSTED);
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
  ZX_ONLY_WITH(ZX_PART_HOSTED);
  return put(zx_numeric_array(&runtime, kind, bytes, count));
}

EMSCRIPTEN_KEEPALIVE void zx_web_write_numbers(int id, const double *entries,
                                               size_t count) {
  ZX_ONLY_WITH(ZX_PART_HOSTED);
  ZxHeap *heap = get(id).heap;
  zx_reserve_values(&runtime, heap, count);
  heap->length = count;
  for (size_t i = 0; i < count; i++) {
    heap->items[i] = (ZxValue){ZX_NUMBER, .number = entries[i]};
  }
}

EMSCRIPTEN_KEEPALIVE int zx_web_read_numbers(int id, double *entries) {
  ZX_ONLY_WITH(ZX_PART_HOSTED);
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
  ZX_ONLY_WITH(ZX_PART_HOSTED);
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
  ZX_ONLY_WITH(ZX_PART_HOSTED);
  return put(args[index]);
}

static ZxValue call_host(int kind, unsigned id, const ZxValue *args, size_t count) {
  ZX_MAKES(ZX_PART_HOSTED);
  /* The C executor can call the browser directly, including after resuming
     a fiber. Keep its temporary handles live through any reentry into Wasm. */
  size_t checkpoint = transient.roots.count;
  unsigned parent_scopes = scopes;
  scopes++;
  int handle = host_value(kind, id, args, count);
  /* Handles are one-based. A zero means the provider has already started a
     suspended value request. Resume that request without calling it again. */
  if (!handle) {
#ifdef ZIRAN_WEB_HOST_SUSPENSION
    handle = resume_host_value();
    host_service_finished();
#else
    zx_error("this value service needs host suspension");
#endif
  }
  ZxValue result = get(handle < 0 ? -handle : handle);
  if (!parent_scopes) {
    transient.roots.count = checkpoint;
  }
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

/* A value service that C registered with this engine. */
static WebValueService *own_service(ZxValue name) {
  WebValueService *s = web_value_services;
  while (s && !service_name(s->name, name.heap->text, name.heap->length)) {
    s = s->next;
  }
  return s;
}

/* Whether a service answers strings with strings. One name can have a service
 * of each kind, such as storage. */
static int answers_text(ZxValue name) {
  for (size_t i = 0; i < web_service_count; i++) {
    if (service_name(web_services[i].name, name.heap->text, name.heap->length)) {
      return 1;
    }
  }
  return 0;
}

static ZxValue call_service(ZxRuntime *r, ZxValue name, ZxValue request) {
  ZX_ONLY_OPERATION(ZX_OP_SERVICE);
  if (service_name("distribution", name.heap->text, name.heap->length)) {
    return zx_distribution_state(r, request);
  }
  WebValueService *own = answers_text(name) ? NULL : own_service(name);
  if (own) {
    return own->call(r, own->state, request);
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
  ZX_ONLY_OPERATION(ZX_OP_VALUE_SERVICE);
  WebValueService *own = own_service(name);
  if (own) {
    return own->call(r, own->state, request);
  }
  return zx_web_forward_value_service(name, request);
}

ZxValue zx_web_forward_value_service(ZxValue name, ZxValue request) {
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
  ZX_ONLY_WITH(ZX_PART_HOSTED);
  if (index < 0 || (size_t)index >= web_service_count) {
    return -1;
  }
  WebService *service = &web_services[index];
  return service->call ? service->call(service->state, length, &service_output) : -1;
}

EMSCRIPTEN_KEEPALIVE int zx_web_service_async(int index) {
  ZX_ONLY_WITH(ZX_PART_HOSTED);
  return index >= 0 && (size_t)index < web_service_count &&
         web_services[index].async_call != NULL;
}

EMSCRIPTEN_KEEPALIVE void zx_web_service_start(int index, ptrdiff_t length,
                                               int ticket) {
  ZX_ONLY_WITH(ZX_PART_HOSTED);
  if (index < 0 || (size_t)index >= web_service_count ||
      !web_services[index].async_call) {
    zx_web_service_complete(ticket, NULL, -1);
    return;
  }
  WebService *service = &web_services[index];
  service->async_call(service->state, length, ticket);
}

EMSCRIPTEN_KEEPALIVE const uint16_t *zx_web_service_output(void) {
  ZX_ONLY_WITH(ZX_PART_HOSTED);
  return service_output;
}

EMSCRIPTEN_KEEPALIVE void zx_web_service_dispose(int index) {
  ZX_ONLY_WITH(ZX_PART_HOSTED);
  if (index >= 0 && (size_t)index < web_service_count) {
    dispose_web_service(&web_services[index]);
  }
}

/* UI queries use the same host callbacks as frontend UI builtins. */
/* Answers while the program starts, as zx_ui_prepare does on native hosts. The
 * view replaces it when it opens and adds bounds and focus. */
static ZxValue viewport(ZxRuntime *r) {
  ZX_ONLY_BUILTIN(ZX_BUILTIN_VIEWPORT);
  (void)r;
  return call_host(3, 0, NULL, 0);
}

static ZxValue zone_name(ZxRuntime *r, double time) {
  ZX_ONLY_BUILTIN(ZX_BUILTIN_LOCAL_TIME);
  (void)r;
  ZxValue instant = zx_number(time);
  return call_host(5, 0, &instant, 1);
}

/* The number of the operation COMPARE of LOCALE. */
enum { LOCALE_COMPARE = 20 };

/* Compares two texts by the tag and the rules of the last COMPARE. */
EM_JS(int, host_compare, (const uint16_t *a, size_t m, const uint16_t *b, size_t n),
      { return Module.zxHostCompare(a, m, b, n); });

/* COMPARE tag, text, text and four rules. Sorting repeats it with the same tag and
 * rules, so only the texts cross then. */
static ZxValue compare_text(const ZxValue *operands) {
  static struct {
    uint16_t tag[64];
    size_t length;
    double rules[4];
  } last;

  const ZxHeap *tag = operands[0].heap, *a = operands[1].heap, *b = operands[2].heap;
  bool same = tag->length == last.length &&
              !memcmp(tag->text, last.tag, last.length * sizeof *last.tag);
  for (int i = 0; i < 4; i++) {
    same = same && operands[3 + i].number == last.rules[i];
  }
  if (same) {
    return zx_number(host_compare(a->text, a->length, b->text, b->length));
  }
  ZxValue result = call_host(4, LOCALE_COMPARE, operands, 7);
  last.length = 0;
  if (result.type == ZX_NUMBER && tag->length <= sizeof last.tag / sizeof *last.tag) {
    last.length = tag->length;
    memcpy(last.tag, tag->text, tag->length * sizeof *last.tag);
    for (int i = 0; i < 4; i++) {
      last.rules[i] = operands[3 + i].number;
    }
  }
  return result;
}

/* The browser's Intl answers the operations that ICU does on Linux. */
static ZxValue locale_data(ZxRuntime *r, int operation, const ZxValue *operands,
                           size_t count) {
  ZX_ONLY_BUILTIN(ZX_BUILTIN_LOCALE);
  (void)r;
  bool comparable = operation == LOCALE_COMPARE && count == 7;
  for (size_t i = 0; comparable && i < count; i++) {
    comparable = operands[i].type == (i < 3 ? ZX_STRING : ZX_NUMBER);
  }
  return comparable ? compare_text(operands)
                    : call_host(4, (unsigned)operation, operands, count);
}

/* Native providers use the same scoped browser storage as the TS runtime. */
static ZxValue read_data(ZxRuntime *r, const char *name, const char *key,
                         ZxValue initial) {
  ZX_ONLY_BUILTIN(ZX_BUILTIN_READ_DATA);
  ZxValue args[] = {zx_utf8(r, name), zx_utf8(r, key), initial};
  return call_host(6, 0, args, 3);
}

static void write_data(ZxRuntime *r, const char *name, const char *key, ZxValue value) {
  ZX_ONLY_BUILTIN(ZX_BUILTIN_WRITE_DATA);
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
  ZX_ONLY_WITH(ZX_PART_HOSTED);
  (void)r;
  unsigned id = (unsigned)(uintptr_t)self.heap->items[0].heap->data;
  return call_host(0, id, args, count);
}

EMSCRIPTEN_KEEPALIVE int zx_web_callback(unsigned id) {
  ZX_ONLY_WITH(ZX_PART_HOSTED);
  ZxValue token =
      zx_userdata(&runtime, &callback_class, (void *)(uintptr_t)id, zx_void());
  return put(zx_native_closure(&runtime, call_callback, &token, 1));
}

EMSCRIPTEN_KEEPALIVE unsigned zx_web_callback_id(int id) {
  ZX_ONLY_WITH(ZX_PART_HOSTED);
  ZxValue fn = get(id);
  if (fn.heap->builtin != ZX_HEAP_NATIVE ||
      runtime.natives[fn.heap->function].function != call_callback) {
    return 0;
  }
  return (unsigned)(uintptr_t)fn.heap->items[0].heap->data;
}

static int reply;

static int call(ZxValue fn, const ZxValue *args, size_t count) {
  ZxValue result;
  int ok = zx_protected_call(&runtime, fn, args, count, &result);
  reply = ok ? put(result) : -put(result);
  return reply;
}

/* A fiber switch, such as an async function starting, unwinds the export
   before its result exists. The host reads the finished call's result here. */
EMSCRIPTEN_KEEPALIVE int zx_web_reply(void) {
  return reply;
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
  ZX_ONLY_WITH(ZX_PART_HOSTED);
  ZxValue args[] = {get(target), get(key), get(value)};
  return call(zx_native_closure(&runtime, set_property, NULL, 0), args, 3);
}

EMSCRIPTEN_KEEPALIVE int zx_web_find(int name) {
  ZX_ONLY_WITH(ZX_PART_HOSTED);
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

EMSCRIPTEN_KEEPALIVE int zx_web_export(unsigned module, unsigned index) {
  ZX_ONLY_WITH(ZX_PART_HOSTED);
  ZxValue args[] = {zx_number(module), zx_number(index)};
  return call(zx_native_closure(&runtime, find_export, NULL, 0), args, 2);
}

EMSCRIPTEN_KEEPALIVE int zx_web_find_guest(int name) {
  ZX_ONLY_WITH(ZX_PART_HOSTED);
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
  ZX_ONLY_WITH(ZX_PART_HOSTED);
  ZxValue args[] = {get(name), get(request)};
  return call(zx_native_closure(&runtime, registered_value_service, NULL, 0), args, 2);
}

EMSCRIPTEN_KEEPALIVE int zx_web_get(int target, int key) {
  ZX_ONLY_WITH(ZX_PART_HOSTED);
  ZxValue args[] = {get(target), get(key)};
  return call(zx_native_closure(&runtime, get_property, NULL, 0), args, 2);
}

EMSCRIPTEN_KEEPALIVE int zx_web_call(int fn, const int *ids, size_t count) {
  ZX_ONLY_WITH(ZX_PART_HOSTED);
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
  ZX_ONLY_WITH(ZX_PART_HOSTED);
  ZxValue value = zx_number(argument);
  return call(value_at(&retained, fn), &value, 1);
}

EMSCRIPTEN_KEEPALIVE int zx_web_call_small(int fn, size_t count, int a, int b, int c) {
  ZX_ONLY_WITH(ZX_PART_HOSTED);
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

/* The host page tags its document element and body with the selected view
   and palette; gallery bundles read those ids before anything renders. */
EM_JS(int, host_root_id, (int body, char *buffer, int capacity),
      { return Module.zxRootId(body, buffer, capacity); });

/* The UI adapter supplies element lookups; plain natives have no document. */
ZxValue zx_ui_lookup_element(ZxRuntime *, const char *, int) __attribute__((weak));

ZxValue zx_ui_active_element(void) __attribute__((weak));

static ZxValue root_element(ZxRuntime *r, int body) {
  char id[128];
  int length = host_root_id(body, id, (int)sizeof id);
  if (length < 0) {
    return zx_null();
  }
  id[sizeof id - 1] = '\0';
  ZxValue keys[] = {zx_utf8(r, "id")};
  ZxValue values[] = {zx_utf8(r, id)};
  return zx_object(r, keys, values, 1);
}

static ZxValue doc_query_selector(ZxRuntime *r, ZxValue self, const ZxValue *args,
                                  size_t count) {
  (void)self;
  if (!zx_ui_lookup_element) {
    return zx_null();
  }
  if (count != 1 || args[0].type != ZX_STRING) {
    zx_error("document.querySelector requires a selector string");
  }
  char *query = zx_to_utf8(r, args[0]);
  if (!query) {
    zx_error("out of memory");
  }
  if (!strcmp(query, "html") || !strcmp(query, ":root")) {
    ZxValue found = root_element(r, 0);
    free(query);
    return found;
  }
  if (!strcmp(query, "body")) {
    ZxValue found = root_element(r, 1);
    free(query);
    return found;
  }
  ZxValue found = zx_ui_lookup_element(r, query, 0);
  free(query);
  return found;
}

static ZxValue doc_element_by_id(ZxRuntime *r, ZxValue self, const ZxValue *args,
                                 size_t count) {
  (void)self;
  if (!zx_ui_lookup_element) {
    return zx_null();
  }
  if (count != 1 || args[0].type != ZX_STRING) {
    zx_error("document.getElementById requires a name string");
  }
  char *name = zx_to_utf8(r, args[0]);
  if (!name) {
    zx_error("out of memory");
  }
  ZxValue found = zx_ui_lookup_element(r, name, 1);
  free(name);
  return found;
}

static ZxValue doc_create(ZxRuntime *r, ZxValue self, const ZxValue *args,
                          size_t count) {
  (void)r;
  (void)self;
  (void)args;
  (void)count;
  zx_error(
      "this page creates elements with document, but it runs in the WebAssembly "
      "engine, which has no DOM. A <window>, a game or a script engine selects that "
      "engine. Show the page in a <window>, or leave them out to use the DOM");
}

static ZxValue active_element(ZxRuntime *r, ZxValue self, const ZxValue *args,
                              size_t count) {
  (void)self;
  (void)args;
  (void)count;
  ZxValue current = zx_ui_active_element ? zx_ui_active_element() : zx_null();
  return current.type == ZX_NULL ? root_element(r, 1) : current;
}

static void hide_member(ZxRuntime *r, ZxValue object, ZxValue name, ZxValue value,
                        int fixed) {
  ZxValue keys[] = {zx_utf8(r, "value"), zx_utf8(r, "writable"),
                    zx_utf8(r, "configurable")};
  ZxValue flags[] = {value, zx_boolean(!fixed), zx_boolean(!fixed)};
  ZxValue define[] = {object, name, zx_object(r, keys, flags, 3)};
  zx_call(r, zx_builtin(r, ZX_BUILTIN_PROPERTY_DEFINE), define, 3);
}

/* Gives the window the values of the language that the program names in its texts.
 * ARGS[0] is the function that has them and lists their names. */
static ZxValue name_globals(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                            size_t count) {
  if (!count || args[0].type != ZX_FUNCTION) {
    return zx_void();
  }
  ZxValue live[] = {args[0], zx_call(r, args[0], NULL, 0), zx_void()};
  ZxRoots roots = {r->roots, live, 3};
  r->roots = &roots;
  for (size_t i = 0; live[1].type == ZX_ARRAY && i < live[1].heap->length; i++) {
    ZxValue name = live[1].heap->items[i];
    if (!zx_has(r, fn.heap->items[0], name)) {
      live[2] = zx_call(r, live[0], &name, 1);
      hide_member(r, fn.heap->items[0], name, live[2], 0);
    }
  }
  r->roots = roots.parent;
  return zx_void();
}

static ZxValue host_document(ZxRuntime *r, ZxValue window) {
  /* Page globals and the timer builtins use the same defaultView, even in
   * an image that needs the C executor and has no browser DOM. */
  zx_set(r, window, zx_utf8(r, "window"), window);
  zx_set(r, window, zx_utf8(r, "self"), window);
  hide_member(r, window, zx_utf8(r, "globalThis"), window, 0);
  hide_member(r, window, zx_utf8(r, "NaN"), zx_number(NAN), 1);
  hide_member(r, window, zx_utf8(r, "Infinity"), zx_number(INFINITY), 1);
  hide_member(r, window, zx_utf8(r, "undefined"), zx_void(), 1);
  ZxValue create = zx_native_closure(r, doc_create, NULL, 0);
  ZxValue keys[] = {zx_utf8(r, "querySelector"),   zx_utf8(r, "getElementById"),
                    zx_utf8(r, "defaultView"),     zx_utf8(r, "createElement"),
                    zx_utf8(r, "createElementNS"), zx_utf8(r, "createTextNode")};
  ZxValue values[] = {zx_native_closure(r, doc_query_selector, NULL, 0),
                      zx_native_closure(r, doc_element_by_id, NULL, 0),
                      window,
                      create,
                      create,
                      create};
  ZxValue doc = zx_object(r, keys, values, 6);
  ZxValue getter = zx_native_closure(r, active_element, NULL, 0),
          key = zx_utf8(r, "get");
  ZxValue active[] = {doc, zx_utf8(r, "activeElement"), zx_object(r, &key, &getter, 1)};
  zx_call(r, zx_builtin(r, ZX_BUILTIN_PROPERTY_DEFINE), active, 3);
  ZxValue setter = zx_native_closure(r, name_globals, &window, 1);
  ZxValue language[] = {doc, zx_utf8(r, "[[language]]"), zx_void()};
  key = zx_utf8(r, "set");
  language[2] = zx_object(r, &key, &setter, 1);
  zx_call(r, zx_builtin(r, ZX_BUILTIN_PROPERTY_DEFINE), language, 3);
  return doc;
}

static ZxValue page_now(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t count) {
  (void)r;
  (void)fn;
  (void)args;
  (void)count;
  return zx_number(emscripten_get_now());
}

static ZxValue performance_object(ZxRuntime *r) {
  ZxValue names[] = {zx_utf8(r, "now"), zx_utf8(r, "timeOrigin")};
  ZxValue values[] = {zx_native_closure(r, page_now, NULL, 0),
                      zx_number(EM_ASM_DOUBLE({ return performance.timeOrigin; }))};
  return zx_object(r, names, values, 2);
}

#ifndef ZX_NO_ASYNC
/* Without a DOM host, document.defaultView carries the timer globals. They
   run on the ZX scheduler after every job queued before them, as in the
   native runner. Callback failures and rejections that remain unhandled
   after the jobs drain reach the browser when the step returns. */
enum { TIMER_CALLBACK, TIMER_ARGUMENTS, TIMER_ID, TIMER_INTERVAL, TIMER_CONTEXT };

enum {
  TIMERS_ACTIVE,
  TIMERS_COUNTER,
  TIMERS_ERRORS,
  TIMERS_REJECTIONS,
  TIMERS_DOCUMENT,
  TIMERS_FRAMES
};

static int timers;
/* Whether the page has been asked for its next picture. */
static int frame_requested;

static ZxValue timer_state(void) {
  return value_at(&retained, timers);
}

static void append(ZxValue list, ZxValue value) {
  zx_set(&runtime, list, zx_number(list.heap->length), value);
}

static ZxValue take_record(int list, double id, int keep) {
  ZxValue active = timer_state().heap->items[list];
  for (size_t i = 0; i < active.heap->length; i++) {
    ZxValue record = active.heap->items[i];
    if (record.heap->items[TIMER_ID].number == id) {
      if (!keep) {
        memmove(active.heap->items + i, active.heap->items + i + 1,
                (active.heap->length - i - 1) * sizeof(ZxValue));
        active.heap->length--;
      }
      return record;
    }
  }
  return zx_void();
}

static ZxValue take_timer(double id, int keep) {
  return take_record(TIMERS_ACTIVE, id, keep);
}

static void timer_fire(void *host, ZxValue value, int ok);

static void report_failures(void) {
  ZxValue errors = timer_state().heap->items[TIMERS_ERRORS];
  ZxValue rejections = timer_state().heap->items[TIMERS_REJECTIONS];
  for (size_t i = 0; i < errors.heap->length; i++) {
    host_async_failed(keep_failure(errors.heap->items[i]), 0);
  }
  errors.heap->length = 0;
  for (size_t i = 0; i < rejections.heap->length; i++) {
    ZxValue promise = rejections.heap->items[i];
    if (zx_promise_notify_unhandled(promise)) {
      host_async_failed(keep_failure(zx_promise_value(promise)), 1);
    }
  }
  rejections.heap->length = 0;
}

static void arm_timer(ZxRuntime *r, double id, double delay) {
  ZxValue milliseconds = zx_number(delay);
  ZxValue promise = zx_promise_builtin(r, ZX_BUILTIN_DELAY, &milliseconds, 1);
  zx_promise_then(r, promise, timer_fire, (void *)(uintptr_t)id);
}

static void timer_fire(void *host, ZxValue value, int ok) {
  (void)value;
  (void)ok;
  double id = (double)(uintptr_t)host;
  ZxValue record = take_timer(id, 1);
  if (record.type == ZX_VOID) {
    return;
  }
  /* The jobs before this timer have drained, as at a browser checkpoint. */
  report_failures();
  ZxRoots roots = {runtime.roots, &record, 1};
  runtime.roots = &roots;
  double interval = record.heap->items[TIMER_INTERVAL].number;
  if (interval > 0) {
    arm_timer(&runtime, id, interval);
  } else {
    take_timer(id, 0);
  }
  ZxValue arguments = record.heap->items[TIMER_ARGUMENTS], error;
  if (!zx_context_call(&runtime, record.heap->items[TIMER_CONTEXT],
                       record.heap->items[TIMER_CALLBACK], arguments.heap->items,
                       arguments.heap->length, &error)) {
    append(timer_state().heap->items[TIMERS_ERRORS], error);
  }
  runtime.roots = roots.parent;
}

static double timer_delay(const ZxValue *args, size_t count) {
  double delay = count > 1 && args[1].type == ZX_NUMBER ? trunc(args[1].number) : 0;
  return delay >= 0 && delay <= 2147483647 ? delay : 0;
}

static ZxValue set_timer(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t count) {
  if (!count || args[0].type != ZX_FUNCTION) {
    zx_throw_error(r, ZX_BUILTIN_TYPE_ERROR, "timer callback required");
  }
  ZxValue state = timer_state();
  double id = ++state.heap->items[TIMERS_COUNTER].number;
  double delay = timer_delay(args, count);
  double interval = zx_truth(fn.heap->items[0]) ? fmax(1, delay) : 0;
  ZxValue record[] = {
      args[0], count > 2 ? zx_array(r, args + 2, count - 2) : zx_array(r, NULL, 0),
      zx_number(id), zx_number(interval), zx_async_context(r)};
  append(state.heap->items[TIMERS_ACTIVE], zx_array(r, record, 5));
  arm_timer(r, id, delay);
  return zx_number(id);
}

static ZxValue clear_timer(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                           size_t count) {
  (void)r;
  (void)fn;
  if (count && args[0].type == ZX_NUMBER) {
    take_timer(args[0].number, 0);
  }
  return zx_void();
}

static ZxValue request_frame(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                             size_t count) {
  (void)fn;
  if (!count || args[0].type != ZX_FUNCTION) {
    zx_throw_error(r, ZX_BUILTIN_TYPE_ERROR, "frame callback required");
  }
  ZxValue state = timer_state();
  double id = ++state.heap->items[TIMERS_COUNTER].number;
  ZxValue record[] = {args[0], zx_void(), zx_number(id), zx_number(0),
                      zx_async_context(r)};
  append(state.heap->items[TIMERS_FRAMES], zx_array(r, record, 5));
  if (!frame_requested) {
    frame_requested = 1;
    host_request_frame();
  }
  return zx_number(id);
}

static ZxValue cancel_frame(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                            size_t count) {
  (void)r;
  (void)fn;
  if (count && args[0].type == ZX_NUMBER) {
    take_record(TIMERS_FRAMES, args[0].number, 0);
  }
  return zx_void();
}

/* Calls what waited for this picture. A callback's jobs run before the next
   callback, and a frame requested meanwhile waits for the next picture. */
static ZxValue run_frames(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t count) {
  (void)fn;
  (void)count;
  ZxValue state = timer_state(), frames = state.heap->items[TIMERS_FRAMES];
  double last = state.heap->items[TIMERS_COUNTER].number;
  while (frames.heap->length &&
         frames.heap->items[0].heap->items[TIMER_ID].number <= last) {
    ZxValue record = take_record(TIMERS_FRAMES,
                                 frames.heap->items[0].heap->items[TIMER_ID].number, 0);
    ZxRoots roots = {r->roots, &record, 1};
    r->roots = &roots;
    ZxValue error;
    if (!zx_context_call(r, record.heap->items[TIMER_CONTEXT],
                         record.heap->items[TIMER_CALLBACK], args, 1, &error)) {
      append(state.heap->items[TIMERS_ERRORS], error);
    }
    zx_async_step(r, SIZE_MAX);
    r->roots = roots.parent;
  }
  return zx_boolean(1);
}

static ZxValue queue_microtask(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                               size_t count) {
  (void)fn;
  if (!count || args[0].type != ZX_FUNCTION) {
    zx_throw_error(r, ZX_BUILTIN_TYPE_ERROR, "microtask callback required");
  }
  zx_async_call(r, args[0], NULL, 0);
  return zx_void();
}

static void track_rejection(ZxRuntime *r, ZxValue promise, int handled) {
  (void)r;
  if (!handled) {
    append(timer_state().heap->items[TIMERS_REJECTIONS], promise);
  }
}

static ZxValue timer_document(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                              size_t count) {
  (void)r;
  (void)fn;
  (void)args;
  (void)count;
  return timer_state().heap->items[TIMERS_DOCUMENT];
}

static void install_timers(ZxRuntime *r) {
  ZxValue repeat[] = {zx_boolean(0), zx_boolean(1)};
  ZxValue names[] = {zx_utf8(r, "setTimeout"),
                     zx_utf8(r, "setInterval"),
                     zx_utf8(r, "clearTimeout"),
                     zx_utf8(r, "clearInterval"),
                     zx_utf8(r, "requestAnimationFrame"),
                     zx_utf8(r, "cancelAnimationFrame"),
                     zx_utf8(r, "queueMicrotask"),
                     zx_utf8(r, "performance")};
  ZxValue functions[] = {zx_native_closure(r, set_timer, &repeat[0], 1),
                         zx_native_closure(r, set_timer, &repeat[1], 1),
                         zx_native_closure(r, clear_timer, NULL, 0),
                         zx_native_closure(r, clear_timer, NULL, 0),
                         zx_native_closure(r, request_frame, NULL, 0),
                         zx_native_closure(r, cancel_frame, NULL, 0),
                         zx_native_closure(r, queue_microtask, NULL, 0),
                         performance_object(r)};
  ZxValue window = zx_object(r, names, functions, sizeof names / sizeof *names);
  ZxValue document = host_document(r, window);
  ZxValue state[] = {zx_array(r, NULL, 0), zx_number(0), zx_array(r, NULL, 0),
                     zx_array(r, NULL, 0), document,     zx_array(r, NULL, 0)};
  timers = add(&retained, zx_array(r, state, sizeof state / sizeof *state));
  r->builtins[ZX_BUILTIN_DOCUMENT] = zx_native_closure(r, timer_document, NULL, 0);
  /* The compiler lowers document.querySelector(...) and document.getElementById(...)
   * to these builtins directly, so both forms need host implementations. */
  r->builtins[ZX_BUILTIN_QUERY_SELECTOR] =
      zx_native_closure(r, doc_query_selector, NULL, 0);
  r->builtins[ZX_BUILTIN_ELEMENT_BY_ID] =
      zx_native_closure(r, doc_element_by_id, NULL, 0);
  r->promise_rejection = track_rejection;
}
#else
static ZxValue sync_document(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                             size_t count) {
  (void)r;
  (void)args;
  (void)count;
  return fn.heap->items[0];
}

/* Gallery pages read the host document before any timers exist, so a sync
   build still carries the document host, and its clock. */
static void install_document(ZxRuntime *r) {
  ZxValue name = zx_utf8(r, "performance"), clock = performance_object(r);
  ZxValue document = host_document(r, zx_object(r, &name, &clock, 1));
  r->builtins[ZX_BUILTIN_DOCUMENT] = zx_native_closure(r, sync_document, &document, 1);
  r->builtins[ZX_BUILTIN_QUERY_SELECTOR] =
      zx_native_closure(r, doc_query_selector, NULL, 0);
  r->builtins[ZX_BUILTIN_ELEMENT_BY_ID] =
      zx_native_closure(r, doc_element_by_id, NULL, 0);
}
#endif

/* The page's document as the platform import html.document. */
static ZxValue html_document(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t n) {
  (void)fn;
  if (n && zx_truth(args[0]) && !host_page()) {
    return zx_void();
  }
  ZxValue document = r->builtins[ZX_BUILTIN_DOCUMENT];
  return document.type == ZX_FUNCTION ? zx_call(r, document, NULL, 0) : document;
}

static ZxValue register_modules(ZxRuntime *r, ZxValue self, const ZxValue *args,
                                size_t count) {
  (void)self;
  (void)count;
  /* JS-executed images keep the program in the browser VM. */
  if (program_loaded ? r->program.view >= 0 : args[0].number != 0) {
    zx_register_unsupported_window(r);
  }
#ifndef ZX_NO_ASYNC
  if (program_loaded) {
    install_timers(r);
  }
#else
  if (program_loaded) {
    install_document(r);
  }
#endif
  if (program_loaded) {
    zx_register_native(r, "html.document", html_document);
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

static void release_web_image(const unsigned char *bytes, size_t size) {
  (void)size;
  free((void *)bytes);
}

/* The browser hands over a private zx_web_alloc buffer on success. Keep the
   copying entry above for callers that reuse or free their input. The same
   protected eager reader validates every body and resource in both cases. */
EMSCRIPTEN_KEEPALIVE int zx_web_program_take(unsigned char *bytes, size_t size) {
  ZxProgram *program = &runtime.program;
  if (program_loaded || program->mapped) {
    return -put(zx_utf8(&runtime, "runtime already has a program"));
  }
  program->mapped = bytes;
  program->mapped_size = size;
  int result = zx_web_program_load(bytes, size);
  if (result >= 0 && program->borrowed_resources) {
    program->release_image = release_web_image;
  } else {
    program->mapped = NULL;
    program->mapped_size = 0;
    if (result >= 0) {
      free(bytes);
    } else if (program->resources) {
      /* A late validation failure can leave partially read resources. No
         pointer into the caller's buffer may survive its return. */
      for (uint32_t i = 0; i < program->borrowed_resources; ++i) {
        program->resources[i].bytes = NULL;
        program->resources[i].length = 0;
      }
    }
  }
  return result;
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

#ifndef ZX_NO_ASYNC
/* A pending root settles before the program counts as started, as in the
   browser VM. The view or script result replaces the promise. */
static void root_settled(void *host, ZxValue value, int ok) {
  (void)host;
  if (ok) {
    runtime.root = value;
  }
  host_started(ok, ok ? 0 : keep_failure(value));
}
#endif

/* A fiber switch unwinds an exported call before its result is available.
   Report completion from the resumed C stack instead of returning that value. */
EMSCRIPTEN_KEEPALIVE void zx_web_start(void) {
  ZxValue result;
  int ok = zx_protected_call(
      &runtime, zx_native_closure(&runtime, start_program, NULL, 0), NULL, 0, &result);
#ifndef ZX_NO_ASYNC
  if (ok && zx_is_promise(result)) {
    zx_promise_then(&runtime, result, root_settled, NULL);
    return;
  }
#endif
  host_started(ok, ok ? 0 : keep_failure(result));
}

#ifndef ZX_NO_ASYNC
static ZxValue step_tasks(ZxRuntime *r, ZxValue self, const ZxValue *args,
                          size_t count) {
  (void)self;
  (void)args;
  (void)count;
  return zx_boolean(zx_async_step(r, SIZE_MAX));
}

/* Zero means runnable work or failures to report, a negative delay means
   nothing is scheduled. */
EMSCRIPTEN_KEEPALIVE double zx_web_async_delay(void) {
  if (zx_async_ready(&runtime) ||
      (timers && (timer_state().heap->items[TIMERS_ERRORS].heap->length ||
                  timer_state().heap->items[TIMERS_REJECTIONS].heap->length))) {
    return 0;
  }
  return zx_async_delay_ms(&runtime, -1);
}

/* Like zx_web_start, it reports from the C stack that finished, after the
   failures it collected. */
static void step(ZxNative work, const ZxValue *args, size_t count) {
  ZxValue result;
  int ok = zx_protected_call(&runtime, zx_native_closure(&runtime, work, NULL, 0), args,
                             count, &result);
  if (!ok) {
    host_async_failed(keep_failure(result), 0);
  }
  if (timers) {
    report_failures();
  }
  host_async_stepped(ok && zx_truth(result), zx_web_async_delay());
}

/* Runs every runnable job and due timer. */
EMSCRIPTEN_KEEPALIVE void zx_web_async_step(void) {
  step(step_tasks, NULL, 0);
}

/* The page shows its next picture at TIME. */
EMSCRIPTEN_KEEPALIVE void zx_web_async_frame(double time) {
  ZxValue now = zx_number(time);
  frame_requested = 0;
  step(run_frames, &now, 1);
}
#endif

/* USED calls of ZX_CALL_DEPTH do not fit the browser's stack here. */
EMSCRIPTEN_KEEPALIVE int zx_web_init(int has_view, unsigned used) {
  /* A page asks for one line at a time. A buffered stream would ask until its
     buffer is full. */
  setvbuf(stdin, NULL, _IONBF, 0);
  transient.roots.parent = &retained.roots;
  runtime.roots = &transient.roots;
  runtime.write = write;
  runtime.now = now;
  runtime.park_isolated = host_park_isolated;
  runtime.random_bytes = random_bytes;
  runtime.call_service = call_service;
  runtime.call_value_service = call_value_service;
  runtime.viewport = has_view ? viewport : NULL;
  runtime.zone_name = zone_name;
  runtime.locale_data = locale_data;
  runtime.read_data = read_data;
  runtime.write_data = write_data;
  runtime.explicit_services = 1;
  runtime.depth = used;
  ZxValue view = zx_boolean(has_view);
  return call(zx_native_closure(&runtime, register_modules, NULL, 0), &view, 1);
}

EMSCRIPTEN_KEEPALIVE void zx_web_dispose(void) {
  dispose_web_services();
#ifdef ZX_LIVE_CODE
  if (ZX_EXISTS(ZX_PART_LIVE)) {
    zx_live_release();
  }
#endif
  zx_dispose(&runtime);
  free(transient.roots.values);
  free(retained.roots.values);
  transient = retained = (Handles){0};
  released = 0;
  program_loaded = 0;
#ifndef ZX_NO_ASYNC
  timers = 0;
#endif
}
