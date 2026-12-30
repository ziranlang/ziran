/* WebAssembly.Module, WebAssembly.Instance and the functions of WebAssembly. */

/* What the classes of one window share: the errors, the document, and the prototypes of
 * the memories, globals and tables. The first ones are in the order of the errors. */
enum {
  WASM_SHARED_DOCUMENT = WASM_RUNTIME_ERROR + 1,
  WASM_SHARED_PROTOTYPES,
  WASM_SHARED_SLOTS = WASM_SHARED_PROTOTYPES + 3
};

static int wasm_is_function(ZxRuntime *r, ZxValue value) {
  uint32_t index;
  return wasm_exported(r, value, &index) != NULL;
}

/* The functions on strings that a module can ask for by the option `builtins`: the
 * types that they take and give, with e for externref and E for one that is not null.
 */
static const struct {
  const char *name, *types;
} wasm_strings[] = {
    {"cast", "e:E"},          {"test", "e:i"},        {"fromCharCode", "i:E"},
    {"fromCodePoint", "i:E"}, {"charCodeAt", "ei:i"}, {"codePointAt", "ei:i"},
    {"length", "e:i"},        {"concat", "ee:E"},     {"substring", "eii:E"},
    {"equals", "ee:i"},       {"compare", "ee:i"}};

static int wasm_named(const char *name, size_t length, const char *wanted) {
  return length == strlen(wanted) && !memcmp(name, wanted, length);
}

static ZxValue wasm_name_value(ZxRuntime *r, const char *name, size_t length) {
  return zx_utf8_bytes(r, name, length);
}

/* The types of a function on strings, or NULL. */
static const char *wasm_string_function(const ZxValue *module, const WasmName *item) {
  if (!zx_truth(module[WASM_JS_TAG]) || item->kind != WASM_FUNCTIONS ||
      !wasm_named(item->module, item->module_length, "wasm:js-string")) {
    return NULL;
  }
  for (size_t i = 0; i < sizeof wasm_strings / sizeof *wasm_strings; i++) {
    if (wasm_named(item->name, item->name_length, wasm_strings[i].name)) {
      return wasm_strings[i].types;
    }
  }
  return NULL;
}

/* Whether the import is a string of its own name. */
static int wasm_string_constant(ZxRuntime *r, const ZxValue *module,
                                const WasmName *item) {
  return module[WASM_LIMIT].type == ZX_STRING &&
         zx_same_value(module[WASM_LIMIT],
                       wasm_name_value(r, item->module, item->module_length));
}

static int wasm_string_types(const WasmType *type, const char *wanted) {
  size_t i = 0;
  for (; *wanted; wanted++) {
    if (*wanted == ':') {
      if (i != type->parameters) {
        return 0;
      }
      continue;
    }
    int expected = *wanted == 'i' ? WT_I32 : *wanted == 'e' ? WT_EXTERN : WT_EXTERN_SET;
    if (i >= type->parameters + type->results || type->types[i] != expected) {
      return 0;
    }
    i++;
  }
  return i == type->parameters + type->results;
}

static void wasm_options(ZxRuntime *r, ZxValue *slots, ZxValue options) {
  slots[WASM_JS_TAG] = zx_boolean(0);
  if (!webidl_object(options)) {
    return;
  }
  ZxValue constants = field(r, options, "importedStringConstants"),
          builtins = field(r, options, "builtins");
  if (constants.type != ZX_VOID && constants.type != ZX_NULL) {
    slots[WASM_LIMIT] = zx_text(r, constants);
  }
  if (webidl_object(builtins)) {
    double count = webidl_number(r, field(r, builtins, "length")).number;
    for (double i = 0; i < count; i++) {
      if (zx_same_value(zx_get(r, builtins, zx_number(i)), zx_utf8(r, "js-string"))) {
        slots[WASM_JS_TAG] = zx_boolean(1);
      }
    }
  }
}

