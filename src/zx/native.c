#include "heap.h"
#include "opcodes.h"
#include <stdlib.h>
#include <string.h>

/* The first component names a package and may contain hyphens. Subsequent
   components are identifiers such as graphics.rectangle. */
int zx_native_name(const uint16_t *text, size_t length) {
  if (!length || length > 127 || text[0] < 'a' || text[0] > 'z') {
    return 0;
  }
  int package = 1;
  for (size_t i = 0; i < length; i++) {
    unsigned c = text[i];
    int letter = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
    int digit = c >= '0' && c <= '9';
    if (c == '.') {
      package = 0;
      if (i + 1 == length || text[i + 1] == '.') {
        return 0;
      }
    } else if (!letter && !digit && !(package && c == '-')) {
      return 0;
    }
  }
  return 1;
}

/* Keep the two lookup tables after the entries in one runtime-owned allocation.
 * Slots hold one-based indices so no pointer survives a registry resize. Named
 * aliases have distinct entries but lookup by function keeps the first one. */
typedef struct {
  uint32_t name, function;
} NativeSlot;

/* Tiny hosts can scan their first allocation more cheaply than hashing it. */
enum { NATIVE_SCAN_LIMIT = 16 };

static NativeSlot *native_slots(ZxRuntime *r) {
  return (NativeSlot *)(r->natives + r->native_capacity);
}

static uint32_t *function_slot(ZxRuntime *r, ZxNative function) {
  NativeSlot *slots = native_slots(r);
  size_t mask = r->native_capacity * 2 - 1;
  uintptr_t address = (uintptr_t)function;
  size_t i = (address ^ (address >> 4) ^ (address >> 12)) & mask;
  while (slots[i].function && r->natives[slots[i].function - 1].function != function) {
    i = (i + 1) & mask;
  }
  return &slots[i].function;
}

static uint32_t *name_slot(ZxRuntime *r, const char *name) {
  uint32_t hash = 2166136261u;
  for (const unsigned char *p = (const unsigned char *)name; *p; p++) {
    hash = (hash ^ *p) * 16777619u;
  }
  NativeSlot *slots = native_slots(r);
  size_t mask = r->native_capacity * 2 - 1;
  size_t i = hash & mask;
  while (slots[i].name && strcmp(r->natives[slots[i].name - 1].name, name)) {
    i = (i + 1) & mask;
  }
  return &slots[i].name;
}

static ZxNativeEntry *entry_for_function(ZxRuntime *r, ZxNative function) {
  if (r->native_capacity <= NATIVE_SCAN_LIMIT) {
    for (size_t i = 0; i < r->native_count; i++) {
      if (r->natives[i].function == function) {
        return &r->natives[i];
      }
    }
    return NULL;
  }
  uint32_t id = *function_slot(r, function);
  return id ? &r->natives[id - 1] : NULL;
}

static ZxNativeEntry *entry_for_name(ZxRuntime *r, const char *name) {
  if (r->native_capacity <= NATIVE_SCAN_LIMIT) {
    for (size_t i = 0; i < r->native_count; i++) {
      if (r->natives[i].name && !strcmp(r->natives[i].name, name)) {
        return &r->natives[i];
      }
    }
    return NULL;
  }
  uint32_t id = *name_slot(r, name);
  return id ? &r->natives[id - 1] : NULL;
}

static void index_entry(ZxRuntime *r, size_t i) {
  ZxNativeEntry *entry = &r->natives[i];
  uint32_t *slot = function_slot(r, entry->function);
  if (!*slot) {
    *slot = (uint32_t)i + 1;
  }
  if (entry->name) {
    slot = name_slot(r, entry->name);
    if (!*slot) {
      *slot = (uint32_t)i + 1;
    }
  }
}

