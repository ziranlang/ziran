/* WebGPU on the standalone CPU host. The Web IDL layer owns the realm and
 * receiver checks. Device resources belong to traced private records, never
 * to properties supplied by the caller. No graphics driver is required. */
static ZxValue gpu_type(ZxRuntime *, ZxValue, const char *);

static ZxValue gpu_state(ZxRuntime *r, ZxValue value, const char *type) {
  if (value.type != ZX_OBJECT) {
    return zx_void();
  }
  if (!strcmp(type, "GPUDevice")) {
    value = hidden_state(r, value);
  }
  if (value.type != ZX_OBJECT) {
    return zx_void();
  }
  ZxValue args[] = {value, host_state(r).heap->items[HOST_GPU_KEY]};
  ZxValue state = zx_call(r, zx_builtin(r, ZX_BUILTIN_STATE_GET), args, 2);
  return state.type == ZX_OBJECT &&
                 zx_same_value(field(r, state, "gpuType"), zx_utf8(r, type))
             ? state
             : zx_void();
}

static ZxValue gpu_new(ZxRuntime *r, ZxValue scope, const char *type, ZxValue state) {
  ZxRoots roots = {r->roots, &state, 1};
  r->roots = &roots;
  put(r, state, "gpuType", zx_utf8(r, type));
  put(r, state, "scope", scope);
  ZxValue proto = field(r, gpu_type(r, scope, type), "prototype");
  ZxValue obj = !strcmp(type, "GPUDevice")
                    ? webidl_target(r, HOST_GPU_KEY, type, state, proto)
                    : webidl_instance(r, HOST_GPU_KEY, type, state, proto);
  r->roots = roots.parent;
  return obj;
}

static ZxValue gpu_scope(ZxRuntime *r, ZxValue fields) {
  return field(r, webidl_state(r, field(r, fields, "navigator"), HOST_NAVIGATOR_KEY),
               "gpuScope");
}

static ZxValue gpu_canvas(ZxRuntime *r, Canvas *c) {
  if (c->mode) {
    return c->context;
  }
  Node *doc = zx_userdata_data(c->document, &node_class);
  if (!doc || doc->window.type != ZX_USERDATA) {
    return zx_null();
  }
  ZxValue scope = gpu_scope(r, doc->window.heap->items[0].heap->items[1]);
  ZxValue state = own_fields(r);
  put(r, state, "canvas", c->owner);
  put(r, state, "configuration", zx_null());
  c->context = gpu_new(r, scope, "GPUCanvasContext", state);
  c->mode = CANVAS_WEBGPU;
  return c->context;
}

static ZxValue gpu_capabilities(ZxRuntime *r, ZxValue scope, const char *type,
                                int timestamp) {
  ZxValue s = own_fields(r);
  put(r, s, "size", zx_number(timestamp));
  return gpu_new(r, scope, type, s);
}

static ZxValue gpu_navigator(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                             size_t count) {
  (void)fn;
  (void)count;
  ZxValue state = webidl_state(r, args[1].heap->items[0], HOST_NAVIGATOR_KEY);
  ZxValue value = field(r, state, "gpu");
  if (value.type == ZX_VOID) {
    ZxValue scope = field(r, state, "gpuScope"), s = own_fields(r);
    value = gpu_new(r, scope, "GPU", s);
    put(r, state, "gpu", value);
    put(r, s, "wgslLanguageFeatures",
        gpu_capabilities(r, scope, "WGSLLanguageFeatures", 0));
  }
  return value;
}

/* Resource and binding ceilings for the software implementation. Do not
 * advertise optional shader features or a hardware vendor on this path. */