/* Reads the module in BYTES into SLOTS. Returns 0 with the reason if it is not one. */
static int wasm_compile(ZxRuntime *r, ZxValue *slots, ZxValue bytes, ZxValue options,
                        char message[160]) {
  size_t size;
  ZxValue copy = crypto_source(r, bytes);
  ZxRoots roots = {r->roots, &copy, 1};
  r->roots = &roots;
  wasm_options(r, slots, options);
  const uint8_t *data = bytes_of(copy, &size);
  WasmModule *m = wasm_load(data, size, message);
  r->roots = roots.parent;
  if (!m) {
    return 0;
  }
  slots[WASM_DATA] = zx_userdata(r, &wasm_module_class, m, zx_void());
  for (uint32_t i = 0; i < m->import_count; i++) {
    const WasmName *item = &m->imports[i];
    const char *types = wasm_string_function(slots, item);
    if (types && !wasm_string_types(&m->types[m->functions[item->index]], types)) {
      snprintf(message, 160, "the imported builtin %.60s has other types", item->name);
      return 0;
    }
    if (wasm_string_constant(r, slots, item) &&
        (item->kind != WASM_GLOBALS || m->globals[item->index].changes ||
         !wasm_fits(WT_EXTERN_SET, m->globals[item->index].type) ||
         m->globals[item->index].type == WT_FUNC)) {
      snprintf(message, 160, "the string constant %.60s is not an immutable externref",
               item->name);
      return 0;
    }
  }
  return 1;
}

static void wasm_new_module(ZxRuntime *r, ZxValue *slots, ZxValue shared,
                            const ZxValue *args, size_t count) {
  char message[160], whole[200];
  slots[WASM_TYPE] = shared;
  if (!wasm_compile(r, slots, args[0], count > 1 ? args[1] : zx_void(), message)) {
    snprintf(whole, sizeof whole, "WebAssembly.Module(): %s", message);
    wasm_fail(r, shared, WASM_COMPILE_ERROR, whole);
  }
}

static ZxValue wasm_validate(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                             size_t count) {
  (void)fn;
  ZxValue slots[WASM_SLOTS] = {0};
  ZxRoots roots = {r->roots, slots, WASM_SLOTS};
  r->roots = &roots;
  char message[160];
  int right = wasm_compile(r, slots, count ? args[0] : zx_void(),
                           count > 1 ? args[1] : zx_void(), message);
  r->roots = roots.parent;
  return zx_boolean(right);
}

/* The value of a constant expression of TYPE. */
static ZxValue wasm_evaluate(ZxRuntime *r, ZxValue instance, size_t *place, int type) {
  WasmInstance *in = zx_userdata_data(instance, &wasm_instance_class);
  const WasmModule *m = in->code;
  WasmReader w = {
      .module = (WasmModule *)m, .at = m->bytes + *place, .end = m->bytes + m->size};
  uint64_t stack[64] = {0};
  size_t height = 0;
  ZxValue reference = zx_null();
  for (uint8_t op; (op = wasm_byte(&w)) != 0x0b;) {
    if (op == 0x41 || op == 0x42) {
      uint64_t value = wasm_leb(&w, op == 0x41 ? 32 : 64, 1);
      stack[height++] = op == 0x41 ? (uint32_t)value : value;
    } else if (op == 0x43 || op == 0x44) {
      memcpy(&stack[height++], w.at, op == 0x43 ? 4 : 8);
      w.at += op == 0x43 ? 4 : 8;
    } else if (op == 0xfd) {
      wasm_u32(&w);
      w.at += 16;
      height++;
    } else if (op == 0x23) {
      uint32_t index = wasm_u32(&w);
      ZxValue value = in->globals.heap->items[index].heap->items[WASM_DATA];
      if (wasm_reference(m->globals[index].type)) {
        reference = value;
        height++;
      } else {
        stack[height++] = wasm_word(r, in, NULL, m->globals[index].type, value);
      }
    } else if (op == 0xd0) {
      wasm_byte(&w);
      reference = zx_null();
      height++;
    } else if (op == 0xd2) {
      reference = wasm_function(r, instance, wasm_u32(&w));
      height++;
    } else {
      uint64_t b = stack[--height], a = stack[height - 1];
      stack[height - 1] = wasm_number(r, in, op, a, b);
    }
  }
  *place = (size_t)(w.at - m->bytes);
  return wasm_reference(type) ? reference
         : type == WT_V128    ? zx_void()
                              : wasm_value_at(r, NULL, type, stack[0]);
}

