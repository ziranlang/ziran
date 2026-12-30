/* Included after dom_gpu_resources.h. Convert dictionaries once and retain only
 * private snapshots and traced resource states. Validation follows conversion so
 * a throwing member cannot also deliver a GPUValidationError. */
typedef struct {
  unsigned uniforms, storage, samplers, textures, images;
} GpuStageBindings;

typedef struct {
  GpuStageBindings stages[3];
  unsigned dynamicUniform, dynamicStorage;
} GpuBindingCounts;

static int gb_is(ZxRuntime *r, ZxValue s, const char *key, const char *text) {
  return zx_same_value(field(r, s, key), zx_utf8(r, text));
}

static int gb_usable(ZxRuntime *r, ZxValue s, ZxValue device) {
  return s.type == ZX_OBJECT && zx_same_value(field(r, s, "deviceState"), device) &&
         !gr_dead(r, s);
}

static ZxValue gb_require(ZxRuntime *r, ZxValue obj, const char *type) {
  ZxValue s = gpu_state(r, obj, type);
  if (s.type == ZX_VOID) {
    dom_exception(r, "TypeError", "Expected WebGPU binding object");
  }
  return s;
}

static int gb_layout_entry(ZxRuntime *r, ZxValue d, ZxValue e) {
  static const char *const kinds[] = {"buffer", "externalTexture", "sampler",
                                      "storageTexture", "texture"};
  const char *dims = "1d 2d 2d-array cube cube-array 3d";
  unsigned found = 0;
  int valid = 1, writable = 0;
  for (unsigned i = 0; i < 5; i++) {
    ZxValue v = field(r, d, kinds[i]);
    if (v.type == ZX_VOID) {
      continue;
    }
    if (v.type == ZX_NULL) {
      v = own_fields(r);
    }
    if (!webidl_object(v)) {
      dom_exception(r, "TypeError", "Expected a binding layout dictionary");
    }
    found++;
    ZxValue spec = own_fields(r);
    put(r, e, kinds[i], spec);
    if (i == 0) {
      put(r, spec, "hasDynamicOffset",
          zx_boolean(zx_truth(field(r, v, "hasDynamicOffset"))));
      double min = gr_uint(r, field(r, v, "minBindingSize"), 0, 0x1p53);
      put(r, spec, "minBindingSize", zx_number(min));
      gr_enum(r, v, spec, "type", "uniform", "uniform storage read-only-storage");
      writable = gb_is(r, spec, "type", "storage");
    } else if (i == 2) {
      gr_enum(r, v, spec, "type", "filtering", "filtering non-filtering comparison");
    } else if (i == 3) {
      gr_enum(r, v, spec, "access", "write-only", "write-only read-only read-write");
      writable = !gb_is(r, spec, "access", "read-only");
      char fmt[64];
      ZxValue f = zx_text(r, field(r, v, "format"));
      gr_format(r, f, fmt);
      put(r, spec, "format", f);
      valid = token_in("rgba8unorm rgba8snorm rgba8uint rgba8sint rgba16uint "
                       "rgba16sint rgba16float r32uint r32sint r32float rg32uint "
                       "rg32sint rg32float rgba32uint rgba32sint rgba32float",
                       fmt);
      gr_enum(r, v, spec, "viewDimension", "2d", dims);
      valid &= !gb_is(r, spec, "viewDimension", "cube") &&
               !gb_is(r, spec, "viewDimension", "cube-array");
    } else if (i == 4) {
      int multi = zx_truth(field(r, v, "multisampled"));
      put(r, spec, "multisampled", zx_boolean(multi));
      gr_enum(r, v, spec, "sampleType", "float",
              "float unfilterable-float depth sint uint");
      gr_enum(r, v, spec, "viewDimension", "2d", dims);
      valid &= !multi || (gb_is(r, spec, "viewDimension", "2d") &&
                          !gb_is(r, spec, "sampleType", "float"));
    }
  }
  unsigned visibility = gr_member(r, d, e, "visibility", -1);
  return valid && found == 1 && visibility <= 7 && !(writable && (visibility & 1));
}