static const struct {
  const char *name;
  unsigned value;
} gpu_limits[] = {{"maxTextureDimension1D", 8192},
                  {"maxTextureDimension2D", 8192},
                  {"maxTextureDimension3D", 2048},
                  {"maxTextureArrayLayers", 256},
                  {"maxBindGroups", 4},
                  {"maxBindGroupsPlusVertexBuffers", 24},
                  {"maxBindingsPerBindGroup", 1000},
                  {"maxDynamicUniformBuffersPerPipelineLayout", 8},
                  {"maxDynamicStorageBuffersPerPipelineLayout", 4},
                  {"maxSampledTexturesPerShaderStage", 16},
                  {"maxSamplersPerShaderStage", 16},
                  {"maxStorageBuffersPerShaderStage", 8},
                  {"maxStorageTexturesPerShaderStage", 4},
                  {"maxUniformBuffersPerShaderStage", 12},
                  {"maxUniformBufferBindingSize", 65536},
                  {"maxStorageBufferBindingSize", 134217728},
                  {"minUniformBufferOffsetAlignment", 256},
                  {"minStorageBufferOffsetAlignment", 256},
                  {"maxVertexBuffers", 8},
                  {"maxBufferSize", 268435456},
                  {"maxVertexAttributes", 16},
                  {"maxVertexBufferArrayStride", 2048},
                  {"maxInterStageShaderVariables", 16},
                  {"maxColorAttachments", 8},
                  {"maxColorAttachmentBytesPerSample", 32},
                  {"maxComputeWorkgroupStorageSize", 16384},
                  {"maxComputeInvocationsPerWorkgroup", 256},
                  {"maxComputeWorkgroupSizeX", 256},
                  {"maxComputeWorkgroupSizeY", 256},
                  {"maxComputeWorkgroupSizeZ", 64},
                  {"maxComputeWorkgroupsPerDimension", 65535},
                  {NULL, 0}};

static ZxValue gpu_adapter(ZxRuntime *r, ZxValue scope, ZxValue options) {
  if (webidl_object(options)) {
    (void)field(r, options, "forceFallbackAdapter");
    ZxValue pref = field(r, options, "powerPreference");
    if (pref.type != ZX_VOID) {
      char name[64];
      member_name(zx_text(r, pref), name);
      if (strcmp(name, "low-power") && strcmp(name, "high-performance")) {
        dom_exception(r, "TypeError", "Invalid GPU power preference");
      }
    }
  } else if (options.type != ZX_VOID && options.type != ZX_NULL) {
    dom_exception(r, "TypeError", "Invalid adapter options");
  }
  ZxValue s = own_fields(r), info = own_fields(r), limits = own_fields(r);
  ZxValue live[] = {s, info, limits};
  ZxRoots roots = {r->roots, live, 3};
  r->roots = &roots;
  put(r, info, "vendor", zx_utf8(r, ""));
  put(r, info, "architecture", zx_utf8(r, ""));
  put(r, info, "device", zx_utf8(r, ""));
  put(r, info, "description", zx_utf8(r, "Ziran CPU"));
  put(r, info, "isFallbackAdapter", zx_boolean(1));
  put(r, info, "subgroupMinSize", zx_number(1));
  put(r, info, "subgroupMaxSize", zx_number(1));
  for (int i = 0; gpu_limits[i].name; i++) {
    put(r, limits, gpu_limits[i].name, zx_number(gpu_limits[i].value));
  }
  put(r, s, "info", gpu_new(r, scope, "GPUAdapterInfo", info));
  put(r, s, "limits", gpu_new(r, scope, "GPUSupportedLimits", limits));
  put(r, s, "features", gpu_capabilities(r, scope, "GPUSupportedFeatures", 1));
  ZxValue obj = gpu_new(r, scope, "GPUAdapter", s);
  r->roots = roots.parent;
  return obj;
}