static void wasm_fill_table(ZxRuntime *r, ZxValue instance, uint32_t segment,
                            uint32_t table, uint32_t to, uint32_t from,
                            uint32_t count) {
  WasmInstance *in = zx_userdata_data(instance, &wasm_instance_class);
  const WasmSegment *s = &in->code->elements[segment];
  ZxHeap *target = in->tables.heap->items[table].heap->items[WASM_DATA].heap;
  if ((uint64_t)to + count > target->length) {
    wasm_trap(r, in, "table index is out of bounds");
  }
  if ((uint64_t)from + count > (in->dropped_elements[segment] ? 0 : s->count)) {
    wasm_trap(r, in, "element segment out of bounds");
  }
  size_t place = s->from;
  WasmReader w = {.module = (WasmModule *)in->code,
                  .at = in->code->bytes + place,
                  .end = in->code->bytes + s->to};
  for (uint32_t i = 0; i < from + count; i++) {
    ZxValue value;
    if (s->expressions) {
      value = wasm_evaluate(r, instance, &place, s->type);
    } else {
      uint32_t index = wasm_u32(&w);
      value = i < from ? zx_null() : wasm_function(r, instance, index);
    }
    if (i >= from) {
      target->items[to + i - from] = value;
    }
  }
}

/* The hidden state of an object of KIND, or nothing for any other value. */
static ZxValue wasm_state_if(ZxRuntime *r, ZxValue value, int kind) {
  if (!webidl_object(value)) {
    return zx_void();
  }
  ZxValue keys[] = {value, host_state(r).heap->items[HOST_WASM_KEY]};
  ZxValue state = zx_call(r, zx_builtin(r, ZX_BUILTIN_STATE_GET), keys, 2);
  return state.type == ZX_ARRAY && state.heap->items[WASM_KIND].number == kind
             ? state
             : zx_void();
}

typedef struct {
  ZxRuntime *r;
  ZxValue shared;
  WasmInstance *in;
  uint32_t number; /* Of the import. */
  const WasmName *item;
} WasmLink;

static _Noreturn void wasm_unlinked(const WasmLink *link, int kind,
                                    const char *reason) {
  char message[400];
  snprintf(message, sizeof message,
           "WebAssembly.Instance(): Import #%u \"%.100s\" \"%.100s\": %s", link->number,
           link->item->module, link->item->name, reason);
  if (kind < 0) {
    dom_exception(link->r, "TypeError", message);
  }
  wasm_fail(link->r, link->shared, kind, message);
}

static ZxValue wasm_linked_limits(const WasmLink *link, ZxValue value, int kind,
                                  const WasmLimits *limits) {
  ZxRuntime *r = link->r;
  int table = kind == WASM_TABLE;
  ZxValue state = wasm_state_if(r, value, kind);
  if (state.type == ZX_VOID) {
    wasm_unlinked(link, WASM_LINK_ERROR,
                  table ? "table import requires a WebAssembly.Table"
                        : "memory import must be a WebAssembly.Memory object");
  }
  ZxValue *slots = state.heap->items;
  double size = table ? slots[WASM_DATA].heap->length : wasm_pages(r, slots),
         most = slots[WASM_LIMIT].number,
         top = table ? WASM_TABLE_LIMIT : UINT32_MAX / WASM_PAGE_BYTES;
  if (size < limits->least) {
    wasm_unlinked(link, WASM_LINK_ERROR, "the initial size is too small");
  }
  if (limits->limited && most > fmin(limits->most, top)) {
    wasm_unlinked(link, WASM_LINK_ERROR, "the maximum size is too large");
  }
  if (table ? slots[WASM_TYPE].number != wasm_js_type(limits->type)
            : !!zx_truth(slots[WASM_SHARED]) != limits->shared) {
    wasm_unlinked(link, WASM_LINK_ERROR, "the types differ");
  }
  if (zx_truth(slots[WASM_WIDE])) {
    wasm_unlinked(link, WASM_LINK_ERROR, "the address types differ");
  }
  return state;
}