static ZxNativeEntry *add_entry(ZxRuntime *r, const char *name, ZxNative function) {
  if (r->native_count == r->native_capacity) {
    size_t capacity = r->native_capacity ? r->native_capacity * 2 : NATIVE_SCAN_LIMIT;
    size_t width = sizeof(ZxNativeEntry);
    if (capacity > NATIVE_SCAN_LIMIT) {
      width += 2 * sizeof(NativeSlot);
    }
    if (capacity <= r->native_capacity || capacity > UINT32_MAX ||
        capacity > SIZE_MAX / width) {
      zx_error("native registry too large");
    }
    ZxNativeEntry *grown = realloc(r->natives, capacity * width);
    if (!grown) {
      zx_error("out of memory");
    }
    r->natives = grown;
    r->native_capacity = capacity;
    if (capacity > NATIVE_SCAN_LIMIT) {
      memset(native_slots(r), 0, capacity * 2 * sizeof(NativeSlot));
      for (size_t i = 0; i < r->native_count; i++) {
        index_entry(r, i);
      }
    }
  }
  ZxNativeEntry *entry = &r->natives[r->native_count++];
  *entry = (ZxNativeEntry){.name = name, .function = function, .value = zx_void()};
  if (r->native_capacity > NATIVE_SCAN_LIMIT) {
    index_entry(r, r->native_count - 1);
  }
  return entry;
}

static ZxNativeEntry *provider(ZxRuntime *r, ZxNative function) {
  ZxNativeEntry *entry = entry_for_function(r, function);
  return entry ? entry : add_entry(r, NULL, function);
}

void zx_register_first(ZxRuntime *r, ZxNative function, ZxNative first) {
  provider(r, function)->first = first;
}

void zx_register_rows(ZxRuntime *r, ZxNative function, ZxRowFunction rows) {
  provider(r, function)->rows = rows;
}

void zx_register_iterator(ZxRuntime *r, ZxNative function, ZxIteratorSpan span) {
  provider(r, function)->iterator = span;
}

void zx_register_batch_method(ZxRuntime *r, ZxNative function, ZxBatchMethod batch,
                              int writes) {
  ZxNativeEntry *entry = provider(r, function);
  entry->batch = batch;
  entry->writes = writes;
}

static ZxValue function_value(ZxRuntime *r, size_t index, const ZxValue *captures,
                              size_t count) {
  ZxValue value = zx_heap_value(r, ZX_FUNCTION, count);
  value.heap->builtin = ZX_HEAP_NATIVE;
  value.heap->function = (uint32_t)index;
  if (count) {
    memcpy(value.heap->items, captures, count * sizeof *captures);
  }
  return value;
}

void zx_register_native(ZxRuntime *r, const char *name, ZxNative function) {
  if (!name || !*name || !function) {
    zx_error("native registration requires a name and a function");
  }
  if (entry_for_name(r, name)) {
    zx_error("native %s is registered twice", name);
  }
  add_entry(r, name, function);
}

void zx_register_native_with_captures(ZxRuntime *r, const char *name, ZxNative function,
                                      const ZxValue *captures, size_t count) {
  zx_register_native(r, name, function);
  size_t index = r->native_count - 1;
  r->natives[index].value = function_value(r, index, captures, count);
}

/* These bindings operate on guest values and browser/UI coordinates, or call an
   explicit callback supplied by the guest. Review each name before admitting
   it here. In particular, installation, filesystem, clipboard and process
   access require the host's broker. */
int zx_guest_native_allowed(ZxValue name) {
  static const char *const allowed[] = {"app.dispatch",
                                        "color.rgb",
                                        "csv.format",
                                        "csv.parse",
                                        "formula.columnName",
                                        "formula.findReference",
                                        "formula.relocate",
                                        "formula.sheetPrefix",
                                        "i18n.languages",
                                        "icons.Coin",
                                        "icons.Icon",
                                        "icons.catalog",
                                        "icons.icon",
                                        "icons.iconNamed",
                                        "json.copyObject",
                                        "json.isObject",
                                        "json.mergeObject",
                                        "mui.Accordion",
                                        "mui.Checkbox",
                                        "mui.CircularProgress",
                                        "mui.LanguageMenu",
                                        "mui.LinearProgress",
                                        "mui.Menu",
                                        "mui.RadioGroup",
                                        "mui.Slider",
                                        "mui.Switch",
                                        "mui.TabPanel",
                                        "mui.Tabs",
                                        "mui.createTheme",
                                        "mui.fromSystemTheme",
                                        "mui.spacing",
                                        "mui.systemTheme",
                                        "scroll.scrollBy",
                                        "storage.accountDocuments",
                                        "storage.documentClient",
                                        "text.byteLength",
                                        "text.decodeUtf8",
                                        "text.encodeUtf8",
                                        "text.equalIgnoringCase",
                                        "text.integer",
                                        "text.trim",
                                        "theme.parseSystemTheme",
                                        "theme.readSystemTheme",
                                        "three.Canvas",
                                        "time.calendarDate",
                                        "time.clockMinute",
                                        "time.clockText",
                                        "time.containsDay",
                                        "time.dateText",
                                        "time.dayOrdinal",
                                        "time.fromLocalMinute",
                                        "time.lastDayOfMonth",
                                        "time.localDate",
                                        "time.localMinute",
                                        "time.now",
                                        "time.today",
                                        "time.weekday",
                                        "ui.Dialog",
                                        "ui.DialogActions",
                                        "ui.DialogBody",
                                        "ui.Popover",
                                        "ui.VirtualList",
                                        "ui.animationClock",
                                        "ui.rowWindow"};
  if (name.type != ZX_STRING) {
    return 0;
  }
  for (size_t i = 0; i < sizeof allowed / sizeof *allowed; i++) {
    const char *binding = allowed[i];
    size_t length = strlen(binding);
    if (name.heap->length != length) {
      continue;
    }
    size_t j = 0;
    while (j < length && name.heap->text[j] == (unsigned char)binding[j]) {
      j++;
    }
    if (j == length) {
      return 1;
    }
  }
  return 0;
}