static ZxValue gpu_device(ZxRuntime *r, ZxValue adapter, ZxValue d) {
  if (d.type == ZX_NULL || d.type == ZX_VOID) {
    d = own_fields(r);
  }
  if (!webidl_object(d)) {
    dom_exception(r, "TypeError", "Expected a device descriptor");
  }
  ZxValue label = field(r, d, "label"), queue = field(r, d, "defaultQueue");
  if (queue.type != ZX_VOID && queue.type != ZX_NULL && !webidl_object(queue)) {
    dom_exception(r, "TypeError", "Expected a queue descriptor");
  }
  ZxValue qlabel = webidl_object(queue) ? field(r, queue, "label") : zx_void();
  ZxValue features = field(r, d, "requiredFeatures"),
          limits = field(r, d, "requiredLimits");
  int timestamp = 0;
  if (features.type != ZX_VOID) {
    if (features.type != ZX_ARRAY) {
      dom_exception(r, "TypeError", "Expected feature sequence");
    }
    for (size_t i = 0; i < features.heap->length; i++) {
      if (!zx_same_value(zx_text(r, zx_get(r, features, zx_number(i))),
                         zx_utf8(r, "timestamp-query"))) {
        dom_exception(r, "TypeError", "Unsupported GPU feature");
      }
      timestamp = 1;
    }
  }
  if (limits.type != ZX_VOID) {
    if (limits.type != ZX_OBJECT) {
      dom_exception(r, "TypeError", "Expected GPU limits");
    }
    for (size_t i = 0; i < limits.heap->length; i++) {
      ZxValue key = limits.heap->keys[i], v = zx_get(r, limits, key);
      if (v.type == ZX_VOID) {
        continue;
      }
      char name[64];
      member_name(key, name);
      int j = 0;
      while (gpu_limits[j].name && strcmp(name, gpu_limits[j].name)) {
        j++;
      }
      double n = webidl_number(r, v).number;
      if (!isfinite(n) || n < 0) {
        dom_exception(r, "TypeError", "Invalid GPU limit");
      }
      if (!gpu_limits[j].name || (!strncmp(name, "min", 3) ? n < gpu_limits[j].value
                                                           : n > gpu_limits[j].value)) {
        dom_exception(r, "OperationError", "Unsupported GPU limit");
      }
    }
  }
  if (zx_truth(field(r, adapter, "used"))) {
    dom_exception(r, "OperationError", "Adapter already consumed");
  }
  ZxValue s = own_fields(r), scope = field(r, adapter, "scope"), q = own_fields(r);
  ZxValue live[] = {s, q};
  ZxRoots roots = {r->roots, live, 2};
  r->roots = &roots;
  put(r, s, "deviceState", s);
  put(r, q, "deviceState", s);
  put(r, s, "lost", zx_promise_new(r));
  put(r, s, "scopes", zx_array(r, NULL, 0));
  put(r, s, "label", label.type == ZX_VOID ? zx_utf8(r, "") : zx_text(r, label));
  put(r, q, "label", qlabel.type == ZX_VOID ? zx_utf8(r, "") : zx_text(r, qlabel));
  put(r, s, "limits", field(r, adapter, "limits"));
  put(r, s, "timestamp-query", zx_boolean(timestamp));
  put(r, s, "features", gpu_capabilities(r, scope, "GPUSupportedFeatures", timestamp));
  put(r, s, "adapterInfo", field(r, adapter, "info"));
  put(r, s, "queue", gpu_new(r, scope, "GPUQueue", q));
  put(r, s, "onuncapturederror", zx_null());
  ZxValue device = gpu_new(r, scope, "GPUDevice", s);
  put(r, s, "object", device);
  put(r, adapter, "used", zx_boolean(1));
  r->roots = roots.parent;
  return device;
}

static void gpu_validation(ZxRuntime *r, ZxValue device, const char *message) {
  ZxValue scopes = field(r, device, "scopes"), scope = field(r, device, "scope"),
          text = zx_utf8(r, message);
  ZxValue error =
      gpu_error_constructor(r, field(r, scope, "GPUValidationError"), &text, 1);
  for (size_t i = scopes.heap->length; i; i--) {
    ZxValue entry = scopes.heap->items[i - 1];
    if (zx_same_value(field(r, entry, "filter"), zx_utf8(r, "validation"))) {
      if (field(r, entry, "error").type == ZX_NULL) {
        put(r, entry, "error", error);
      }
      return;
    }
  }
  ZxValue object = field(r, device, "object"), init = own_fields(r);
  put(r, init, "error", error);
  ZxValue args[] = {zx_utf8(r, "uncapturederror"), init};
  ZxValue event =
      gpu_error_constructor(r, field(r, scope, "GPUUncapturedErrorEvent"), args, 2);
  ZxValue listener = field(r, device, "onuncapturederror");
  if (listener.type == ZX_FUNCTION) {
    zx_call_this(r, listener, object, &event, 1);
  }
  ZxValue dispatch = field(r, object, "dispatchEvent");
  if (dispatch.type == ZX_FUNCTION) {
    zx_call_this(r, dispatch, object, &event, 1);
  }
}

#include "dom_gpu_resources.h"
#include "dom_gpu_bindings.h"
#include "dom_gpu_commands.h"
#include "dom_gpu_external.h"
#include "dom_gpu_bundle.h"
#include "dom_gpu_shader.h"
#include "dom_gpu_dispatch.h"
#include "dom_gpu_pipeline.h"
#include "dom_gpu_draw.h"