/* A pipeline layout shares a single set of limits across all its groups. */
static int gb_count(ZxRuntime *r, GpuBindingCounts *counts, ZxValue entries) {
  for (size_t i = 0; i < entries.heap->length; i++) {
    ZxValue e = entries.heap->items[i], buffer = field(r, e, "buffer");
    int uniform = buffer.type != ZX_VOID && gb_is(r, buffer, "type", "uniform");
    if (buffer.type != ZX_VOID && zx_truth(field(r, buffer, "hasDynamicOffset"))) {
      if (uniform) {
        counts->dynamicUniform++;
      } else {
        counts->dynamicStorage++;
      }
    }
    unsigned mask = (unsigned)field(r, e, "visibility").number;
    for (unsigned j = 0; j < 3; j++) {
      if (!(mask & (1u << j))) {
        continue;
      }
      GpuStageBindings *s = &counts->stages[j];
      if (uniform) {
        s->uniforms++;
      } else if (buffer.type != ZX_VOID) {
        s->storage++;
      } else if (field(r, e, "sampler").type != ZX_VOID) {
        s->samplers++;
      } else if (field(r, e, "texture").type != ZX_VOID) {
        s->textures++;
      } else if (field(r, e, "storageTexture").type != ZX_VOID) {
        s->images++;
      } else {
        s->textures += 4;
        s->samplers++;
        s->uniforms++;
      }
      if (s->uniforms > 12 || s->storage > 8 || s->samplers > 16 || s->textures > 16 ||
          s->images > 4) {
        return 0;
      }
    }
  }
  return counts->dynamicUniform <= 8 && counts->dynamicStorage <= 4;
}

static void gb_resource(ZxRuntime *r, ZxValue v, ZxValue e) {
  static const char *const types[] = {"GPUSampler", "GPUTextureView",
                                      "GPUExternalTexture"};
  if (!webidl_object(v)) {
    dom_exception(r, "TypeError", "Expected a binding resource");
  }
  for (unsigned i = 0; i < 3; i++) {
    ZxValue s = gpu_state(r, v, types[i]);
    if (s.type != ZX_VOID) {
      put(r, e, "resource", s);
      return;
    }
  }
  ZxValue b = gb_require(r, field(r, v, "buffer"), "GPUBuffer");
  put(r, e, "resource", b);
  double offset = gr_uint(r, field(r, v, "offset"), 0, 0x1p53);
  ZxValue size = field(r, v, "size");
  put(r, e, "offset", zx_number(offset));
  put(r, e, "size",
      zx_number(size.type == ZX_VOID ? field(r, b, "size").number - offset
                                     : gr_uint(r, size, 0, 0x1p53)));
}

static int gb_matches(ZxRuntime *r, ZxValue e, ZxValue spec, ZxValue device) {
  ZxValue s = field(r, e, "resource"), b = field(r, spec, "buffer");
  if (!gb_usable(r, s, device)) {
    return 0;
  }
  if (b.type != ZX_VOID) {
    if (!gb_is(r, s, "gpuType", "GPUBuffer")) {
      return 0;
    }
    int uniform = gb_is(r, b, "type", "uniform");
    double offset = field(r, e, "offset").number, size = field(r, e, "size").number;
    return ((unsigned)field(r, s, "usage").number & (uniform ? 64 : 128)) &&
           !fmod(offset, 256) && size > 0 &&
           size <= field(r, s, "size").number - offset &&
           size >= field(r, b, "minBindingSize").number &&
           size <= (uniform ? 65536 : 134217728) && (uniform || !fmod(size, 4));
  }
  ZxValue sampler = field(r, spec, "sampler");
  if (sampler.type != ZX_VOID) {
    if (!gb_is(r, s, "gpuType", "GPUSampler") ||
        gb_is(r, sampler, "type", "comparison") !=
            (field(r, s, "compare").type != ZX_VOID)) {
      return 0;
    }
    return !gb_is(r, sampler, "type", "non-filtering") ||
           (gb_is(r, s, "magFilter", "nearest") &&
            gb_is(r, s, "minFilter", "nearest") &&
            gb_is(r, s, "mipmapFilter", "nearest"));
  }
  if (field(r, spec, "externalTexture").type != ZX_VOID) {
    ZxValue frame = field(r, s, "frame");
    return gb_is(r, s, "gpuType", "GPUExternalTexture") && frame.type == ZX_ARRAY &&
           frame.heap->items[VF_BYTES].type != ZX_VOID;
  }
  if (!gb_is(r, s, "gpuType", "GPUTextureView")) {
    return 0;
  }
  ZxValue texture = field(r, s, "texture"), layout = field(r, spec, "texture");
  int storage = layout.type == ZX_VOID;
  if (storage) {
    layout = field(r, spec, "storageTexture");
  }
  if (!gb_usable(r, texture, device) ||
      !((unsigned)field(r, s, "usage").number & (storage ? 8 : 4)) ||
      !zx_same_value(field(r, s, "dimension"), field(r, layout, "viewDimension"))) {
    return 0;
  }
  int multi = field(r, texture, "sampleCount").number > 1;
  if (storage) {
    return !multi && field(r, s, "mipLevelCount").number == 1 &&
           zx_same_value(field(r, s, "format"), field(r, layout, "format"));
  }
  if (multi != zx_truth(field(r, layout, "multisampled"))) {
    return 0;
  }
  char fmt[64];
  member_name(field(r, s, "format"), fmt);
  if (strstr(fmt, "stencil") && !strncmp(fmt, "depth", 5) &&
      gb_is(r, s, "aspect", "all")) {
    return 0;
  }
  if (strstr(fmt, "uint") || !strcmp(fmt, "stencil8") ||
      gb_is(r, s, "aspect", "stencil-only")) {
    return gb_is(r, layout, "sampleType", "uint");
  }
  if (strstr(fmt, "sint")) {
    return gb_is(r, layout, "sampleType", "sint");
  }
  if (!strncmp(fmt, "depth", 5)) {
    return gb_is(r, layout, "sampleType", "depth") ||
           gb_is(r, layout, "sampleType", "unfilterable-float");
  }
  return gb_is(r, layout, "sampleType", "unfilterable-float") ||
         (!strstr(fmt, "32float") && gb_is(r, layout, "sampleType", "float"));
}

