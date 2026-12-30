#ifndef ZIRAN_DOM_GPU_PIPELINE_H
#define ZIRAN_DOM_GPU_PIPELINE_H
/* The draw path consumes private, defaulted dictionaries. Never retain a
 * caller's mutable descriptor, including nested sequences and blend faces. */
#include <float.h>

static ZxValue gpl_dict(ZxRuntime *r, ZxValue v) {
  if (v.type == ZX_VOID || v.type == ZX_NULL) {
    return own_fields(r);
  }
  if (!webidl_object(v)) {
    dom_exception(r, "TypeError", "Expected a pipeline dictionary");
  }
  return v;
}

static ZxValue gpl_child(ZxRuntime *r, ZxValue parent, const char *key) {
  ZxValue s = own_fields(r);
  put(r, parent, key, s);
  return s;
}

static int gpl_bool(ZxRuntime *r, ZxValue d, ZxValue s, const char *key) {
  int b = zx_truth(field(r, d, key));
  put(r, s, key, zx_boolean(b));
  return b;
}

static double gpl_bias(ZxRuntime *r, ZxValue d, ZxValue s, const char *key,
                       int integer) {
  ZxValue v = field(r, d, key);
  double n = v.type == ZX_VOID ? 0 : webidl_number(r, v).number;
  if (integer) {
    n = trunc(n);
  }
  if (!isfinite(n) ||
      (integer ? (n < INT32_MIN || n > INT32_MAX) : fabs(n) > FLT_MAX)) {
    dom_exception(r, "TypeError", "Invalid depth bias");
  }
  if (!integer) {
    n = (float)n;
  }
  put(r, s, key, zx_number(n));
  return n;
}

static const char gpl_compare[] =
    "never less equal less-equal greater not-equal greater-equal always";

static int gpl_face(ZxRuntime *r, ZxValue d, ZxValue s, const char *key, int *writes) {
  ZxValue face = gpl_dict(r, field(r, d, key)), out = gpl_child(r, s, key);
  ZxRoots roots = {r->roots, &face, 1};
  r->roots = &roots;
  gr_enum(r, face, out, "compare", "always", gpl_compare);
  const char *ops[] = {"depthFailOp", "failOp", "passOp"};
  int changed = 0;
  for (unsigned i = 0; i < 3; i++) {
    gr_enum(r, face, out, ops[i], "keep",
            "keep zero replace invert increment-clamp decrement-clamp increment-wrap "
            "decrement-wrap");
    changed |= !gb_is(r, out, ops[i], "keep");
  }
  *writes |= !gb_is(r, out, "depthFailOp", "keep");
  r->roots = roots.parent;
  return changed || !gb_is(r, out, "compare", "always");
}

static int gpl_depth(ZxRuntime *r, ZxValue d, ZxValue s, int *biased) {
  double bias = gpl_bias(r, d, s, "depthBias", 1),
         clamp = gpl_bias(r, d, s, "depthBiasClamp", 0),
         slope = gpl_bias(r, d, s, "depthBiasSlopeScale", 0);
  ZxValue compare = gr_enum(r, d, s, "depthCompare", NULL, gpl_compare);
  ZxValue enabled = field(r, d, "depthWriteEnabled");
  int writes = zx_truth(enabled);
  put(r, s, "depthWriteEnabled", zx_boolean(writes));
  char fmt[64];
  ZxValue format = zx_text(r, field(r, d, "format"));
  gr_format(r, format, fmt);
  put(r, s, "format", format);
  int stencil = gpl_face(r, d, s, "stencilBack", &writes);
  stencil |= gpl_face(r, d, s, "stencilFront", &writes);
  gr_member(r, d, s, "stencilReadMask", UINT32_MAX);
  gr_member(r, d, s, "stencilWriteMask", UINT32_MAX);
  if (compare.type == ZX_VOID) {
    put(r, s, "depthCompare", zx_utf8(r, "always"));
  }
  *biased = bias || clamp || slope;
  int hasDepth = !strncmp(fmt, "depth", 5),
      hasStencil = strstr(fmt, "stencil8") != NULL;
  return (hasDepth || hasStencil) && strcmp(fmt, "depth32float-stencil8") &&
         (!hasDepth || enabled.type != ZX_VOID) &&
         (hasDepth || (!zx_truth(enabled) && gb_is(r, s, "depthCompare", "always"))) &&
         (!writes || compare.type != ZX_VOID) && (hasStencil || !stencil);
}