static ZxValue gpu_canvas_call(ZxRuntime *r, ZxValue state, const char *method,
                               ZxValue d) {
  ZxValue config = field(r, state, "configuration"),
          current = field(r, state, "current"), canvas = field(r, state, "canvas");
  if (!strcmp(method, "getConfiguration")) {
    if (config.type == ZX_NULL) {
      return config;
    }
    ZxValue copy = zx_object(r, NULL, NULL, 0);
    for (size_t i = 0; i < config.heap->length; i++) {
      zx_set(r, copy, config.heap->keys[i], config.heap->items[i]);
    }
    // The device is shared, but each returned dictionary owns its nested values.
    ZxValue views = field(r, config, "viewFormats");
    put(r, copy, "viewFormats", zx_array(r, views.heap->items, views.heap->length));
    ZxValue tone = zx_object(r, NULL, NULL, 0);
    put(r, tone, "mode", field(r, field(r, config, "toneMapping"), "mode"));
    put(r, copy, "toneMapping", tone);
    return copy;
  }
  if (!strcmp(method, "getCurrentTexture")) {
    if (config.type == ZX_NULL) {
      dom_exception(r, "InvalidStateError", "Canvas is not configured");
    }
    ZxValue width = field(r, canvas, "width"), height = field(r, canvas, "height");
    if (current.type != ZX_VOID) {
      ZxValue t = gpu_state(r, current, "GPUTexture");
      if (zx_same_value(width, field(r, t, "width")) &&
          zx_same_value(height, field(r, t, "height"))) {
        return current;
      }
      gpu_resource_call(r, t, "destroy", NULL, 0);
    }
    ZxValue desc = own_fields(r), size[] = {width, height};
    put(r, desc, "size", zx_array(r, size, 2));
    put(r, desc, "format", field(r, config, "format"));
    put(r, desc, "usage", field(r, config, "usage"));
    put(r, desc, "viewFormats", field(r, config, "viewFormats"));
    current =
        gpu_resource_call(r, field(r, state, "deviceState"), "createTexture", &desc, 1);
    put(r, state, "current", current);
    return current;
  }
  if (!strcmp(method, "configure")) {
    if (!webidl_object(d)) {
      dom_exception(r, "TypeError", "Expected canvas configuration");
    }
    config = own_fields(r);
    gr_enum(r, d, config, "alphaMode", "opaque", "opaque premultiplied");
    gr_enum(r, d, config, "colorSpace", "srgb", "srgb display-p3");
    ZxValue device = field(r, d, "device"), s = gpu_state(r, device, "GPUDevice");
    if (s.type == ZX_VOID) {
      dom_exception(r, "TypeError", "Expected a GPUDevice");
    }
    put(r, config, "device", device);
    gr_enum(r, d, config, "format", "", "rgba8unorm bgra8unorm rgba16float");
    ZxValue tone = field(r, d, "toneMapping"), normalized = own_fields(r);
    if (tone.type == ZX_VOID || tone.type == ZX_NULL) {
      tone = own_fields(r);
    }
    if (!webidl_object(tone)) {
      dom_exception(r, "TypeError", "Expected tone mapping options");
    }
    gr_enum(r, tone, normalized, "mode", "standard", "standard extended");
    put(r, config, "toneMapping", normalized);
    gr_member(r, d, config, "usage", 16);
    ZxValue views = field(r, d, "viewFormats");
    if (views.type != ZX_VOID && views.type != ZX_ARRAY) {
      dom_exception(r, "TypeError", "Expected view formats");
    }
    put(r, config, "viewFormats",
        views.type == ZX_ARRAY ? zx_array(r, views.heap->items, views.heap->length)
                               : zx_array(r, NULL, 0));
    put(r, state, "deviceState", s);
  } else {
    config = zx_null();
    put(r, state, "deviceState", zx_void());
  }
  if (current.type != ZX_VOID) {
    gpu_resource_call(r, gpu_state(r, current, "GPUTexture"), "destroy", NULL, 0);
  }
  put(r, state, "configuration", config);
  put(r, state, "current", zx_void());
  return zx_void();
}

/* Child windows have distinct error prototypes. An illegal call must create
 * the error in the realm of the method, even for a foreign receiver. */
static ZxValue gpu_realm_error(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                               size_t n) {
  ZxValue error = zx_object(r, NULL, NULL, 0);
  link_parent(r, error, field(r, fn, "prototype"));
  if (n && args[0].type != ZX_VOID) {
    define_hidden(r, error, "message", zx_text(r, args[0]), 1);
  }
  return error;
}