/* Provider identifiers normally fit on the stack. Preserve UTF-8 conversion
 * and the same lookup semantics for host-supplied names of any length. */
static ZxNativeEntry *entry_for_value(ZxRuntime *r, ZxValue name) {
  if (name.type == ZX_STRING && name.heap->length <= 127) {
    char text[3 * 127 + 1];
    zx_encode_utf8(name.heap, text);
    return entry_for_name(r, text);
  }
  char *text = zx_to_utf8(r, name);
  ZxNativeEntry *entry = entry_for_name(r, text);
  free(text);
  return entry;
}

static ZxNativeEntry *guest_entry(ZxRuntime *r, ZxValue name) {
  if (!zx_guest_native_allowed(name)) {
    return NULL;
  }
  ZxNativeEntry *entry = entry_for_value(r, name);
  return entry && (entry->value.type != ZX_FUNCTION || !entry->value.heap->length)
             ? entry
             : NULL;
}

ZxValue zx_guest_native(ZxRuntime *r, ZxValue name) {
  ZxNativeEntry *entry = guest_entry(r, name);
  if (!entry) {
    zx_error("native binding is unavailable to this embedded program");
  }
  return function_value(r, (size_t)(entry - r->natives), NULL, 0);
}

void zx_link_guest_natives(ZxRuntime *child, ZxRuntime *parent) {
  /* A C binding may call another admitted binding without a NATIVE instruction
     in guest bytecode. Link the reviewed, uncaptured entries for those calls. */
  for (size_t i = 0; i < parent->native_count; i++) {
    if (!parent->natives[i].name) {
      continue;
    }
    ZxValue name = zx_utf8(child, parent->natives[i].name);
    ZxNativeEntry *entry = guest_entry(parent, name);
    if (entry && !entry_for_name(child, entry->name)) {
      zx_register_native(child, entry->name, entry->function);
    }
  }
}

struct ZxGuestGrant {
  struct ZxGuestGrant *next;
  const char *name;
  const ZxGuestBinding *bindings;
};

void zx_register_guest_grant(ZxRuntime *r, const char *grant,
                             const ZxGuestBinding *bindings) {
  if (!grant || !*grant || !bindings) {
    zx_error("a guest grant needs a name and its bindings");
  }
  for (struct ZxGuestGrant *g = r->guest_grants; g; g = g->next) {
    if (!strcmp(g->name, grant)) {
      zx_error("guest grant %s is registered twice", grant);
    }
  }
  struct ZxGuestGrant *added = malloc(sizeof *added);
  if (!added) {
    zx_error("out of memory");
  }
  *added = (struct ZxGuestGrant){r->guest_grants, grant, bindings};
  r->guest_grants = added;
}

int zx_guest_grant_known(ZxRuntime *r, const char *grant) {
  for (struct ZxGuestGrant *g = r->guest_grants; g; g = g->next) {
    if (!strcmp(g->name, grant)) {
      return 1;
    }
  }
  return 0;
}

static const ZxGuestBinding *grant_bindings(ZxRuntime *r, const char *grant) {
  for (struct ZxGuestGrant *g = r->guest_grants; g; g = g->next) {
    if (!strcmp(g->name, grant)) {
      return g->bindings;
    }
  }
  return NULL;
}