static ZxValue wasm_global_state(ZxRuntime *r, const WasmGlobalType *type,
                                 ZxValue value) {
  ZxValue slots[WASM_SLOTS] = {0};
  slots[WASM_KIND] = zx_number(WASM_GLOBAL);
  slots[WASM_TYPE] = zx_number(wasm_js_type(type->type));
  slots[WASM_MUTABLE] = zx_boolean(type->changes);
  slots[WASM_DATA] = value;
  return zx_array(r, slots, WASM_SLOTS);
}

static ZxValue wasm_linked_global(const WasmLink *link, ZxValue value) {
  ZxRuntime *r = link->r;
  const WasmGlobalType *type = &link->in->code->globals[link->item->index];
  ZxValue state = wasm_state_if(r, value, WASM_GLOBAL);
  if (state.type != ZX_VOID) {
    if (state.heap->items[WASM_TYPE].number != wasm_js_type(type->type) ||
        !!zx_truth(state.heap->items[WASM_MUTABLE]) != type->changes) {
      wasm_unlinked(link, WASM_LINK_ERROR, "the types of the globals differ");
    }
    return state;
  }
  if (type->changes) {
    wasm_unlinked(link, WASM_LINK_ERROR,
                  "imported mutable global must be a WebAssembly.Global object");
  }
  int big = value.type == ZX_USERDATA && !webidl_object(value) && !zx_is_symbol(value),
      right = type->type == WT_I64          ? big
              : type->type == WT_EXTERN     ? 1
              : type->type == WT_EXTERN_SET ? value.type != ZX_NULL
              : type->type == WT_FUNC || type->type == WT_FUNC_SET
                  ? value.type == ZX_NULL || wasm_is_function(r, value)
              : type->type == WT_V128 ? 0
                                      : value.type == ZX_NUMBER;
  if (!right) {
    wasm_unlinked(link, WASM_LINK_ERROR,
                  "the value does not fit the type of the global");
  }
  return wasm_global_state(r, type, wasm_value(r, wasm_js_type(type->type), value, 0));
}

/* Gets what a module asks for from IMPORTS. OBJECTS keeps the objects by their kind. */
static void wasm_link(ZxRuntime *r, WasmInstance *in, const ZxValue *module,
                      ZxValue shared, ZxValue imports, ZxValue objects) {
  const WasmModule *m = in->code;
  if (m->import_count && !webidl_object(imports)) {
    dom_exception(
        r, "TypeError",
        "WebAssembly.Instance(): Imports argument must be present and must be "
        "an object");
  }
  for (uint32_t i = 0; i < m->import_count; i++) {
    const WasmName *item = &m->imports[i];
    WasmLink link = {r, shared, in, i, item};
    ZxValue name = wasm_name_value(r, item->name, item->name_length), value;
    if (wasm_string_constant(r, module, item)) {
      value = name;
    } else if (wasm_string_function(module, item)) {
      Node *doc = unwrap(shared.heap->items[WASM_SHARED_DOCUMENT]);
      value = zx_get(r, field(r, library_value(r, doc, "_wasm"), "strings"), name);
    } else {
      ZxValue space =
          zx_get(r, imports, wasm_name_value(r, item->module, item->module_length));
      if (!webidl_object(space)) {
        wasm_unlinked(&link, -1, "module is not an object or function");
      }
      value = zx_get(r, space, name);
    }
    ZxValue kept = zx_void();
    if (item->kind == WASM_FUNCTIONS) {
      if (value.type != ZX_FUNCTION) {
        wasm_unlinked(&link, WASM_LINK_ERROR, "function import requires a callable");
      }
      uint32_t index;
      const WasmInstance *owner = wasm_exported(r, value, &index);
      if (owner &&
          !wasm_same_type(wasm_type_of(owner, index), wasm_type_of(in, item->index))) {
        wasm_unlinked(&link, WASM_LINK_ERROR,
                      "imported function does not match the expected type");
      }
      in->targets.heap->items[item->index] = value;
      continue;
    }
    if (item->kind == WASM_TABLES) {
      kept = in->tables.heap->items[item->index] =
          wasm_linked_limits(&link, value, WASM_TABLE, &m->tables[item->index]);
    } else if (item->kind == WASM_MEMORIES) {
      kept = in->memory =
          wasm_linked_limits(&link, value, WASM_MEMORY, &m->memories[item->index]);
    } else {
      in->globals.heap->items[item->index] = wasm_linked_global(&link, value);
      kept = wasm_state_if(r, value, WASM_GLOBAL);
    }
    if (kept.type != ZX_VOID) {
      ZxValue pair[] = {kept, value};
      push(r, objects, zx_array(r, pair, 2));
    }
  }
}

