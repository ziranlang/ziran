#ifndef ZIRAN_DOM_GPU_RESOURCES_H
#define ZIRAN_DOM_GPU_RESOURCES_H
/* CPU resources own traced Uint8Arrays. Mapped ranges are separate ArrayBuffers
 * so that unmapping can detach every outstanding view independently. */
#include "zx/numeric_views.h"

static double gr_uint(ZxRuntime *r, ZxValue v, double def, double limit) {
  double n = v.type == ZX_VOID ? def : trunc(webidl_number(r, v).number);
  if (!isfinite(n) || n < 0 || n >= limit) {
    dom_exception(r, "TypeError", "Invalid WebGPU integer");
  }
  return n;
}

static uint32_t gr_member(ZxRuntime *r, ZxValue d, ZxValue s, const char *key,
                          double def) {
  uint32_t n = (uint32_t)gr_uint(r, field(r, d, key), def, 0x1p32);
  put(r, s, key, zx_number(n));
  return n;
}

static ZxValue gr_enum(ZxRuntime *r, ZxValue d, ZxValue s, const char *key,
                       const char *def, const char *options) {
  ZxValue v = field(r, d, key);
  if (v.type == ZX_VOID && !def) {
    return v;
  }
  v = v.type == ZX_VOID ? zx_utf8(r, def) : zx_text(r, v);
  char name[64];
  member_name(v, name);
  if (!*name || strchr(name, ' ') || !token_in(options, name)) {
    dom_exception(r, "TypeError", "Invalid WebGPU descriptor enum");
  }
  put(r, s, key, v);
  return v;
}

static void gr_invalid(ZxRuntime *r, ZxValue s, const char *message) {
  put(r, s, "invalid", zx_boolean(1));
  gpu_validation(r, field(r, s, "deviceState"), message);
}

static int gr_dead(ZxRuntime *r, ZxValue s) {
  return zx_truth(field(r, s, "invalid")) || zx_truth(field(r, s, "destroyed")) ||
         zx_truth(field(r, field(r, s, "deviceState"), "destroyed"));
}

static ZxValue gr_bytes(ZxRuntime *r, size_t n) {
  ZxValue args[] = {zx_number(ZX_TA_U8), zx_number(ZX_TA_NEW), zx_number(n)};
  return zx_call(r, zx_builtin(r, ZX_BUILTIN_NUMERIC_ARRAY), args, 3);
}

static void gr_buffer(ZxRuntime *r, ZxValue d, ZxValue s) {
  int mapped = zx_truth(field(r, d, "mappedAtCreation"));
  double size = gr_uint(r, field(r, d, "size"), -1, 0x1p53);
  put(r, s, "size", zx_number(size));
  uint32_t usage = gr_member(r, d, s, "usage", -1);
  if (mapped && fmod(size, 4)) {
    dom_exception(r, "RangeError", "Mapped size must be a multiple of four");
  }
  if (size > 0x10000000 || !usage || usage > 1023 || ((usage & 1) && (usage & ~9u)) ||
      ((usage & 2) && (usage & ~6u))) {
    gr_invalid(r, s, "Invalid buffer size or usage");
    mapped = 0;
  } else {
    put(r, s, "data", gr_bytes(r, (size_t)size));
  }
  put(r, s, "mapState", zx_utf8(r, mapped ? "mapped" : "unmapped"));
  if (mapped) {
    put(r, s, "mode", zx_number(2));
    put(r, s, "start", zx_number(0));
    put(r, s, "end", zx_number(size));
    put(r, s, "ranges", zx_array(r, NULL, 0));
  }
}

static ZxValue gr_finish_map(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                             size_t count) {
  (void)args;
  (void)count;
  ZxValue s = fn.heap->items[0], p = fn.heap->items[1];
  if (zx_same_value(field(r, s, "pending"), p)) {
    put(r, s, "pending", zx_void());
    if (gr_dead(r, s)) {
      put(r, s, "mapState", zx_utf8(r, "unmapped"));
      zx_promise_reject(r, p, dom_error(r, "AbortError", "Device destroyed"));
    } else {
      put(r, s, "mapState", zx_utf8(r, "mapped"));
      put(r, s, "ranges", zx_array(r, NULL, 0));
      zx_promise_resolve(r, p, zx_void());
    }
  }
  return zx_void();
}

