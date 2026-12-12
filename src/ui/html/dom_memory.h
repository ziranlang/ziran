/* WebAssembly memory sizes are page counts. Keep the current buffer private
 * so writes to the JS-facing object cannot replace the backing store. */
enum { MEMORY_BUFFER, MEMORY_PAGES, MEMORY_MAXIMUM, MEMORY_SHARED };

static unsigned memory_pages(ZxRuntime *r, ZxValue value) {
  if (value.type != ZX_NUMBER || !isfinite(value.number) || value.number < 0 ||
      value.number > 65536) {
    dom_exception(r, "TypeError", "invalid WebAssembly memory page count");
  }
  return (unsigned)value.number;
}

static ZxValue grow_memory(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                           size_t count) {
  ZxValue *state = fn.heap->items[0].heap->items;
  unsigned delta = memory_pages(r, count ? args[0] : zx_void());
  ZxValue old = state[MEMORY_PAGES];
  unsigned pages = (unsigned)old.number + delta;
  if (pages > state[MEMORY_MAXIMUM].number || pages > UINT32_MAX / 65536u) {
    dom_exception(r, "RangeError", "WebAssembly memory maximum exceeded");
  }
  state[MEMORY_BUFFER] = zx_linear_buffer(
      r, state[MEMORY_BUFFER], (size_t)pages * 65536, zx_truth(state[MEMORY_SHARED]));
  state[MEMORY_PAGES] = zx_number(pages);
  return old;
}

static ZxValue memory_access(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                             size_t count) {
  if (count != 2) {
    dom_exception(r, "TypeError", "read-only WebAssembly memory property");
  }
  char name[64];
  member_name(args[1], name);
  if (!strcmp(name, "buffer")) {
    return fn.heap->items[0].heap->items[MEMORY_BUFFER];
  }
  if (!strcmp(name, "grow")) {
    return fn.heap->items[1];
  }
  return zx_void();
}

static ZxValue new_memory(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t count) {
  (void)fn;
  static const ZxClass cls = {"WebAssembly.Memory", NULL, NULL};
  if (!count || args[0].type != ZX_OBJECT) {
    dom_exception(r, "TypeError", "missing WebAssembly memory descriptor");
  }
  unsigned initial = memory_pages(r, field(r, args[0], "initial"));
  ZxValue limit = field(r, args[0], "maximum");
  int shared = zx_truth(field(r, args[0], "shared"));
  unsigned maximum = !shared && limit.type == ZX_VOID ? 65536 : memory_pages(r, limit);
  if (maximum < initial || initial > UINT32_MAX / 65536u) {
    dom_exception(r, "RangeError", "invalid WebAssembly memory size");
  }
  ZxValue state[] = {zx_linear_buffer(r, zx_void(), (size_t)initial * 65536, shared),
                     zx_number(initial), zx_number(maximum), zx_boolean(shared)};
  ZxValue memory = zx_array(r, state, 4);
  ZxValue data[] = {memory, zx_native_closure(r, grow_memory, &memory, 1)};
  return zx_userdata(r, &cls, NULL, zx_native_closure(r, memory_access, data, 2));
}

static void memory_globals(ZxRuntime *r, ZxValue fields) {
  ZxValue wasm = zx_object(r, NULL, NULL, 0);
  put(r, wasm, "Memory", zx_native_closure(r, new_memory, NULL, 0));
  put(r, fields, "WebAssembly", wasm);
}