static int gpl_primitive(ZxRuntime *r, ZxValue d, ZxValue s) {
  gr_enum(r, d, s, "cullMode", "none", "none front back");
  gr_enum(r, d, s, "frontFace", "ccw", "ccw cw");
  ZxValue index = gr_enum(r, d, s, "stripIndexFormat", NULL, "uint16 uint32");
  gr_enum(r, d, s, "topology", "triangle-list",
          "point-list line-list line-strip triangle-list triangle-strip");
  return !gpl_bool(r, d, s, "unclippedDepth") &&
         (index.type == ZX_VOID || gb_is(r, s, "topology", "triangle-strip") ||
          gb_is(r, s, "topology", "line-strip"));
}

static int gpl_component(ZxRuntime *r, ZxValue d, ZxValue s, const char *key) {
  static const char factors[] =
      "zero one src one-minus-src src-alpha one-minus-src-alpha dst one-minus-dst "
      "dst-alpha one-minus-dst-alpha src-alpha-saturated constant one-minus-constant "
      "src1 one-minus-src1 src1-alpha one-minus-src1-alpha";
  ZxValue part = field(r, d, key);
  if (part.type == ZX_VOID) {
    dom_exception(r, "TypeError", "Missing blend component");
  }
  part = gpl_dict(r, part);
  ZxRoots roots = {r->roots, &part, 1};
  r->roots = &roots;
  ZxValue out = gpl_child(r, s, key);
  char src[64], dst[64];
  member_name(gr_enum(r, part, out, "dstFactor", "zero", factors), dst);
  gr_enum(r, part, out, "operation", "add", "add subtract reverse-subtract min max");
  member_name(gr_enum(r, part, out, "srcFactor", "one", factors), src);
  r->roots = roots.parent;
  return !strstr(src, "src1") && !strstr(dst, "src1") &&
         ((!gb_is(r, out, "operation", "min") && !gb_is(r, out, "operation", "max")) ||
          (!strcmp(src, "one") && !strcmp(dst, "one")));
}

/* Materialize iterables once. Keep the source sequence rooted while member
 * conversions run user code, and attach only fresh records to the snapshot. */
static ZxValue gpl_sequence(ZxRuntime *r, ZxValue d, const char *key, int optional) {
  ZxValue v = field(r, d, key);
  if (optional && v.type == ZX_VOID) {
    return zx_array(r, NULL, 0);
  }
  if (!webidl_object(v) ||
      (v.type != ZX_ARRAY && zx_get(r, v, well_known(r, "iterator")).type == ZX_VOID)) {
    dom_exception(r, "TypeError", "Expected a pipeline sequence");
  }
  return zx_call(r, zx_builtin(r, ZX_BUILTIN_ARRAY_FROM), &v, 1);
}

static int gpl_targets(ZxRuntime *r, ZxValue d, ZxValue s, int *multisample, int *alpha,
                       int *attachment) {
  ZxValue input = gpl_sequence(r, d, "targets", 0);
  ZxRoots roots = {r->roots, &input, 1};
  r->roots = &roots;
  ZxValue targets = zx_array(r, NULL, 0);
  put(r, s, "targets", targets);
  int valid = input.heap->length <= 8;
  unsigned bytes = 0;
  for (size_t i = 0; i < input.heap->length; i++) {
    ZxValue t = input.heap->items[i];
    if (t.type == ZX_NULL || t.type == ZX_VOID) {
      zx_array_push(r, targets, zx_null());
      continue;
    }
    *attachment = 1;
    t = gpl_dict(r, t);
    ZxValue out = own_fields(r);
    zx_array_push(r, targets, out);
    ZxValue blend = field(r, t, "blend");
    if (blend.type != ZX_VOID) {
      blend = gpl_dict(r, blend);
      ZxRoots br = {r->roots, &blend, 1};
      r->roots = &br;
      ZxValue b = gpl_child(r, out, "blend");
      valid &= gpl_component(r, blend, b, "alpha");
      valid &= gpl_component(r, blend, b, "color");
      r->roots = br.parent;
    }
    char fmt[64];
    ZxValue format = zx_text(r, field(r, t, "format"));
    unsigned size = gr_format(r, format, fmt);
    put(r, out, "format", format);
    uint32_t mask = gr_member(r, t, out, "writeMask", 15);
    int integer = strstr(fmt, "uint") || strstr(fmt, "sint");
    valid &= mask <= 15 && strncmp(fmt, "depth", 5) && strcmp(fmt, "stencil8") &&
             !strstr(fmt, "snorm") && strcmp(fmt, "rgb9e5ufloat") &&
             strcmp(fmt, "rg11b10ufloat");
    valid &= blend.type == ZX_VOID || (!integer && !strstr(fmt, "32float"));
    *multisample &= (!strstr(fmt, "32uint") && !strstr(fmt, "32sint") &&
                     strncmp(fmt, "rg32", 4) && strncmp(fmt, "rgba32", 6));
    if (!i) {
      *alpha = !integer && (!strncmp(fmt, "rgba", 4) || !strncmp(fmt, "bgra", 4) ||
                            !strcmp(fmt, "rgb10a2unorm"));
    }
    unsigned align = strstr(fmt, "32") ? 4 : strstr(fmt, "16") ? 2 : 1;
    if (strstr(fmt, "8unorm") && size == 4) {
      size = 8;
    }
    bytes = (bytes + align - 1) / align * align + size;
  }
  r->roots = roots.parent;
  return valid && bytes <= 32;
}