static void gr_unmap(ZxRuntime *r, ZxValue s, int destroy) {
  ZxValue p = field(r, s, "pending"), ranges = field(r, s, "ranges");
  if (p.type != ZX_VOID) {
    put(r, s, "pending", zx_void());
    zx_promise_reject(r, p, dom_error(r, "AbortError", "Buffer mapping cancelled"));
  }
  if (ranges.type == ZX_ARRAY) {
    int write = !destroy && field(r, s, "mode").number == 2;
    ZxValue data = field(r, s, "data");
    for (size_t i = 0; i < ranges.heap->length; i += 3) {
      ZxValue view = ranges.heap->items[i + 2], buffer = zx_view_storage(view);
      if (zx_buffer_attached(buffer)) {
        if (write) {
          size_t n, total, offset = (size_t)ranges.heap->items[i].number;
          int kind;
          const void *src = zx_numeric_elements(view, &kind, &n);
          unsigned char *dst =
              (unsigned char *)zx_numeric_elements(data, &kind, &total);
          if (n && offset <= total && n <= total - offset) {
            memcpy(dst + offset, src, n);
          }
        }
        zx_buffer_detach(buffer);
      }
    }
    put(r, s, "ranges", zx_void());
  }
  put(r, s, "mapState", zx_utf8(r, "unmapped"));
}

static ZxValue gr_map(ZxRuntime *r, ZxValue s, int async, const ZxValue *a, size_t n) {
  unsigned mode = async ? (unsigned)gr_uint(r, n ? a[0] : zx_void(), -1, 0x1p32) : 0;
  double offset = n > (size_t)async ? gr_uint(r, a[async], 0, 0x1p53) : 0;
  double size = field(r, s, "size").number;
  double len = n > (size_t)async + 1 && a[async + 1].type != ZX_VOID
                   ? gr_uint(r, a[async + 1], 0, 0x1p53)
                   : size - offset;
  int valid = !gr_dead(r, s) && offset <= size && len <= size - offset &&
              !fmod(offset, 8) && !fmod(len, 4);
  ZxValue map = field(r, s, "mapState");
  if (async) {
    ZxValue p = zx_promise_new(r);
    if (!valid || (mode != 1 && mode != 2) ||
        !(mode & (unsigned)field(r, s, "usage").number) ||
        !zx_same_value(map, zx_utf8(r, "unmapped"))) {
      gpu_validation(r, field(r, s, "deviceState"), "Invalid buffer mapping");
      return zx_promise_reject(
          r, p, dom_error(r, "OperationError", "Invalid buffer mapping"));
    }
    put(r, s, "start", zx_number(offset));
    put(r, s, "end", zx_number(offset + len));
    put(r, s, "mode", zx_number(mode));
    put(r, s, "pending", p);
    put(r, s, "mapState", zx_utf8(r, "pending"));
    ZxValue captures[] = {s, p};
    zx_async_call(r, zx_native_closure(r, gr_finish_map, captures, 2), NULL, 0);
    return p;
  }
  if (!valid || !zx_same_value(map, zx_utf8(r, "mapped")) ||
      offset < field(r, s, "start").number ||
      offset + len > field(r, s, "end").number) {
    dom_exception(r, "OperationError", "Range outside mapped buffer");
  }
  ZxValue ranges = field(r, s, "ranges");
  for (size_t i = 0; i < ranges.heap->length; i += 3) {
    if (offset < ranges.heap->items[i + 1].number &&
        offset + len > ranges.heap->items[i].number) {
      dom_exception(r, "OperationError", "Overlapping mapped ranges");
    }
  }
  ZxValue view = gr_bytes(r, (size_t)len), data = field(r, s, "data");
  if (len) {
    int kind;
    size_t total;
    const unsigned char *src = zx_numeric_elements(data, &kind, &total);
    void *dst = (void *)zx_numeric_elements(view, &kind, &total);
    memcpy(dst, src + (size_t)offset, (size_t)len);
  }
  zx_array_push(r, ranges, zx_number(offset));
  zx_array_push(r, ranges, zx_number(offset + len));
  zx_array_push(r, ranges, view);
  return zx_view_storage(view);
}

static double gr_lod(ZxRuntime *r, ZxValue d, ZxValue s, const char *key, double def) {
  ZxValue v = field(r, d, key);
  double n = v.type == ZX_VOID ? def : webidl_number(r, v).number;
  if (!isfinite(n) || fabs(n) > FLT_MAX) {
    dom_exception(r, "TypeError", "Invalid sampler LOD");
  }
  put(r, s, key, zx_number((float)n));
  return (float)n;
}