static ZxValue gpu_member(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t count) {
  (void)fn;
  (void)count;
  ZxValue *op = args[0].heap->items, *call = args[1].heap->items;
  size_t n = args[1].heap->length - 1;
  char name[64], method[64];
  member_name(op[1], name);
  member_name(op[2], method);
  ZxValue state = gpu_state(r, call[0], name), a = n ? call[1] : zx_void();
  if (state.type == ZX_VOID) {
    ZxValue ctor = field(r, op[0], "TypeError"),
            message = zx_utf8(r, "Illegal invocation");
    zx_throw(r, zx_call(r, ctor, &message, 1));
  }
  if (op[3].number == 1) {
    return field(r, state, method);
  }
  if (op[3].number == 2) {
    put(r, state, method,
        !strcmp(method, "label") ? zx_text(r, a)
        : a.type == ZX_FUNCTION  ? a
                                 : zx_null());
    return zx_void();
  }
  ZxValue scope = field(r, state, "scope");
  if (!strcmp(method, "requestAdapter")) {
    return gpu_adapter(r, scope, a);
  }
  if (!strcmp(method, "getPreferredCanvasFormat")) {
    return zx_utf8(r, "rgba8unorm");
  }
  if (!strcmp(method, "requestDevice")) {
    return gpu_device(r, state, a);
  }
  if (!strcmp(name, "GPUCanvasContext")) {
    return gpu_canvas_call(r, state, method, a);
  }
  if (!strcmp(name, "GPUSupportedFeatures") || !strcmp(name, "WGSLLanguageFeatures")) {
    int enabled = zx_truth(field(r, state, "size"));
    ZxValue feature = zx_utf8(r, "timestamp-query");
    if (!strcmp(method, "has")) {
      if (!n) {
        dom_exception(r, "TypeError", "Expected feature name");
      }
      return zx_boolean(zx_same_value(zx_text(r, a), feature) && enabled);
    }
    if (!strcmp(method, "forEach")) {
      if (a.type != ZX_FUNCTION) {
        dom_exception(r, "TypeError", "Expected callback");
      }
      if (enabled) {
        ZxValue cb[] = {feature, feature, call[0]};
        zx_call_this(r, a, n > 1 ? call[2] : zx_void(), cb, 3);
      }
      return zx_void();
    }
    ZxValue pair[] = {feature, feature};
    ZxValue item = !strcmp(method, "entries") ? zx_array(r, pair, 2) : feature;
    return zx_list_iterator(r, zx_array(r, &item, enabled), 0, 1);
  }
  if (!strcmp(name, "GPUDevice")) {
    if (!strcmp(method, "destroy")) {
      if (!zx_truth(field(r, state, "destroyed"))) {
        put(r, state, "destroyed", zx_boolean(1));
        ZxValue loss = own_fields(r);
        put(r, loss, "message", zx_utf8(r, "Device destroyed"));
        put(r, loss, "reason", zx_utf8(r, "destroyed"));
        zx_promise_resolve(r, field(r, state, "lost"),
                           gpu_new(r, scope, "GPUDeviceLostInfo", loss));
      }
      return zx_void();
    }
    ZxValue scopes = field(r, state, "scopes");
    if (!strcmp(method, "pushErrorScope")) {
      char filter[64];
      a = zx_text(r, a);
      member_name(a, filter);
      if (strcmp(filter, "validation") && strcmp(filter, "out-of-memory") &&
          strcmp(filter, "internal")) {
        dom_exception(r, "TypeError", "Invalid error filter");
      }
      ZxValue entry = own_fields(r);
      put(r, entry, "filter", a);
      put(r, entry, "error", zx_null());
      push(r, scopes, entry);
      return zx_void();
    }
    if (!strcmp(method, "popErrorScope")) {
      if (!scopes.heap->length) {
        dom_exception(r, "OperationError", "No error scope");
      }
      ZxValue entry = scopes.heap->items[scopes.heap->length - 1];
      remove_index(scopes, scopes.heap->length - 1);
      return field(r, entry, "error");
    }
  }
  if (token_in("createBindGroupLayout createBindGroup createPipelineLayout", method)) {
    return gpu_binding_call(r, state, method, call + 1, n);
  }
  if (token_in("createShaderModule getCompilationInfo", method)) {
    return gpu_shader_call(r, state, method, call + 1, n);
  }
  if (token_in("createRenderPipeline createRenderPipelineAsync", method) ||
      !strcmp(name, "GPURenderPipeline")) {
    return gpu_pipeline_call(r, state, method, call + 1, n);
  }
  if (token_in("createComputePipeline createComputePipelineAsync", method) ||
      !strcmp(name, "GPUComputePipeline") ||
      (!strcmp(name, "GPUComputePassEncoder") &&
       token_in(
           "setPipeline setBindGroup dispatchWorkgroups dispatchWorkgroupsIndirect",
           method))) {
    return gpu_dispatch_call(r, state, method, call + 1, n);
  }
  if (!strcmp(method, "beginComputePass") || !strcmp(name, "GPUComputePassEncoder")) {
    return gpu_compute_pass(r, state, method, call + 1, n);
  }
  if (!strcmp(method, "importExternalTexture")) {
    return gpu_import_frame(r, state, a);
  }
  if (!strcmp(method, "copyExternalImageToTexture")) {
    return gpu_external_call(r, state, call + 1, n);
  }
  if (token_in("setPipeline draw drawIndexed drawIndirect drawIndexedIndirect",
               method)) {
    return gpu_draw_call(r, state, method, call + 1, n);
  }
  if (!strcmp(name, "GPURenderBundleEncoder") ||
      token_in(
          "createRenderBundleEncoder executeBundles setIndexBuffer setVertexBuffer",
          method)) {
    return gpu_bundle_call(r, state, method, call + 1, n);
  }
  if (!strcmp(method, "beginRenderPass") || !strcmp(name, "GPURenderPassEncoder")) {
    return gpu_render_call(r, state, method, call + 1, n);
  }
  if (!strcmp(name, "GPUQueue") || !strcmp(name, "GPUCommandEncoder") ||
      !strcmp(method, "createCommandEncoder")) {
    return gpu_command_call(r, state, method, call + 1, n);
  }
  return gpu_resource_call(r, state, method, call + 1, n);
}