static int gpl_buffers(ZxRuntime *r, ZxValue d, ZxValue s, char locations[16]) {
  static const char formats[] =
      "uint8 uint8x2 uint8x4 sint8 sint8x2 sint8x4 unorm8 unorm8x2 unorm8x4 snorm8 "
      "snorm8x2 snorm8x4 "
      "uint16 uint16x2 uint16x4 sint16 sint16x2 sint16x4 unorm16 unorm16x2 unorm16x4 "
      "snorm16 snorm16x2 snorm16x4 "
      "float16 float16x2 float16x4 float32 float32x2 float32x3 float32x4 uint32 "
      "uint32x2 uint32x3 uint32x4 sint32 sint32x2 sint32x3 sint32x4 unorm10-10-10-2 "
      "unorm8x4-bgra";
  ZxValue live[] = {gpl_sequence(r, d, "buffers", 1), zx_void()};
  ZxRoots roots = {r->roots, live, 2};
  r->roots = &roots;
  ZxValue buffers = zx_array(r, NULL, 0);
  put(r, s, "buffers", buffers);
  int valid = live[0].heap->length <= 8;
  for (size_t i = 0; i < live[0].heap->length; i++) {
    ZxValue b = live[0].heap->items[i];
    if (b.type == ZX_NULL || b.type == ZX_VOID) {
      zx_array_push(r, buffers, zx_null());
      continue;
    }
    b = gpl_dict(r, b);
    ZxValue out = own_fields(r);
    zx_array_push(r, buffers, out);
    double stride = gr_uint(r, field(r, b, "arrayStride"), -1, 0x1p53);
    put(r, out, "arrayStride", zx_number(stride));
    valid &= stride <= 2048 && !fmod(stride, 4);
    live[1] = gpl_sequence(r, b, "attributes", 0);
    ZxValue attrs = zx_array(r, NULL, 0);
    put(r, out, "attributes", attrs);
    for (size_t j = 0; j < live[1].heap->length; j++) {
      ZxValue a = gpl_dict(r, live[1].heap->items[j]), attr = own_fields(r);
      zx_array_push(r, attrs, attr);
      char fmt[64];
      ZxValue f = gr_enum(r, a, attr, "format", NULL, formats);
      if (f.type == ZX_VOID) {
        dom_exception(r, "TypeError", "Missing vertex format");
      }
      member_name(f, fmt);
      unsigned size = strstr(fmt, "32") ? 4 : strstr(fmt, "16") ? 2 : 1;
      const char *x = strchr(fmt, 'x');
      size *= x ? x[1] - '0' : 1;
      if (!strcmp(fmt, "unorm10-10-10-2")) {
        size = 4;
      }
      double offset = gr_uint(r, field(r, a, "offset"), -1, 0x1p53);
      put(r, attr, "offset", zx_number(offset));
      unsigned loc = gr_member(r, a, attr, "shaderLocation", -1);
      valid &= offset + size <= (stride ? stride : 2048) &&
               !fmod(offset, size < 4 ? size : 4);
      if (loc >= 16 || locations[loc]) {
        valid = 0;
      } else {
        locations[loc] = !strncmp(fmt, "uint", 4)   ? 'u'
                         : !strncmp(fmt, "sint", 4) ? 'i'
                                                    : 'f';
      }
    }
    gr_enum(r, b, out, "stepMode", "vertex", "vertex instance");
  }
  r->roots = roots.parent;
  return valid;
}