static void gr_sampler(ZxRuntime *r, ZxValue d, ZxValue s) {
  const char *keys[] = {"addressModeU", "addressModeV", "addressModeW"};
  for (int i = 0; i < 3; i++) {
    gr_enum(r, d, s, keys[i], "clamp-to-edge", "clamp-to-edge repeat mirror-repeat");
  }
  gr_enum(r, d, s, "compare", NULL,
          "never less equal less-equal greater not-equal greater-equal always");
  double max = gr_lod(r, d, s, "lodMaxClamp", 32),
         min = gr_lod(r, d, s, "lodMinClamp", 0);
  ZxValue mag = gr_enum(r, d, s, "magFilter", "nearest", "nearest linear");
  double aniso = gr_uint(r, field(r, d, "maxAnisotropy"), 1, 65536);
  put(r, s, "maxAnisotropy", zx_number(aniso));
  ZxValue filter = gr_enum(r, d, s, "minFilter", "nearest", "nearest linear");
  ZxValue mip = gr_enum(r, d, s, "mipmapFilter", "nearest", "nearest linear");
  ZxValue linear = zx_utf8(r, "linear");
  if (min < 0 || max < min || !aniso ||
      (aniso > 1 && (!zx_same_value(mag, linear) || !zx_same_value(filter, linear) ||
                     !zx_same_value(mip, linear)))) {
    gr_invalid(r, s, "Invalid sampler LOD or anisotropic filters");
  }
}

/* Mips are tightly packed, then layers, rows, texels and samples. */
static unsigned gr_format(ZxRuntime *r, ZxValue v, char name[64]) {
  member_name(v, name);
  static const char *const formats[] = {
      "r8unorm r8snorm r8uint r8sint stencil8",
      "r16uint r16sint r16float rg8unorm rg8snorm rg8uint rg8sint depth16unorm",
      "r32uint r32sint r32float rg16uint rg16sint rg16float rgba8unorm rgba8unorm-srgb "
      "rgba8snorm rgba8uint rgba8sint bgra8unorm bgra8unorm-srgb rgb10a2uint "
      "rgb10a2unorm rg11b10ufloat rgb9e5ufloat depth24plus depth24plus-stencil8 "
      "depth32float",
      "rg32uint rg32sint rg32float rgba16uint rgba16sint rgba16float "
      "depth32float-stencil8",
      "rgba32uint rgba32sint rgba32float"};
  for (unsigned i = 0; i < 5; i++) {
    if (token_in(formats[i], name)) {
      return 1u << i;
    }
  }
  dom_exception(r, "TypeError", "Unsupported WebGPU texture format");
}

static int gr_compatible(const char *a, const char *b) {
  return !strcmp(a, b) ||
         (token_in("rgba8unorm rgba8unorm-srgb", a) &&
          token_in("rgba8unorm rgba8unorm-srgb", b)) ||
         (token_in("bgra8unorm bgra8unorm-srgb", a) &&
          token_in("bgra8unorm bgra8unorm-srgb", b));
}