static ZxValue gpu_promise(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                           size_t count) {
  (void)fn;
  ZxValue out;
  if (!zx_protected_call(r, zx_native_closure(r, gpu_member, NULL, 0), args, count,
                         &out)) {
    return zx_promise_reject(r, zx_promise_new(r), out);
  }
  /* Preserve device.lost identity and the cancellable mapping promise. */
  if (zx_is_promise(out)) {
    return out;
  }
  return zx_promise_resolve(r, zx_promise_new(r), out);
}

/* Only install operations with an implementation. A missing encoder or
 * pipeline operation must remain visible in the conformance results. */
static const struct {
  const char *name, *attributes, *methods;
} gpu_interfaces[] = {
    {"GPU", "wgslLanguageFeatures", "getPreferredCanvasFormat requestAdapter"},
    {"GPUAdapter", "features limits info", "requestDevice"},
    {"GPUAdapterInfo",
     "architecture description device isFallbackAdapter subgroupMaxSize "
     "subgroupMinSize vendor",
     ""},
    {"GPUDevice", "label features limits adapterInfo queue lost onuncapturederror",
     "createShaderModule createComputePipeline createComputePipelineAsync "
     "createRenderPipeline createRenderPipelineAsync importExternalTexture "
     "createRenderBundleEncoder createCommandEncoder "
     "createBindGroupLayout "
     "createBindGroup createPipelineLayout "
     "createBuffer createSampler createTexture createQuerySet destroy pushErrorScope "
     "popErrorScope"},
    {"GPUQueue", "label",
     "submit writeBuffer writeTexture copyExternalImageToTexture onSubmittedWorkDone"},
    {"GPUDeviceLostInfo", "reason message", ""},
    {"GPUCanvasContext", "canvas",
     "configure unconfigure getConfiguration getCurrentTexture"},
    {"GPUBuffer", "label size usage mapState", "mapAsync unmap getMappedRange destroy"},
    {"GPUTexture",
     "label width height depthOrArrayLayers mipLevelCount sampleCount dimension format "
     "usage",
     "createView destroy"},
    {"GPUTextureView", "label", ""},
    {"GPUSampler", "label", ""},
    {"GPUQuerySet", "label count type", "destroy"},
    {"GPUSupportedFeatures", "size", "has forEach entries keys values"},
    {"WGSLLanguageFeatures", "size", "has forEach entries keys values"},
    {"GPUSupportedLimits", "", ""},
    {"GPUBindGroup", "label", ""},
    {"GPUBindGroupLayout", "label", ""},
    {"GPUPipelineLayout", "label", ""},
    {"GPUCommandBuffer", "label", ""},
    {"GPUCommandEncoder", "label",
     "beginComputePass beginRenderPass finish clearBuffer copyBufferToBuffer "
     "copyBufferToTexture "
     "copyTextureToBuffer "
     "copyTextureToTexture resolveQuerySet insertDebugMarker pushDebugGroup "
     "popDebugGroup"},
    {"GPUCompilationInfo", "messages", ""},
    {"GPUCompilationMessage", "length lineNum linePos message offset type", ""},
    {"GPUComputePassEncoder", "label",
     "end pushDebugGroup popDebugGroup insertDebugMarker setPipeline setBindGroup "
     "dispatchWorkgroups dispatchWorkgroupsIndirect"},
    {"GPUComputePipeline", "label", "getBindGroupLayout"},
    {"GPUExternalTexture", "label", ""},
    {"GPURenderBundle", "label", ""},
    {"GPURenderBundleEncoder", "label",
     "setPipeline draw drawIndexed drawIndirect drawIndexedIndirect finish "
     "setIndexBuffer setVertexBuffer pushDebugGroup popDebugGroup "
     "insertDebugMarker"},
    {"GPURenderPassEncoder", "label",
     "setPipeline draw drawIndexed drawIndirect drawIndexedIndirect end executeBundles "
     "setIndexBuffer setVertexBuffer setViewport setScissorRect "
     "setBlendConstant setStencilReference "
     "beginOcclusionQuery endOcclusionQuery pushDebugGroup popDebugGroup "
     "insertDebugMarker"},
    {"GPURenderPipeline", "label", "getBindGroupLayout"},
    {"GPUShaderModule", "label", "getCompilationInfo"},
    {NULL, NULL, NULL}};