static void gpl_constants(ZxRuntime *r, ZxValue d, ZxValue s) {
  ZxValue input = field(r, d, "constants");
  ZxRoots roots = {r->roots, &input, 1};
  r->roots = &roots;
  ZxValue out = gpl_child(r, s, "constants");
  if (input.type != ZX_VOID && input.type != ZX_OBJECT) {
    dom_exception(r, "TypeError", "Expected pipeline constants");
  }
  size_t count = input.type == ZX_VOID ? 0 : input.heap->length;
  for (size_t i = 0; i < count; i++) {
    ZxValue key = input.heap->keys[i];
    double n = webidl_number(r, zx_get(r, input, key)).number;
    if (!isfinite(n)) {
      dom_exception(r, "TypeError", "Nonfinite pipeline constant");
    }
    zx_set(r, out, key, zx_number(n));
  }
  r->roots = roots.parent;
}

static int gpl_overrides(ZxRuntime *r, ZxValue s, ZxValue module, ZxValue entry) {
  ZxValue out = field(r, s, "constants"), defs = field(r, module, "overrides"),
          lanes = field(r, entry, "lanes");
  size_t count = out.heap->length;
  if (defs.type != ZX_ARRAY || lanes.type != ZX_ARRAY) {
    return 0;
  }
  for (size_t i = 0; i < defs.heap->length; i++) {
    ZxValue def = defs.heap->items[i], key = field(r, def, "name"),
            v = zx_get(r, out, key);
    int used = 0;
    for (size_t j = 0; j < lanes.heap->length; j++) {
      used |= zx_same_value(lanes.heap->items[j], def);
    }
    if (!used) {
      continue;
    }
    if (v.type == ZX_VOID) {
      v = field(r, def, "value");
      if (v.type == ZX_VOID) {
        return 0;
      }
    } else {
      count--;
      double n = v.number;
      if (gb_is(r, def, "type", "u32") && (n < 0 || n > UINT32_MAX || trunc(n) != n)) {
        return 0;
      }
      if (gb_is(r, def, "type", "i32") &&
          (n < INT32_MIN || n > INT32_MAX || trunc(n) != n)) {
        return 0;
      }
      if (gb_is(r, def, "type", "f32")) {
        if (fabs(n) > FLT_MAX) {
          return 0;
        }
        v = zx_number((float)n);
      }
      if (gb_is(r, def, "type", "bool")) {
        v = zx_number(n != 0);
      }
    }
    zx_set(r, out, key, v);
  }
  return !count;
}

static int gpl_stage(ZxRuntime *r, ZxValue d, ZxValue s, ZxValue device,
                     const char *stage) {
  gpl_constants(r, d, s);
  ZxValue name = field(r, d, "entryPoint");
  if (name.type != ZX_VOID) {
    name = zx_text(r, name);
    put(r, s, "entryPoint", name);
  }
  ZxValue module = gb_require(r, field(r, d, "module"), "GPUShaderModule");
  put(r, s, "module", module);
  ZxValue entries = field(r, module, "entries"), selected = zx_void();
  if (!gb_usable(r, module, device) || !zx_truth(field(r, module, "valid")) ||
      entries.type != ZX_ARRAY) {
    return 0;
  }
  for (size_t i = 0; i < entries.heap->length; i++) {
    ZxValue e = entries.heap->items[i];
    if (!gb_is(r, e, "stage", stage) ||
        (name.type != ZX_VOID && !zx_same_value(field(r, e, "name"), name))) {
      continue;
    }
    if (selected.type != ZX_VOID) {
      return 0;
    }
    selected = e;
  }
  if (selected.type == ZX_VOID) {
    return 0;
  }
  put(r, s, "entry", selected);
  put(r, s, "entryPoint", field(r, selected, "name"));
  return gpl_overrides(r, s, module, selected);
}