static void wasm_allocate(ZxRuntime *r, WasmInstance *in, ZxValue instance) {
  const WasmModule *m = in->code;
  for (uint32_t i = m->imported[WASM_TABLES]; i < m->table_count; i++) {
    ZxValue slots[WASM_SLOTS] = {0};
    slots[WASM_KIND] = zx_number(WASM_TABLE);
    slots[WASM_TYPE] = zx_number(wasm_js_type(m->tables[i].type));
    slots[WASM_LIMIT] = zx_number(fmin(m->tables[i].most, WASM_TABLE_LIMIT));
    ZxValue state = in->tables.heap->items[i] = zx_array(r, slots, WASM_SLOTS);
    ZxValue entries = zx_array(r, NULL, m->tables[i].least);
    for (size_t k = 0; k < entries.heap->length; k++) {
      entries.heap->items[k] = zx_null();
    }
    state.heap->items[WASM_DATA] = entries;
  }
  if (m->memory_count && !m->imported[WASM_MEMORIES]) {
    const WasmLimits *limits = &m->memories[0];
    if (limits->least > UINT32_MAX / WASM_PAGE_BYTES) {
      dom_exception(r, "RangeError", "WebAssembly memory too large");
    }
    ZxValue slots[WASM_SLOTS] = {0};
    slots[WASM_KIND] = zx_number(WASM_MEMORY);
    slots[WASM_SHARED] = zx_boolean(limits->shared);
    slots[WASM_LIMIT] = zx_number(fmin(limits->most, UINT32_MAX / WASM_PAGE_BYTES));
    slots[WASM_SIZE] = zx_number(limits->least);
    in->memory = zx_array(r, slots, WASM_SLOTS);
    in->memory.heap->items[WASM_DATA] = zx_linear_buffer(
        r, zx_void(), (size_t)limits->least * WASM_PAGE_BYTES, limits->shared);
  }
  for (uint32_t i = m->imported[WASM_GLOBALS]; i < m->global_count; i++) {
    size_t place = m->global_values[i];
    ZxValue value = wasm_evaluate(r, instance, &place, m->globals[i].type);
    in->globals.heap->items[i] = wasm_global_state(r, &m->globals[i], value);
  }
}

/* The object for STATE, always the same one. */
static ZxValue wasm_object_for(ZxRuntime *r, ZxValue objects, ZxValue shared, int kind,
                               ZxValue state) {
  for (size_t i = 0; i < objects.heap->length; i++) {
    ZxValue *pair = objects.heap->items[i].heap->items;
    if (pair[0].heap == state.heap) {
      return pair[1];
    }
  }
  ZxValue pair[] = {
      state,
      wasm_wrap(r, kind, state, shared.heap->items[WASM_SHARED_PROTOTYPES + kind])};
  push(r, objects, zx_array(r, pair, 2));
  return pair[1];
}