static int gpu_interface_name(const char *name) {
  for (int i = 0; gpu_interfaces[i].name; i++) {
    if (!strcmp(name, gpu_interfaces[i].name)) {
      return 1;
    }
  }
  return 0;
}

static void gpu_property(ZxRuntime *r, ZxValue scope, ZxValue proto, const char *type,
                         const char *key, int method) {
  ZxValue data[] = {scope, zx_utf8(r, type), zx_utf8(r, key), zx_number(!method)};
  int promise = token_in(
      "requestAdapter requestDevice lost popErrorScope mapAsync onSubmittedWorkDone "
      "getCompilationInfo createComputePipelineAsync createRenderPipelineAsync",
      key);
  ZxNative entry = promise ? gpu_promise : gpu_member;
  if (method) {
    int length = token_in("mapAsync has forEach configure pushErrorScope createBuffer "
                          "createTexture createQuerySet createBindGroup "
                          "createBindGroupLayout createPipelineLayout submit",
                          key);
    if (token_in("draw drawIndexed insertDebugMarker pushDebugGroup clearBuffer "
                 "beginRenderPass "
                 "setBlendConstant setStencilReference beginOcclusionQuery "
                 "importExternalTexture createRenderBundleEncoder executeBundles "
                 "createShaderModule createComputePipeline createComputePipelineAsync "
                 "createRenderPipeline createRenderPipelineAsync getBindGroupLayout "
                 "setPipeline dispatchWorkgroups",
                 key)) {
      length = 1;
    } else if (token_in("drawIndirect drawIndexedIndirect copyBufferToBuffer "
                        "setIndexBuffer setVertexBuffer "
                        "setBindGroup dispatchWorkgroupsIndirect",
                        key)) {
      length = 2;
    } else if (token_in("copyBufferToTexture copyTextureToBuffer copyTextureToTexture "
                        "writeBuffer copyExternalImageToTexture",
                        key)) {
      length = 3;
    } else if (token_in("writeTexture setScissorRect", key)) {
      length = 4;
    } else if (!strcmp(key, "resolveQuerySet")) {
      length = 5;
    } else if (!strcmp(key, "setViewport")) {
      length = 6;
    }
    om_method(r, proto, key, entry, zx_array(r, data, 4), length);
    return;
  }
  if (strcmp(key, "label") && strcmp(key, "onuncapturederror")) {
    webidl_accessor(r, proto, key, entry, zx_array(r, data, 4));
    return;
  }
  ZxValue desc = own_fields(r);
  put(r, desc, "enumerable", zx_boolean(1));
  put(r, desc, "configurable", zx_boolean(1));
  for (int i = 0; i < 2; i++) {
    char title[80];
    snprintf(title, sizeof title, "%s %s", i ? "set" : "get", key);
    data[3] = zx_number(1 + i);
    put(r, desc, i ? "set" : "get",
        receiver_function(r, entry, zx_array(r, data, 4), title, i));
  }
  define_with(r, proto, data[2], desc);
}