static void gr_texture(ZxRuntime *r, ZxValue d, ZxValue s) {
  char dim[64], fmt[64];
  member_name(gr_enum(r, d, s, "dimension", "2d", "1d 2d 3d"), dim);
  int volume = !strcmp(dim, "3d"), line = !strcmp(dim, "1d");
  ZxValue format = zx_text(r, field(r, d, "format"));
  unsigned bpp = gr_format(r, format, fmt);
  put(r, s, "format", format);
  put(r, s, "bytesPerTexel", zx_number(bpp));
  uint32_t levels = gr_member(r, d, s, "mipLevelCount", 1);
  uint32_t samples = gr_member(r, d, s, "sampleCount", 1);
  ZxValue size = field(r, d, "size");
  uint32_t w, h, z;
  if (size.type == ZX_ARRAY) {
    size_t n = size.heap->length;
    if (!n || n > 3) {
      dom_exception(r, "TypeError", "Invalid texture extent");
    }
    w = (uint32_t)gr_uint(r, zx_get(r, size, zx_number(0)), -1, 0x1p32);
    h = n > 1 ? (uint32_t)gr_uint(r, zx_get(r, size, zx_number(1)), -1, 0x1p32) : 1;
    z = n > 2 ? (uint32_t)gr_uint(r, zx_get(r, size, zx_number(2)), -1, 0x1p32) : 1;
    put(r, s, "width", zx_number(w));
    put(r, s, "height", zx_number(h));
    put(r, s, "depthOrArrayLayers", zx_number(z));
  } else {
    if (!webidl_object(size)) {
      dom_exception(r, "TypeError", "Missing texture extent");
    }
    z = gr_member(r, size, s, "depthOrArrayLayers", 1);
    h = gr_member(r, size, s, "height", 1);
    w = gr_member(r, size, s, "width", -1);
  }
  uint32_t usage = gr_member(r, d, s, "usage", -1);
  ZxValue list = field(r, d, "viewFormats"), formats = zx_array(r, NULL, 0);
  put(r, s, "viewFormats", formats);
  int compatible = 1;
  if (list.type != ZX_VOID) {
    if (list.type != ZX_ARRAY) {
      dom_exception(r, "TypeError", "Expected texture view formats");
    }
    for (size_t i = 0; i < list.heap->length; i++) {
      ZxValue v = zx_text(r, zx_get(r, list, zx_number(i)));
      char name[64];
      gr_format(r, v, name);
      compatible &= gr_compatible(fmt, name);
      zx_array_push(r, formats, v);
    }
  }

  int depth = !strncmp(fmt, "depth", 5) || !strcmp(fmt, "stencil8");
  unsigned limit = volume ? 2048 : 8192;
  if (!compatible || !w || !h || !z || w > limit || h > limit ||
      z > (volume ? 2048 : 256) || !levels || levels > 14 || !usage || usage > 31 ||
      (line && (h != 1 || z != 1 || levels != 1 || (usage & 16))) ||
      (depth && (volume || line || (usage & 8))) ||
      (samples != 1 && (samples != 4 || volume || line || z != 1 || levels != 1 ||
                        !(usage & 16) || (usage & 8))) ||
      ((usage & 8) &&
       !token_in("rgba8unorm rgba8snorm rgba8uint rgba8sint rgba16uint rgba16sint "
                 "rgba16float r32uint r32sint r32float rg32uint rg32sint rg32float "
                 "rgba32uint rgba32sint rgba32float",
                 fmt))) {
    gr_invalid(r, s, "Invalid texture size, format, samples or usage");
    return;
  }
  uint64_t bytes = 0;
  for (unsigned i = 0; i < levels; i++) {
    bytes += (uint64_t)w * h * z * bpp * samples;
    if (i + 1 < levels && w == 1 && h == 1 && (!volume || z == 1)) {
      gr_invalid(r, s, "Too many mip levels");
      return;
    }
    if (w > 1) {
      w /= 2;
    }
    if (h > 1) {
      h /= 2;
    }
    if (volume && z > 1) {
      z /= 2;
    }
  }
  if (bytes > 0x10000000) {
    gr_invalid(r, s, "Texture exceeds CPU storage limit");
    return;
  }
  put(r, s, "data", gr_bytes(r, (size_t)bytes));
}

static void gr_view(ZxRuntime *r, ZxValue t, ZxValue d, ZxValue s) {
  put(r, s, "texture", t);
  char dim[64], base[64], aspect[64], fmt[64], original[64];
  member_name(field(r, t, "dimension"), base);
  member_name(field(r, t, "format"), original);
  unsigned layers =
      !strcmp(base, "3d") ? 1 : (unsigned)field(r, t, "depthOrArrayLayers").number;
  unsigned levels = (unsigned)field(r, t, "mipLevelCount").number;
  unsigned usage = (unsigned)field(r, t, "usage").number;
  ZxValue count = field(r, d, "arrayLayerCount");
  double num = count.type == ZX_VOID ? -1 : gr_uint(r, count, -1, 0x1p32);
  member_name(gr_enum(r, d, s, "aspect", "all", "all depth-only stencil-only"), aspect);
  unsigned layer = gr_member(r, d, s, "baseArrayLayer", 0);
  unsigned mip = gr_member(r, d, s, "baseMipLevel", 0);
  member_name(gr_enum(r, d, s, "dimension", layers > 1 ? "2d-array" : base,
                      "1d 2d 2d-array cube cube-array 3d"),
              dim);
  int cube = token_in("cube cube-array", dim),
      array = token_in("2d-array cube-array", dim);
  if (num < 0) {
    num = array ? (layer < layers ? layers - layer : 0) : cube ? 6 : 1;
  }
  put(r, s, "arrayLayerCount", zx_number(num));
  int depth = !strcmp(aspect, "depth-only"), stencil = !strcmp(aspect, "stencil-only");
  const char *expected = original;
  if (stencil) {
    expected = "stencil8";
  }
  if (depth && strstr(original, "-stencil8")) {
    expected = !strncmp(original, "depth24", 7) ? "depth24plus" : "depth32float";
  }
  ZxValue f = field(r, d, "format");
  f = f.type == ZX_VOID ? zx_utf8(r, expected) : zx_text(r, f);
  gr_format(r, f, fmt);
  put(r, s, "format", f);
  unsigned mips = gr_member(r, d, s, "mipLevelCount", mip < levels ? levels - mip : 0);
  unsigned flags = gr_member(r, d, s, "usage", 0);
  if (!flags) {
    put(r, s, "usage", zx_number(usage));
  }
  int allowed = !strcmp(fmt, expected);
  ZxValue formats = field(r, t, "viewFormats");
  if (!depth && !stencil) {
    for (size_t i = 0; i < formats.heap->length; i++) {
      allowed |= zx_same_value(f, formats.heap->items[i]);
    }
  }
  if (gr_dead(r, t) || !allowed || (flags & ~usage) || !num || layer >= layers ||
      num > layers - layer || !mips || mip >= levels || mips > levels - mip ||
      (depth && strncmp(original, "depth", 5)) ||
      (stencil && !strstr(original, "stencil8")) ||
      (!strcmp(base, "2d") ? token_in("1d 3d", dim) : strcmp(base, dim)) ||
      (!array && num != (cube ? 6 : 1)) ||
      (cube &&
       (fmod(num, 6) || field(r, t, "width").number != field(r, t, "height").number)) ||
      (field(r, t, "sampleCount").number > 1 && strcmp(dim, "2d"))) {
    gr_invalid(r, s, "Invalid texture view");
  }
}