static ZxValue wasm_exports_of(ZxRuntime *r, WasmInstance *in, ZxValue instance,
                               ZxValue shared, ZxValue objects) {
  const WasmModule *m = in->code;
  ZxValue exports = in->exports = own_fields(r);
  for (uint32_t i = 0; i < m->export_count; i++) {
    const WasmName *item = &m->exports[i];
    ZxValue value = item->kind == WASM_FUNCTIONS
                        ? wasm_function(r, instance, item->index)
                    : item->kind == WASM_TABLES
                        ? wasm_object_for(r, objects, shared, WASM_TABLE,
                                          in->tables.heap->items[item->index])
                    : item->kind == WASM_MEMORIES
                        ? wasm_object_for(r, objects, shared, WASM_MEMORY, in->memory)
                        : wasm_object_for(r, objects, shared, WASM_GLOBAL,
                                          in->globals.heap->items[item->index]);
    zx_set(r, exports, wasm_name_value(r, item->name, item->name_length), value);
  }
  zx_call(r, zx_builtin(r, ZX_BUILTIN_OBJECT_FREEZE), &exports, 1);
  return exports;
}

static ZxValue wasm_blank(ZxRuntime *r, size_t count) {
  ZxValue list = zx_array(r, NULL, count);
  for (size_t i = 0; i < count; i++) {
    list.heap->items[i] = zx_void();
  }
  return list;
}

static void wasm_new_instance(ZxRuntime *r, ZxValue *slots, ZxValue shared,
                              ZxValue module, ZxValue imports) {
  ZxValue of = wasm_state_if(r, module, WASM_MODULE);
  if (of.type == ZX_VOID) {
    dom_exception(r, "TypeError",
                  "WebAssembly.Instance(): Argument 0 must be a WebAssembly.Module");
  }
  if (imports.type != ZX_VOID && !webidl_object(imports)) {
    dom_exception(r, "TypeError",
                  "WebAssembly.Instance(): Argument 1 must be an object");
  }
  const WasmModule *m = zx_userdata_data(of.heap->items[WASM_DATA], &wasm_module_class);
  WasmInstance *in = calloc(1, sizeof *in);
  uint8_t *data = calloc(m->data_count + 1, 1),
          *elements = calloc(m->element_count + 1, 1);
  if (!in || !data || !elements) {
    free(in);
    free(data);
    free(elements);
    zx_error("out of memory");
  }
  in->dropped_data = data;
  in->dropped_elements = elements;
  in->code = m;
  in->module = of.heap->items[WASM_DATA];
  in->errors = shared;
  ZxValue instance = slots[WASM_DATA] =
              zx_userdata(r, &wasm_instance_class, in, zx_void()),
          objects = slots[WASM_TRACE] = zx_array(r, NULL, 0);
  in->functions = wasm_blank(r, m->function_count);
  in->targets = wasm_blank(r, m->imported[WASM_FUNCTIONS]);
  in->tables = wasm_blank(r, m->table_count);
  in->globals = wasm_blank(r, m->global_count);
  int64_t zero = 0;
  in->scratch = zx_numeric_array(r, ZX_TA_BIG_I64, &zero, 1);
  wasm_link(r, in, of.heap->items, shared, imports, objects);
  wasm_allocate(r, in, instance);
  slots[WASM_TYPE] = wasm_exports_of(r, in, instance, shared, objects);
  slots[WASM_TRACE] = zx_void();
  for (uint32_t i = 0; i < m->element_count; i++) {
    const WasmSegment *s = &m->elements[i];
    if (!s->place) {
      size_t place = s->at;
      double to = wasm_evaluate(r, instance, &place, WT_I32).number;
      wasm_fill_table(r, instance, i, s->table, (uint32_t)(int32_t)to, 0, s->count);
    }
    in->dropped_elements[i] = s->place != -1;
  }
  for (uint32_t i = 0; i < m->data_count; i++) {
    const WasmSegment *s = &m->data[i];
    if (s->place) {
      continue;
    }
    size_t place = s->at, size, length = s->to - s->from;
    uint32_t to = (uint32_t)(int32_t)wasm_evaluate(r, instance, &place, WT_I32).number;
    uint8_t *memory = wasm_memory_bytes(r, in->memory, &size);
    if ((uint64_t)to + length > size) {
      wasm_trap(r, in, "data segment is out of bounds");
    }
    if (length) {
      memcpy(memory + to, m->bytes + s->from, length);
    }
    in->dropped_data[i] = 1;
  }
  if (m->has_start) {
    zx_call(r, wasm_function(r, instance, m->start), NULL, 0);
  }
}