static char gpl_scalar(ZxRuntime *r, ZxValue io) {
  char type[64];
  member_name(field(r, io, "type"), type);
  if (strstr(type, "u32")) {
    return 'u';
  }
  if (strstr(type, "i32")) {
    return 'i';
  }
  if (strstr(type, "f32")) {
    return 'f';
  }
  return *type ? type[strlen(type) - 1] : 0;
}

static int gpl_interfaces(ZxRuntime *r, ZxValue vertex, ZxValue fragment,
                          char locations[16], int coverage) {
  ZxValue entry = field(r, vertex, "entry"), inputs = field(r, entry, "inputs"),
          output = field(r, entry, "output");
  if (output.type != ZX_OBJECT || !gb_is(r, output, "builtin", "position")) {
    return 0;
  }
  for (size_t i = 0; i < inputs.heap->length; i++) {
    ZxValue io = inputs.heap->items[i];
    int loc = field(r, io, "location").number;
    if (loc >= 0 && (loc >= 16 || locations[loc] != gpl_scalar(r, io))) {
      return 0;
    }
  }
  if (fragment.type == ZX_VOID) {
    return !coverage;
  }
  entry = field(r, fragment, "entry");
  inputs = field(r, entry, "inputs");
  output = field(r, entry, "output");
  /* The CPU vertex evaluator currently outputs position only. */
  for (size_t i = 0; i < inputs.heap->length; i++) {
    if (field(r, inputs.heap->items[i], "location").number >= 0) {
      return 0;
    }
  }
  ZxValue targets = field(r, fragment, "targets");
  int loc = output.type == ZX_OBJECT ? (int)field(r, output, "location").number : -1;
  if (coverage && loc != 0) {
    return 0;
  }
  for (size_t i = 0; i < targets.heap->length; i++) {
    ZxValue t = targets.heap->items[i];
    if (t.type == ZX_NULL) {
      continue;
    }
    if (loc != (int)i) {
      if (field(r, t, "writeMask").number) {
        return 0;
      }
      continue;
    }
    char fmt[64], type[64];
    member_name(field(r, t, "format"), fmt);
    member_name(field(r, output, "type"), type);
    char scalar = strstr(fmt, "uint") ? 'u' : strstr(fmt, "sint") ? 'i' : 'f';
    int width = !strncmp(type, "vec", 3) ? type[3] - '0' : 1;
    int channels = !strncmp(fmt, "rgba", 4) || !strncmp(fmt, "bgra", 4) ||
                           !strncmp(fmt, "rgb10", 5)
                       ? 4
                   : !strncmp(fmt, "rg", 2) ? 2
                                            : 1;
    if (gpl_scalar(r, output) != scalar || width < channels) {
      return 0;
    }
  }
  return 1;
}

/* The supported vertex and fragment programs have no resource declarations.
 * Their inferred layout has zero groups. Explicit layouts may include groups
 * unused by these stages. Each lookup creates a separately labelled wrapper. */
static ZxValue gpl_group(ZxRuntime *r, ZxValue state, const ZxValue *args,
                         size_t count) {
  unsigned index = gr_uint(r, count ? args[0] : zx_void(), -1, 0x1p32);
  ZxValue groups = field(r, state, "bindGroupLayouts"), group = own_fields(r);
  ZxRoots roots = {r->roots, &group, 1};
  r->roots = &roots;
  put(r, group, "deviceState", field(r, state, "deviceState"));
  put(r, group, "label", zx_utf8(r, ""));
  ZxValue src = index < groups.heap->length ? groups.heap->items[index] : zx_void();
  if (gr_dead(r, state) || src.type != ZX_OBJECT) {
    put(r, group, "entries", zx_array(r, NULL, 0));
    put(r, group, "byBinding", own_fields(r));
    gr_invalid(r, group, "Invalid render pipeline bind group index");
  } else {
    put(r, group, "entries", field(r, src, "entries"));
    put(r, group, "byBinding", field(r, src, "byBinding"));
    put(r, group, "layout", src);
  }
  ZxValue result = gpu_new(r, field(r, state, "scope"), "GPUBindGroupLayout", group);
  r->roots = roots.parent;
  return result;
}