static ZxValue gpu_resource_call(ZxRuntime *r, ZxValue state, const char *method,
                                 const ZxValue *args, size_t count) {
  if (!strcmp(method, "destroy") || !strcmp(method, "unmap")) {
    int destroy = !strcmp(method, "destroy");
    if (field(r, state, "mapState").type != ZX_VOID) {
      gr_unmap(r, state, destroy);
    }
    if (destroy) {
      put(r, state, "destroyed", zx_boolean(1));
      put(r, state, "data", zx_void());
    }
    return zx_void();
  }
  if (!strcmp(method, "getMappedRange") || !strcmp(method, "mapAsync")) {
    return gr_map(r, state, !strcmp(method, "mapAsync"), args, count);
  }
  ZxValue d = count ? args[0] : zx_void();
  if (d.type == ZX_VOID || d.type == ZX_NULL) {
    d = own_fields(r);
  }
  if (!webidl_object(d)) {
    dom_exception(r, "TypeError", "Expected WebGPU resource descriptor");
  }
  ZxValue scope = field(r, state, "scope"), device = field(r, state, "deviceState"),
          s = own_fields(r);
  ZxValue live[] = {s, d};
  ZxRoots roots = {r->roots, live, 2};
  r->roots = &roots;
  put(r, s, "scope", scope);
  put(r, s, "deviceState", device);
  ZxValue label = field(r, d, "label");
  put(r, s, "label", label.type == ZX_VOID ? zx_utf8(r, "") : zx_text(r, label));
  const char *type;
  if (!strcmp(method, "createBuffer")) {
    type = "GPUBuffer";
    gr_buffer(r, d, s);
  } else if (!strcmp(method, "createTexture")) {
    type = "GPUTexture";
    gr_texture(r, d, s);
  } else if (!strcmp(method, "createView")) {
    type = "GPUTextureView";
    gr_view(r, state, d, s);
  } else if (!strcmp(method, "createSampler")) {
    type = "GPUSampler";
    gr_sampler(r, d, s);
  } else if (!strcmp(method, "createQuerySet")) {
    type = "GPUQuerySet";
    unsigned n = gr_member(r, d, s, "count", -1);
    ZxValue kind = gr_enum(r, d, s, "type", "", "occlusion timestamp");
    if (!n || n > 4096 ||
        (zx_same_value(kind, zx_utf8(r, "timestamp")) &&
         !zx_truth(field(r, device, "timestamp-query")))) {
      gr_invalid(r, s, "Invalid query count or unavailable query type");
    } else {
      put(r, s, "data", gr_bytes(r, n * 8));
    }
  } else {
    dom_exception(r, "NotSupportedError", "Unsupported WebGPU resource operation");
  }
  ZxValue result = gpu_new(r, scope, type, s);
  r->roots = roots.parent;
  return result;
}
#endif