int zx_guest_grants_compatible(ZxRuntime *r, char *const *grants, size_t count) {
  for (size_t i = 0; i < count; i++) {
    const ZxGuestBinding *bindings = grant_bindings(r, grants[i]);
    if (!bindings) {
      return 0;
    }
    for (size_t position = 0; bindings[position].name; position++) {
      if (zx_guest_native_allowed(zx_utf8(r, bindings[position].name))) {
        return 0;
      }
      for (size_t j = 0; j <= i; j++) {
        const ZxGuestBinding *other = grant_bindings(r, grants[j]);
        for (size_t seen = 0; other[seen].name; seen++) {
          if ((j < i || seen < position) &&
              !strcmp(other[seen].name, bindings[position].name)) {
            return 0;
          }
        }
      }
    }
  }
  return 1;
}

int zx_link_guest_grant(ZxRuntime *child, ZxRuntime *parent, const char *grant) {
  const ZxGuestBinding *bindings = grant_bindings(parent, grant);
  if (!bindings) {
    return 0;
  }
  for (const ZxGuestBinding *b = bindings; b->name; b++) {
    if (entry_for_name(child, b->name)) {
      return 0;
    }
  }
  for (const ZxGuestBinding *b = bindings; b->name; b++) {
    add_entry(child, b->name, b->function);
  }
  return 1;
}

ZxValue zx_native(ZxRuntime *r, ZxValue name) {
  ZxNativeEntry *entry = entry_for_value(r, name);
  if (!entry) {
    char *text = zx_to_utf8(r, name);
    char missing[256];
    snprintf(missing, sizeof missing, "%s", text);
    free(text);
    zx_error("native %s is not linked into this program", missing);
  }
  if (entry->value.type != ZX_FUNCTION) {
    entry->value = function_value(r, (size_t)(entry - r->natives), NULL, 0);
  }
  return entry->value;
}

ZxValue zx_native_closure(ZxRuntime *r, ZxNative function, const ZxValue *captures,
                          size_t count) {
  ZxNativeEntry *entry = entry_for_function(r, function);
  if (!entry) {
    entry = add_entry(r, NULL, function);
  }
  return function_value(r, (size_t)(entry - r->natives), captures, count);
}

static _Thread_local int native_receiver;

int zx_native_has_receiver(void) {
  return native_receiver;
}

void zx_native_set_receiver(int receiver) {
  native_receiver = receiver;
}

static ZxValue invoke_native(ZxRuntime *r, ZxValue function, const ZxValue *args,
                             size_t count, int receiver, int first) {
  if (function.heap->function >= r->native_count) {
    zx_error("invalid native function");
  }
  int previous = native_receiver;
  native_receiver = receiver;
  const ZxNativeEntry *entry = &r->natives[function.heap->function];
  ZxNative target = first && entry->first ? entry->first : entry->function;
  /* Natives push no frame: the running frame is their caller. Mark it so
     position and stack walks treat the native as part of that level, not
     as a call of its own. */
  ZxFrame *caller = r->frame;
  if (caller) {
    caller->native++;
  }
  ZxValue result = target(r, function, args, count);
  if (caller) {
    caller->native--;
  }
  native_receiver = previous;
  return result;
}

ZxValue zx_native_call(ZxRuntime *r, ZxValue function, const ZxValue *args,
                       size_t count) {
  return invoke_native(r, function, args, count, 0, 0);
}

ZxValue zx_native_method_call(ZxRuntime *r, ZxValue function, const ZxValue *args,
                              size_t count) {
  return invoke_native(r, function, args, count, 1, 0);
}

ZxValue zx_native_first(ZxRuntime *r, ZxValue function, const ZxValue *args,
                        size_t count, int receiver) {
  return invoke_native(r, function, args, count, receiver, 1);
}

ZxValue zx_userdata(ZxRuntime *r, const ZxClass *class_info, void *data,
                    ZxValue methods) {
  if (!class_info) {
    zx_error("userdata requires a class");
  }
  /* Methods, the optional prototype override and ordinary own properties
   * belong to this object. All three slots are traced by the collector. */
  ZxValue value = zx_heap_value(r, ZX_USERDATA, 3);
  value.heap->items[1] = zx_void();
  value.heap->items[2] = zx_void();
  value.heap->data = data;
  value.heap->userdata_class = class_info;
  value.heap->builtin = methods.type == ZX_FUNCTION ? ZX_USERDATA_ACCESSOR : 0;
  value.heap->items[0] = methods;
  return value;
}