static ZxValue gpu_binding_call(ZxRuntime *r, ZxValue state, const char *method,
                                const ZxValue *args, size_t count) {
  int group = !strcmp(method, "createBindGroup"),
      pipeline = !strcmp(method, "createPipelineLayout");
  if (!group && !pipeline && strcmp(method, "createBindGroupLayout")) {
    return zx_void();
  }
  if (!count || !webidl_object(args[0])) {
    dom_exception(r, "TypeError", "Expected a WebGPU descriptor");
  }
  ZxValue d = args[0], device = field(r, state, "deviceState"), s = own_fields(r);
  ZxValue live[] = {s, zx_void(), zx_void()};
  ZxRoots roots = {r->roots, live, 3};
  r->roots = &roots;
  put(r, s, "deviceState", device);
  ZxValue label = field(r, d, "label");
  put(r, s, "label", label.type == ZX_VOID ? zx_utf8(r, "") : zx_text(r, label));
  const char *key = pipeline ? "bindGroupLayouts" : "entries";
  ZxValue list = live[1] = field(r, d, key);
  if (!webidl_object(list) ||
      (list.type != ZX_ARRAY &&
       zx_get(r, list, well_known(r, "iterator")).type == ZX_VOID)) {
    dom_exception(r, "TypeError", "Expected a WebGPU binding sequence");
  }
  ZxValue input = live[2] = zx_call(r, zx_builtin(r, ZX_BUILTIN_ARRAY_FROM), &list, 1);
  ZxValue entries = zx_array(r, NULL, 0), byBinding = own_fields(r);
  put(r, s, key, entries);
  put(r, s, "byBinding", byBinding);
  GpuBindingCounts counts = {0};
  size_t n = input.heap->length;
  int valid = !zx_truth(field(r, device, "destroyed")) && n <= (pipeline ? 4 : 1000);
  for (size_t i = 0; i < n; i++) {
    ZxValue dentry = input.heap->items[i];
    if (pipeline) {
      if (dentry.type == ZX_NULL || dentry.type == ZX_VOID) {
        zx_array_push(r, entries, zx_null());
        continue;
      }
      ZxValue layout = gb_require(r, dentry, "GPUBindGroupLayout");
      zx_array_push(r, entries, layout);
      valid &= gb_usable(r, layout, device) &&
               gb_count(r, &counts, field(r, layout, "entries"));
      continue;
    }
    if (!webidl_object(dentry)) {
      dom_exception(r, "TypeError", "Expected a binding entry");
    }
    ZxValue e = own_fields(r);
    zx_array_push(r, entries, e);
    unsigned id = gr_member(r, dentry, e, "binding", -1);
    ZxValue index = zx_text(r, zx_number(id));
    if (id >= 1000 || zx_get(r, byBinding, index).type != ZX_VOID) {
      valid = 0;
    } else {
      zx_set(r, byBinding, index, e);
    }
    if (group) {
      gb_resource(r, field(r, dentry, "resource"), e);
    } else {
      valid &= gb_layout_entry(r, dentry, e);
    }
  }
  if (group) {
    ZxValue layout = gb_require(r, field(r, d, "layout"), "GPUBindGroupLayout");
    put(r, s, "layout", layout);
    valid &=
        gb_usable(r, layout, device) && field(r, layout, "entries").heap->length == n;
    for (size_t i = 0; valid && i < n; i++) {
      ZxValue e = entries.heap->items[i], index = zx_text(r, field(r, e, "binding"));
      ZxValue spec = zx_get(r, field(r, layout, "byBinding"), index);
      valid = spec.type == ZX_OBJECT && gb_matches(r, e, spec, device);
    }
  } else if (!pipeline && valid) {
    valid = gb_count(r, &counts, entries);
  }
  if (!valid) {
    gr_invalid(r, s,
               group      ? "Binding resources do not match layout"
               : pipeline ? "Invalid pipeline layout or combined binding limits"
                          : "Invalid binding layout or binding limits");
  }
  const char *type = group      ? "GPUBindGroup"
                     : pipeline ? "GPUPipelineLayout"
                                : "GPUBindGroupLayout";
  ZxValue result = gpu_new(r, field(r, state, "scope"), type, s);
  r->roots = roots.parent;
  return result;
}