/* A call of an exported function by the program. */
static ZxValue wasm_invoke(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                           size_t count) {
  ZxValue instance = fn.heap->items[0];
  WasmInstance *in = zx_userdata_data(instance, &wasm_instance_class);
  uint32_t index = (uint32_t)fn.heap->items[1].number;
  const WasmType *type = wasm_type_of(in, index);
  for (uint32_t i = 0; i < type->parameters + type->results; i++) {
    if (type->types[i] == WT_V128) {
      dom_exception(r, "TypeError", "A program cannot pass a v128 value");
    }
  }
  WasmStack *s = calloc(1, sizeof *s);
  size_t room = type->parameters + type->results + 32;
  uint64_t *values = calloc(room, sizeof *values);
  if (!s || !values) {
    free(s);
    free(values);
    zx_error("out of memory");
  }
  s->values = values;
  s->room = room;
  s->instance = instance;
  ZxValue live[] = {zx_userdata(r, &wasm_stack_class, s, zx_void()), zx_void()};
  ZxRoots roots = {r->roots, live, 2};
  r->roots = &roots;
  s->references = zx_array(r, NULL, 0);
  for (uint32_t i = 0; i < type->parameters; i++) {
    live[1] =
        wasm_value(r, wasm_js_type(type->types[i]), i < count ? args[i] : zx_void(), 0);
    s->values[i] = wasm_word(r, in, s, type->types[i], live[1]);
  }
  uint64_t *sp = s->values + type->parameters;
  if (index < in->code->imported[WASM_FUNCTIONS]) {
    sp = wasm_call_out(r, s, in, index, sp);
  } else {
    sp = wasm_run(r, s, wasm_enter(r, s, instance, index, sp));
  }
  const uint8_t *results = type->types + type->parameters;
  ZxValue result = zx_void();
  if (type->results == 1) {
    result = wasm_value_at(r, s, results[0], sp[-1]);
  } else if (type->results) {
    result = live[1] = wasm_blank(r, type->results);
    for (uint32_t i = 0; i < type->results; i++) {
      result.heap->items[i] =
          wasm_value_at(r, s, results[i], sp[(ptrdiff_t)i - type->results]);
    }
  }
  r->roots = roots.parent;
  return result;
}

enum { WASM_MODULE_EXPORTS, WASM_MODULE_IMPORTS, WASM_MODULE_SECTIONS };

/* WebAssembly.Module.exports(), imports() and customSections(). */
static ZxValue wasm_module_static(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                  size_t count) {
  static const char *const kinds[] = {"function", "table", "memory", "global"};
  int op = (int)fn.heap->items[0].number;
  ZxValue state = count ? wasm_state_if(r, args[0], WASM_MODULE) : zx_void();
  if (state.type == ZX_VOID) {
    dom_exception(r, "TypeError", "Argument 0 must be a WebAssembly.Module");
  }
  if (op == WASM_MODULE_SECTIONS && (count < 2 || args[1].type == ZX_VOID)) {
    dom_exception(r, "TypeError", "Argument 1 is required");
  }
  const WasmModule *m =
      zx_userdata_data(state.heap->items[WASM_DATA], &wasm_module_class);
  ZxValue live[] = {zx_array(r, NULL, 0), zx_void(), zx_void()};
  ZxRoots roots = {r->roots, live, 3};
  r->roots = &roots;
  if (op == WASM_MODULE_SECTIONS) {
    live[1] = zx_text(r, args[1]);
  }
  uint32_t length = op == WASM_MODULE_EXPORTS   ? m->export_count
                    : op == WASM_MODULE_IMPORTS ? m->import_count
                                                : m->section_count;
  for (uint32_t i = 0; i < length; i++) {
    if (op == WASM_MODULE_SECTIONS) {
      const WasmSection *section = &m->sections[i];
      if (zx_same_value(live[1],
                        wasm_name_value(r, section->name, section->name_length))) {
        live[2] =
            crypto_bytes(r, m->bytes + section->from, section->to - section->from);
        push(r, live[0], field(r, live[2], "buffer"));
      }
      continue;
    }
    const WasmName *item = op == WASM_MODULE_EXPORTS ? &m->exports[i] : &m->imports[i];
    if (op == WASM_MODULE_IMPORTS &&
        (wasm_string_function(state.heap->items, item) ||
         wasm_string_constant(r, state.heap->items, item))) {
      continue;
    }
    ZxValue entry = live[2] = zx_object(r, NULL, NULL, 0);
    if (op == WASM_MODULE_IMPORTS) {
      put(r, entry, "module", wasm_name_value(r, item->module, item->module_length));
    }
    put(r, entry, "name", wasm_name_value(r, item->name, item->name_length));
    put(r, entry, "kind", zx_utf8(r, kinds[item->kind]));
    push(r, live[0], entry);
  }
  r->roots = roots.parent;
  return live[0];
}