void *zx_userdata_data(ZxValue value, const ZxClass *class_info) {
  if (value.type != ZX_USERDATA || value.heap->userdata_class != class_info) {
    return NULL;
  }
  return value.heap->data;
}

static ZxValue bound_method(ZxRuntime *r, ZxValue self, const ZxValue *args,
                            size_t count) {
  ZxValue receiver = self.heap->items[0], method = self.heap->items[1];
  ZxValue *all = malloc((count + 1) * sizeof *all);
  if (!all) {
    zx_error("out of memory");
  }
  all[0] = receiver;
  if (count) {
    memcpy(all + 1, args, count * sizeof *args);
  }
  ZxValue result = zx_call(r, method, all, count + 1);
  free(all);
  return result;
}

/* Property reads on userdata from TypeScript return methods bound to the
   receiver, so `image.getWidth()` passes the image as the first argument. */
ZxValue zx_userdata_get(ZxRuntime *r, ZxValue userdata, ZxValue key) {
  ZxValue methods = userdata.heap->items[0];
  if (userdata.heap->builtin == ZX_USERDATA_ACCESSOR) {
    ZxValue args[] = {userdata, key};
    return zx_call(r, methods, args, 2);
  }
  if (methods.type != ZX_OBJECT) {
    return zx_void();
  }
  ZxValue method = zx_get(r, methods, key);
  if (method.type != ZX_FUNCTION) {
    return method;
  }
  ZxValue captures[] = {userdata, method};
  return zx_native_closure(r, bound_method, captures, 2);
}

void zx_natives_mark(ZxRuntime *r, void (*mark)(ZxValue)) {
  for (size_t i = 0; i < r->native_count; i++) {
    mark(r->natives[i].value);
  }
}

void zx_natives_dispose(ZxRuntime *r) {
  free(r->natives);
  r->natives = NULL;
  r->native_count = r->native_capacity = 0;
  while (r->guest_grants) {
    struct ZxGuestGrant *next = r->guest_grants->next;
    free(r->guest_grants);
    r->guest_grants = next;
  }
}

const char *zx_type_name(ZxValue value) {
  switch (value.type) {
  case ZX_VOID:
  case ZX_NULL:
    return "nil";
  case ZX_NUMBER:
    return "number";
  case ZX_BOOLEAN:
    return "boolean";
  case ZX_STRING:
    return "string";
  case ZX_ARRAY:
  case ZX_OBJECT:
    return "table";
  case ZX_FUNCTION:
    return "function";
  case ZX_USERDATA:
    return value.heap->userdata_class->name;
  case ZX_TABLE:
    return "table";
  default:
    return "value";
  }
}

static ZxValue argument(const ZxValue *args, size_t count, size_t index) {
  return index < count ? args[index] : zx_void();
}

static _Noreturn void bad_argument(size_t index, const char *function,
                                   const char *expected, ZxValue got) {
  zx_error("bad argument #%zu to '%s' (%s expected, got %s)", index + 1, function,
           expected, zx_type_name(got));
}

double zx_check_number(const ZxValue *args, size_t count, size_t index,
                       const char *function) {
  ZxValue value = argument(args, count, index);
  if (value.type != ZX_NUMBER) {
    bad_argument(index, function, "number", value);
  }
  return value.number;
}

double zx_optional_number(const ZxValue *args, size_t count, size_t index,
                          double fallback, const char *function) {
  ZxValue value = argument(args, count, index);
  if (value.type == ZX_VOID || value.type == ZX_NULL) {
    return fallback;
  }
  return zx_check_number(args, count, index, function);
}

char *zx_check_string(ZxRuntime *r, const ZxValue *args, size_t count, size_t index,
                      size_t *length, const char *function) {
  ZxValue value = argument(args, count, index);
  if (value.type != ZX_STRING) {
    bad_argument(index, function, "string", value);
  }
  size_t size;
  char *text = zx_to_utf8_bytes(r, value, &size);
  if (length) {
    *length = size;
  }
  return text;
}

void *zx_check_userdata(const ZxValue *args, size_t count, size_t index,
                        const ZxClass *class_info, const char *function) {
  ZxValue value = argument(args, count, index);
  void *data = zx_userdata_data(value, class_info);
  if (!data) {
    bad_argument(index, function, class_info->name, value);
  }
  return data;
}