static ZxValue gpu_type(ZxRuntime *r, ZxValue scope, const char *name) {
  ZxValue type = field(r, scope, name);
  if (type.type == ZX_FUNCTION) {
    return type;
  }
  int i = 0;
  while (gpu_interfaces[i].name && strcmp(name, gpu_interfaces[i].name)) {
    i++;
  }
  if (!gpu_interfaces[i].name) {
    dom_exception(r, "NotSupportedError", "Unknown GPU interface");
  }
  ZxValue proto = webidl_interface(r, scope, name);
  type = field(r, scope, name);
  define_hidden(r, type, "length", zx_number(0), 0);
  link_parent(r, proto,
              field(r, scope, !strcmp(name, "GPUDevice") ? "eventBase" : "objectBase"));
  for (int m = 0; m < 2; m++) {
    const char *next = m ? gpu_interfaces[i].methods : gpu_interfaces[i].attributes;
    while (*next) {
      size_t n = strcspn(next, " ");
      char key[64];
      if (n >= sizeof key) {
        zx_error("invalid GPU interface");
      }
      memcpy(key, next, n);
      key[n] = 0;
      gpu_property(r, scope, proto, name, key, m);
      next += n;
      if (*next) {
        next++;
      }
    }
  }
  if (!strcmp(name, "GPUSupportedLimits")) {
    for (int j = 0; gpu_limits[j].name; j++) {
      gpu_property(r, scope, proto, name, gpu_limits[j].name, 0);
    }
  }
  if (!strcmp(name, "GPUSupportedFeatures") || !strcmp(name, "WGSLLanguageFeatures")) {
    define_with(r, proto, well_known(r, "iterator"),
                property_of(r, field(r, proto, "values"), 1, 0));
  }
  return type;
}

static void gpu_install(ZxRuntime *r, ZxValue fields, Node *doc) {
  gpu_errors_install(r, fields);
  ZxValue nav = webidl_state(r, field(r, fields, "navigator"), HOST_NAVIGATOR_KEY),
          scope = own_fields(r);
  put(r, nav, "gpuScope", scope);
  webidl_getter(r, class_prototype(r, fields, "Navigator"), "gpu", gpu_navigator, 0);
  put(r, scope, "GPUPipelineError", field(r, fields, "GPUPipelineError"));
  put(r, scope, "GPUValidationError", field(r, fields, "GPUValidationError"));
  put(r, scope, "GPUUncapturedErrorEvent", field(r, fields, "GPUUncapturedErrorEvent"));
  put(r, scope, "eventBase", class_prototype(r, fields, "EventTarget"));
  if (doc->self.heap != host_state(r).heap->items[0].heap) {
    ZxValue ctor = zx_native_closure(r, gpu_realm_error, NULL, 0);
    give_prototype(r, ctor, zx_utf8(r, "TypeError"));
    ZxValue proto = field(r, ctor, "prototype");
    define_hidden(r, proto, "name", zx_utf8(r, "TypeError"), 1);
    define_hidden(r, proto, "message", zx_utf8(r, ""), 1);
    link_parent(r, proto, class_prototype(r, fields, "Error"));
    put(r, fields, "TypeError", ctor);
    /* A child realm's Object.prototype terminates its own chain. Preserve
     * the ordinary object operations without inheriting the outer base. */
    ZxValue base = own_fields(r), ordinary = zx_object(r, NULL, NULL, 0);
    put(r, scope, "objectBase", base);
    const char *methods[] = {
        "constructor",          "toString",       "valueOf",       "isPrototypeOf",
        "propertyIsEnumerable", "hasOwnProperty", "toLocaleString"};
    for (size_t i = 0; i < sizeof methods / sizeof *methods; i++) {
      define_hidden(r, base, methods[i], field(r, ordinary, methods[i]), 1);
    }
  }
  put(r, scope, "TypeError", field(r, fields, "TypeError"));
}