/* The functions that answer later are in library/wasm.js. */
static ZxValue wasm_later(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t count) {
  Node *doc = unwrap(fn.heap->items[0]);
  ZxValue list = zx_array(r, &fn.heap->items[2], 2);
  ZxRoots roots = {r->roots, &list, 1};
  r->roots = &roots;
  for (size_t i = 0; i < count; i++) {
    push(r, list, args[i]);
  }
  ZxValue function = zx_get(r, library_value(r, doc, "_wasm"), fn.heap->items[1]);
  ZxValue result = zx_call(r, function, list.heap->items, list.heap->length);
  r->roots = roots.parent;
  return result;
}

static void wasm_method(ZxRuntime *r, ZxValue owner, const char *name, int length,
                        ZxValue function) {
  define_hidden(r, function, "name", zx_utf8(r, name), 0);
  define_with(r, function, zx_utf8(r, "length"),
              property_of(r, zx_number(length), 0, 0));
  define_with(r, owner, zx_utf8(r, name), property_of(r, function, 1, 1));
}

static void wasm_module_globals(ZxRuntime *r, Node *doc, ZxValue wasm) {
  static const char *const classes[] = {"CompileError", "LinkError", "RuntimeError"};
  static const char *const shared_classes[] = {"Memory", "Global", "Table"};
  ZxValue shared = wasm_blank(r, WASM_SHARED_SLOTS);
  ZxRoots roots = {r->roots, &shared, 1};
  r->roots = &roots;
  shared.heap->items[WASM_SHARED_DOCUMENT] = doc->self;
  for (int i = 0; i < 3; i++) {
    shared.heap->items[i] = field(r, wasm, classes[i]);
    shared.heap->items[WASM_SHARED_PROTOTYPES + i] =
        field(r, field(r, wasm, shared_classes[i]), "prototype");
  }
  ZxValue captures[] = {zx_number(WASM_MODULE), shared};
  wasm_interface(r, wasm, "Module", captures, 2);
  captures[0] = zx_number(WASM_INSTANCE);
  webidl_getter(r, wasm_interface(r, wasm, "Instance", captures, 2), "exports",
                wasm_member, WASM_EXPORTS);
  ZxValue module = field(r, wasm, "Module"), instance = field(r, wasm, "Instance");
  static const char *const statics[] = {"exports", "imports", "customSections"};
  for (int i = 0; i < 3; i++) {
    ZxValue op = zx_number(i);
    wasm_method(r, module, statics[i], i == WASM_MODULE_SECTIONS ? 2 : 1,
                zx_native_closure(r, wasm_module_static, &op, 1));
  }
  ZxValue nothing = zx_void();
  wasm_method(r, wasm, "validate", 1, zx_native_closure(r, wasm_validate, &nothing, 1));
  static const char *const later[] = {"compile", "instantiate", "compileStreaming",
                                      "instantiateStreaming"};
  for (int i = 0; i < 4; i++) {
    ZxValue parts[] = {doc->self, zx_utf8(r, later[i]), module, instance};
    wasm_method(r, wasm, later[i], 1, zx_native_closure(r, wasm_later, parts, 4));
  }
  r->roots = roots.parent;
}
