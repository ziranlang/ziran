/* WebGPU's value types and flag namespaces require no adapter or device. */
enum { GPU_VALIDATION, GPU_INTERNAL, GPU_OUT_OF_MEMORY, GPU_PIPELINE, GPU_UNCAPTURED };

static const char *const gpu_error_names[] = {"GPUValidationError", "GPUInternalError",
                                              "GPUOutOfMemoryError", "GPUPipelineError",
                                              "GPUUncapturedErrorEvent"};

static ZxValue gpu_error_message(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                 size_t count) {
  (void)fn;
  (void)count;
  ZxValue keys[] = {args[1].heap->items[0], args[0]};
  ZxValue message = zx_call(r, zx_builtin(r, ZX_BUILTIN_STATE_GET), keys, 2);
  if (message.type != ZX_STRING) {
    dom_exception(r, "TypeError", "Expected a GPUError");
  }
  return message;
}

static ZxValue gpu_event_error(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                               size_t count) {
  (void)fn;
  (void)count;
  ZxValue state = event_state(r, args[1].heap->items[0]);
  if (state.type != ZX_ARRAY || state.heap->length < 2 ||
      !zx_same_value(state.heap->items[state.heap->length - 2], args[0])) {
    dom_exception(r, "TypeError", "Expected a GPUUncapturedErrorEvent");
  }
  return state.heap->items[state.heap->length - 1];
}

static ZxValue gpu_error_constructor(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                     size_t count) {
  int kind = (int)fn.heap->items[0].number;
  ZxValue key = fn.heap->items[1];
  if (!count || (kind >= GPU_PIPELINE && count < 2)) {
    dom_exception(r, "TypeError", "Missing WebGPU constructor argument");
  }
  ZxValue data[EXCEPTION_SLOTS + 1] = {0};
  ZxRoots roots = {r->roots, data, EXCEPTION_SLOTS + 1};
  r->roots = &roots;
  data[0] = exception_text(r, args[0]);
  data[1] = zx_utf8(r, gpu_error_names[kind]);
  ZxValue proto = field(r, fn, "prototype"), result;
  if (kind < GPU_PIPELINE) {
    ZxValue init[] = {zx_void(), key, data[1], data[0], proto};
    result = zx_call(r, zx_builtin(r, ZX_BUILTIN_STATE_SET), init, 5);
  } else if (!webidl_object(args[1])) {
    dom_exception(r, "TypeError", "Expected a WebGPU initialization dictionary");
  } else if (kind == GPU_PIPELINE) {
    data[2] = zx_number(0);
    data[EXCEPTION_SLOTS] = exception_text(r, field(r, args[1], "reason"));
    if (!zx_same_value(data[EXCEPTION_SLOTS], zx_utf8(r, "validation")) &&
        !zx_same_value(data[EXCEPTION_SLOTS], zx_utf8(r, "internal"))) {
      dom_exception(r, "TypeError", "Invalid GPUPipelineError reason");
    }
    result =
        exception_instance(r, fn, gpu_error_names[kind], data, EXCEPTION_SLOTS + 1);
  } else {
    data[2] = make_event(r, event_class_named("Event"), data[0], args[1], 0);
    data[3] = field(r, args[1], "error");
    ZxValue keys[] = {data[3], key};
    if (zx_call(r, zx_builtin(r, ZX_BUILTIN_STATE_GET), keys, 2).type != ZX_STRING) {
      dom_exception(r, "TypeError", "Expected a GPUError");
    }
    result = data[2];
    link_parent(r, result, proto);
    /* Keep the Event slots intact for dispatch and inherited accessors. */
    ZxValue state = event_state(r, result);
    push(r, state, key);
    push(r, state, data[3]);
  }
  r->roots = roots.parent;
  return result;
}

static void gpu_flag_namespaces(ZxRuntime *r, ZxValue window) {
  static const struct {
    const char *name, *bits[11];
  } groups[] = {{"GPUBufferUsage",
                 {"MAP_READ", "MAP_WRITE", "COPY_SRC", "COPY_DST", "INDEX", "VERTEX",
                  "UNIFORM", "STORAGE", "INDIRECT", "QUERY_RESOLVE"}},
                {"GPUTextureUsage",
                 {"COPY_SRC", "COPY_DST", "TEXTURE_BINDING", "STORAGE_BINDING",
                  "RENDER_ATTACHMENT"}},
                {"GPUShaderStage", {"VERTEX", "FRAGMENT", "COMPUTE"}},
                {"GPUMapMode", {"READ", "WRITE"}},
                {"GPUColorWrite", {"RED", "GREEN", "BLUE", "ALPHA", "ALL"}}};

  for (size_t i = 0; i < sizeof groups / sizeof *groups; i++) {
    ZxValue object = zx_object(r, NULL, NULL, 0);
    put(r, window, groups[i].name, object);
    define_with(r, object, well_known(r, "toStringTag"),
                property_of(r, zx_utf8(r, groups[i].name), 0, 0));
    for (int bit = 0; groups[i].bits[bit]; bit++) {
      const char *name = groups[i].bits[bit];
      int value = !strcmp(name, "ALL") ? 15 : 1 << bit;
      ZxValue desc = property_of(r, zx_number(value), 0, 1);
      put(r, desc, "configurable", zx_boolean(0));
      define_with(r, object, zx_utf8(r, name), desc);
    }
  }
}

static void gpu_errors_install(ZxRuntime *r, ZxValue window) {
  ZxValue base = webidl_interface(r, window, "GPUError");
  /* A GPUError stores its string directly. GPU resources use object records. */
  ZxValue key = host_state(r).heap->items[HOST_GPU_KEY];
  webidl_accessor(r, base, "message", gpu_error_message, key);
  for (int kind = GPU_VALIDATION; kind <= GPU_UNCAPTURED; kind++) {
    ZxValue parent =
        kind == GPU_PIPELINE ? exception_class(r)
        : kind == GPU_UNCAPTURED
            ? field(r, event_prototype(r, event_class_named("Event")), "constructor")
            : field(r, window, "GPUError");
    ZxValue captures[] = {zx_number(kind), key};
    ZxValue ctor = zx_native_closure(r, gpu_error_constructor, captures, 2);
    put(r, window, gpu_error_names[kind], ctor);
    give_prototype(r, ctor, zx_utf8(r, gpu_error_names[kind]));
    define_hidden(r, ctor, "length", zx_number(kind >= GPU_PIPELINE ? 2 : 1), 0);
    ZxValue pair[] = {ctor, parent};
    zx_call(r, zx_builtin(r, ZX_BUILTIN_PARENT_SET), pair, 2);
    ZxValue proto = field(r, ctor, "prototype");
    link_parent(r, proto, field(r, parent, "prototype"));
    if (kind == GPU_PIPELINE) {
      webidl_getter(r, proto, "reason", exception_member, EXCEPTION_SLOTS);
    } else if (kind == GPU_UNCAPTURED) {
      webidl_accessor(r, proto, "error", gpu_event_error, key);
    }
  }
  gpu_flag_namespaces(r, window);
}