static ZxValue gpu_pipeline_call(ZxRuntime *r, ZxValue state, const char *method,
                                 const ZxValue *args, size_t count) {
  if (!strcmp(method, "getBindGroupLayout")) {
    return gpl_group(r, state, args, count);
  }
  int async = !strcmp(method, "createRenderPipelineAsync");
  if (!async && strcmp(method, "createRenderPipeline")) {
    return zx_void();
  }
  if (!count || !webidl_object(args[0])) {
    dom_exception(r, "TypeError", "Expected a render pipeline descriptor");
  }
  ZxValue d = args[0], device = field(r, state, "deviceState"),
          scope = field(r, state, "scope"), s = own_fields(r);
  ZxValue live[] = {s, zx_void(), zx_void()};
  ZxRoots roots = {r->roots, live, 3};
  r->roots = &roots;
  put(r, s, "deviceState", device);
  ZxValue label = field(r, d, "label");
  put(r, s, "label", label.type == ZX_VOID ? zx_utf8(r, "") : zx_text(r, label));
  ZxValue layout = live[1] = field(r, d, "layout");
  int valid = 1;
  if (layout.type == ZX_OBJECT) {
    layout = gb_require(r, layout, "GPUPipelineLayout");
    valid = gb_usable(r, layout, device);
    put(r, s, "layout", layout);
    put(r, s, "bindGroupLayouts", field(r, layout, "bindGroupLayouts"));
  } else {
    if (!zx_same_value(zx_text(r, layout), zx_utf8(r, "auto"))) {
      dom_exception(r, "TypeError", "Expected a pipeline layout or auto");
    }
    put(r, s, "layout", zx_utf8(r, "auto"));
    put(r, s, "bindGroupLayouts", zx_array(r, NULL, 0));
  }
  int biased = 0, multisample = 1, alpha = 0;
  live[1] = field(r, d, "depthStencil");
  int attachment = live[1].type != ZX_VOID;
  if (attachment) {
    live[1] = gpl_dict(r, live[1]);
    valid &= gpl_depth(r, live[1], gpl_child(r, s, "depthStencil"), &biased);
  }
  ZxValue fragment = zx_void();
  live[1] = field(r, d, "fragment");
  if (live[1].type != ZX_VOID) {
    live[1] = gpl_dict(r, live[1]);
    fragment = gpl_child(r, s, "fragment");
    valid &= gpl_stage(r, live[1], fragment, device, "fragment");
    valid &= gpl_targets(r, live[1], fragment, &multisample, &alpha, &attachment);
  }
  ZxValue multi = gpl_child(r, s, "multisample");
  live[1] = gpl_dict(r, field(r, d, "multisample"));
  int coverage = gpl_bool(r, live[1], multi, "alphaToCoverageEnabled");
  unsigned samples = gr_member(r, live[1], multi, "count", 1);
  gr_member(r, live[1], multi, "mask", UINT32_MAX);
  valid &= (samples == 4 && multisample && (!coverage || alpha)) ||
           (samples == 1 && !coverage);
  ZxValue primitive = gpl_child(r, s, "primitive");
  live[1] = gpl_dict(r, field(r, d, "primitive"));
  valid &= gpl_primitive(r, live[1], primitive);
  int triangles = gb_is(r, primitive, "topology", "triangle-list") ||
                  gb_is(r, primitive, "topology", "triangle-strip");
  valid &= triangles || !biased;
  ZxValue vertex = gpl_child(r, s, "vertex");
  live[1] = gpl_dict(r, field(r, d, "vertex"));
  char locations[16] = {0};
  valid &= gpl_stage(r, live[1], vertex, device, "vertex");
  valid &= gpl_buffers(r, live[1], vertex, locations);
  valid = valid && attachment && !zx_truth(field(r, device, "destroyed")) &&
          gpl_interfaces(r, vertex, fragment, locations, coverage);
  const char *message =
      "Invalid render pipeline layout, shader interface or render state";
  ZxValue result;
  if (!valid && async) {
    ZxValue init = live[1] = own_fields(r);
    put(r, init, "reason", zx_utf8(r, "validation"));
    ZxValue errorArgs[] = {zx_utf8(r, message), init};
    live[2] =
        gpu_error_constructor(r, field(r, scope, "GPUPipelineError"), errorArgs, 2);
    result = zx_promise_reject(r, zx_promise_new(r), live[2]);
  } else {
    if (!valid) {
      gr_invalid(r, s, message);
    }
    result = gpu_new(r, scope, "GPURenderPipeline", s);
  }
  r->roots = roots.parent;
  return result;
}
#endif
