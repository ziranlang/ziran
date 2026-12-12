#include "heap.h"
#include "launch.h"

static ZxModule *root_module(ZxRuntime *r) {
  return &r->program.modules[r->program.root];
}

ZxValue zx_launch_exports(ZxRuntime *r) {
  const ZxModule *module = root_module(r);
  ZxValue names = zx_heap_value(r, ZX_ARRAY, module->export_count);
  for (uint32_t i = 0; i < module->export_count; i++) {
    names.heap->items[i] = r->program.strings[module->exports[i].name];
  }
  return names;
}

void zx_launch_call(ZxRuntime *r, ZxValue name, ZxValue arguments) {
  if (name.type != ZX_STRING || arguments.type != ZX_ARRAY) {
    zx_error("expected an export name and a JSON array of arguments");
  }
  ZxValue inputs[] = {name, arguments};
  ZxRoots roots = {r->roots, inputs, 2};
  r->roots = &roots;
  zx_initialize(r);
  const ZxModule *module = root_module(r);
  for (uint32_t i = 0; i < module->export_count; i++) {
    const ZxExport *item = &module->exports[i];
    if (!zx_lua_raw_equal(r->program.strings[item->name], name)) {
      continue;
    }
    ZxValue value = *zx_global(r, r->program.root, item->slot);
    if (value.type == ZX_FUNCTION) {
      value = zx_call(r, value, arguments.heap->items, arguments.heap->length);
    } else if (arguments.heap->length) {
      zx_error("this export is not a function");
    }
    r->root = value;
    r->roots = roots.parent;
    return;
  }
  zx_error("unknown root module export");
}

ZxValue zx_launch_result(ZxRuntime *r) {
  if (zx_promise_rejected(r->root)) {
    zx_throw(r, zx_promise_value(r->root));
  }
  return zx_promise_settled(r->root) ? zx_promise_value(r->root) : r->root;
}
