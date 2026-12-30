#ifndef ZIRAN_DOM_GPU_RENDER_H
#define ZIRAN_DOM_GPU_RENDER_H
#include "../../../modules/bytes/ieee754.h"
#include <float.h>

/* Render records share the first two resource slots with copies, including
 * load-only attachments, so submit validates their lifetime before any writes. */
static void gpu_render_execute(ZxRuntime *r, ZxValue *v) {
  size_t n, stride;
  unsigned char *data =
      codec_bytes(r, field(r, v[0], "data"), &n) + (size_t)v[2].number;
  unsigned char *pixel = codec_bytes(r, v[5], &stride);
  size_t bytes = v[4].number;
  unsigned mask = v[6].number;
  if (mask) {
    if (mask == ((1u << stride) - 1)) {
      memcpy(data, pixel, stride);
      for (size_t i = stride; i < bytes; i *= 2) {
        memcpy(data + i, data, bytes - i < i ? bytes - i : i);
      }
    } else {
      for (size_t i = 0; i < bytes; i += stride) {
        for (unsigned j = 0; j < stride; j++) {
          if (mask & (1u << j)) {
            data[i + j] = pixel[j];
          }
        }
      }
    }
  }
  if (v[1].type != ZX_VOID) {
    /* A draw-free multisample texture starts zeroed and can only be cleared
     * uniformly. All four samples are identical, including on a later load. */
    unsigned char *dst =
        codec_bytes(r, field(r, v[1], "data"), &n) + (size_t)v[3].number;
    for (size_t i = 0; i < bytes; i += 4 * stride) {
      memcpy(dst + i / 4, data + i, stride);
    }
  }
  if (zx_truth(v[7])) {
    memset(data, 0, bytes);
  }
}

typedef struct {
  ZxValue state, device, commands;
  unsigned width, height, samples, cost;
} GpuRender;

static double gp_number(ZxRuntime *r, ZxValue v, int single) {
  double n = webidl_number(r, v).number;
  if (!isfinite(n) || (single && fabs(n) > FLT_MAX)) {
    dom_exception(r, "TypeError", "Expected finite render value");
  }
  return single ? (float)n : n;
}

static void gp_color(ZxRuntime *r, ZxValue value, double c[4]) {
  const char *keys[] = {"r", "g", "b", "a"};
  if (value.type == ZX_ARRAY) {
    if (value.heap->length != 4) {
      dom_exception(r, "TypeError", "Expected four color components");
    }
    for (int i = 0; i < 4; i++) {
      c[i] = gp_number(r, zx_get(r, value, zx_number(i)), 0);
    }
  } else {
    if (!webidl_object(value)) {
      dom_exception(r, "TypeError", "Expected GPUColor");
    }
    for (int i = 3; i >= 0; i--) {
      c[i] = gp_number(r, field(r, value, keys[i]), 0);
    }
  }
}

static unsigned gp_norm(double x, unsigned max) {
  return (unsigned)nearbyint(fmin(1, fmax(0, x)) * max);
}

static void gp_bytes(unsigned char *dst, unsigned x, unsigned n) {
  for (unsigned j = 0; j < n; j++) {
    dst[j] = (unsigned char)(x >> (8 * j));
  }
}

static unsigned gp_integer(double x, unsigned bits, int sign) {
  double limit = ldexp(1, bits - sign);
  return (unsigned)(int64_t)fmin(limit - 1, fmax(sign ? -limit : 0, x));
}

static void gp_pack(unsigned char *dst, const char *fmt, unsigned stride, double c[4]) {
  if (!strncmp(fmt, "rgb10a2", 7)) {
    unsigned word = 0;
    for (int i = 0; i < 4; i++) {
      unsigned bits = i == 3 ? 2 : 10;
      word |= (strstr(fmt, "uint") ? gp_integer(c[i], bits, 0)
                                   : gp_norm(c[i], (1u << bits) - 1))
              << (10 * i);
    }
    gp_bytes(dst, word, 4);
    return;
  }
  unsigned channels = !strncmp(fmt, "rgba", 4) || fmt[0] == 'b' ? 4
                      : fmt[1] == 'g'                           ? 2
                                                                : 1;
  unsigned size = stride / channels;
  for (unsigned i = 0; i < channels; i++, dst += size) {
    double x = c[fmt[0] == 'b' && i < 3 ? 2 - i : i];
    if (strstr(fmt, "float")) {
      ziran_pack_float(dst, x, size);
    } else if (strstr(fmt, "unorm")) {
      if (i < 3 && strstr(fmt, "srgb")) {
        x = x <= 0.0031308 ? 12.92 * x : 1.055 * pow(x, 1.0 / 2.4) - 0.055;
      }
      *dst = gp_norm(x, 255);
    } else {
      gp_bytes(dst, gp_integer(x, 8 * size, strstr(fmt, "sint") != NULL), size);
    }
  }
}

/* Reuse the copy layout with one whole sample group as a texel. */
static int gp_target(ZxRuntime *r, GpuRender *p, ZxValue view, ZxValue slice,
                     int resolve, GpuEndpoint *out) {
  ZxValue t = field(r, view, "texture");
  char original[64];
  member_name(field(r, t, "format"), original);
  int volume = zx_same_value(field(r, view, "dimension"), zx_utf8(r, "3d"));
  out->xyz[2] = slice.type == ZX_VOID ? field(r, view, "baseArrayLayer").number
                                      : gr_uint(r, slice, -1, 0x1p32);
  if (!gc_usage(r, view, p->device, 16) || !gc_usage(r, t, p->device, 16) ||
      field(r, view, "arrayLayerCount").number != 1 ||
      field(r, view, "mipLevelCount").number != 1 ||
      volume != (slice.type != ZX_VOID) ||
      (strstr(original, "-stencil8") &&
       !zx_same_value(field(r, view, "aspect"), zx_utf8(r, "all")))) {
    return 0;
  }
  out->resource = t;
  out->mip = field(r, view, "baseMipLevel").number;
  member_name(field(r, view, "format"), out->format);
  unsigned samples = field(r, t, "sampleCount").number;
  out->bpp = field(r, t, "bytesPerTexel").number * samples;
  unsigned extent[] = {1, 1, 1};
  if (!gc_location(r, out, extent)) {
    return 0;
  }
  unsigned w = out->row / out->bpp, h = out->layer / out->row;
  if (!p->width) {
    p->width = w;
    p->height = h;
    p->samples = samples;
  }
  if (w != p->width || h != p->height ||
      (resolve ? samples != 1 || p->samples != 4 : samples != p->samples)) {
    return 0;
  }
  for (size_t i = 0; i < p->commands.heap->length; i++) {
    ZxValue *v = p->commands.heap->items[i].heap->items;
    for (int j = 0; j < 2; j++) {
      if (zx_same_value(t, v[j]) && out->offset == v[j + 2].number) {
        return 0;
      }
    }
  }
  return 1;
}

static int gp_op(ZxRuntime *r, ZxValue d, const char *key, const char *first,
                 const char *second) {
  ZxValue v = field(r, d, key);
  if (v.type == ZX_VOID) {
    return -1;
  }
  v = zx_text(r, v);
  if (zx_same_value(v, zx_utf8(r, first))) {
    return 1;
  }
  if (zx_same_value(v, zx_utf8(r, second))) {
    return 0;
  }
  dom_exception(r, "TypeError", "Invalid render attachment operation");
}

static int gp_depth(ZxRuntime *r, ZxValue state, ZxValue d, const char *fmt,
                    unsigned char *pixel, unsigned *mask) {
  int depth = !strncmp(fmt, "depth", 5), stencil = strstr(fmt, "stencil") != NULL;
  if (!depth && !stencil) {
    return 0;
  }
  ZxValue value = field(r, d, "depthClearValue");
  double z = value.type == ZX_VOID ? 0 : gp_number(r, value, 1);
  int dl = gp_op(r, d, "depthLoadOp", "clear", "load"),
      dr = zx_truth(field(r, d, "depthReadOnly")),
      ds = gp_op(r, d, "depthStoreOp", "discard", "store");
  unsigned s = gr_uint(r, field(r, d, "stencilClearValue"), 0, 0x1p32);
  int sl = gp_op(r, d, "stencilLoadOp", "clear", "load"),
      sr = zx_truth(field(r, d, "stencilReadOnly")),
      ss = gp_op(r, d, "stencilStoreOp", "discard", "store");
  put(r, state, "depthReadOnly", zx_boolean(dr));
  put(r, state, "stencilReadOnly", zx_boolean(sr));
  if ((depth && !dr) != (dl >= 0) || (depth && !dr) != (ds >= 0) ||
      (stencil && !sr) != (sl >= 0) || (stencil && !sr) != (ss >= 0) ||
      (dl == 1 && (value.type == ZX_VOID || z < 0 || z > 1))) {
    return 0;
  }
  unsigned size = !depth ? 0 : fmt[5] == '1' ? 2 : fmt[5] == '2' ? 3 : 4;
  if (dl == 1 || ds == 1) {
    *mask = (1u << size) - 1;
    if (!ds) {
      if (size == 4) {
        ziran_pack_float(pixel, z, 4);
      } else {
        gp_bytes(pixel, gp_norm(z, (1u << (8 * size)) - 1), size);
      }
    }
  }
  if (sl == 1 || ss == 1) {
    *mask |= 1u << size;
    pixel[size] = ss ? 0 : s;
  }
  return 1;
}

static int gp_attachment(ZxRuntime *r, GpuRender *p, ZxValue d, int depth) {
  if (!webidl_object(d)) {
    dom_exception(r, "TypeError", "Expected render attachment");
  }
  GpuEndpoint a = {0}, b = {.resource = zx_void()};
  ZxValue view = gc_require(r, field(r, d, "view"), "GPUTextureView");
  if (!gp_target(r, p, view, depth ? zx_void() : field(r, d, "depthSlice"), 0, &a)) {
    return 0;
  }
  unsigned stride = a.bpp / p->samples, mask = 0;
  unsigned char pixel[16] = {0};
  int discard = 0;
  if (depth) {
    put(r, p->state, "depthStencilFormat", field(r, view, "format"));
    if (!gp_depth(r, p->state, d, a.format, pixel, &mask)) {
      return 0;
    }
  } else {
    zx_array_push(r, field(r, p->state, "formats"), field(r, view, "format"));
    ZxValue surface[] = {a.resource, zx_number(a.offset), zx_number(p->width),
                         zx_number(p->height)};
    put(r, p->state, "target", zx_array(r, surface, 4));
    double c[4] = {0};
    ZxValue clear = field(r, d, "clearValue");
    if (clear.type != ZX_VOID) {
      gp_color(r, clear, c);
    }
    int load = gp_op(r, d, "loadOp", "clear", "load");
    discard = gp_op(r, d, "storeOp", "discard", "store");
    if (load < 0 || discard < 0) {
      dom_exception(r, "TypeError", "Missing color attachment operation");
    }
    const char *fmt = a.format;
    if (strstr(fmt, "depth") || strstr(fmt, "stencil") || strstr(fmt, "snorm") ||
        strstr(fmt, "ufloat")) {
      return 0;
    }
    unsigned cost = strstr(fmt, "8unorm") && stride == 4 ? 8 : stride;
    unsigned align = strstr(fmt, "32") || !strncmp(fmt, "rgb10", 5) ? 4
                     : strstr(fmt, "16")                            ? 2
                                                                    : 1;
    p->cost = (p->cost + align - 1) / align * align + cost;
    if (p->cost > 32) {
      return 0;
    }
    if (load) {
      gp_pack(pixel, fmt, stride, c);
      mask = (1u << stride) - 1;
    }
    ZxValue target = field(r, d, "resolveTarget");
    if (target.type != ZX_VOID) {
      if (!gp_target(r, p, gc_require(r, target, "GPUTextureView"), zx_void(), 1, &b) ||
          strcmp(fmt, b.format) || strstr(fmt, "int") || strstr(fmt, "32float")) {
        return 0;
      }
    }
  }
  ZxValue pattern = gr_bytes(r, stride);
  size_t n;
  memcpy(codec_bytes(r, pattern, &n), pixel, stride);
  ZxValue values[] = {a.resource,          b.resource,         zx_number(a.offset),
                      zx_number(b.offset), zx_number(a.layer), pattern,
                      zx_number(mask),     zx_boolean(discard)};
  zx_array_push(r, p->commands, zx_array(r, values, 8));
  return 1;
}

static ZxValue gp_begin(ZxRuntime *r, ZxValue encoder, ZxValue d) {
  if (!webidl_object(d)) {
    dom_exception(r, "TypeError", "Expected render pass descriptor");
  }
  GpuRender p = {.state = own_fields(r), .device = field(r, encoder, "deviceState")};
  ZxRoots roots = {r->roots, &p.state, 1};
  r->roots = &roots;
  put(r, p.state, "deviceState", p.device);
  p.commands = zx_array(r, NULL, 0);
  put(r, p.state, "commands", p.commands);
  ZxValue label = field(r, d, "label");
  put(r, p.state, "label", label.type == ZX_VOID ? zx_utf8(r, "") : zx_text(r, label));
  ZxValue colors = field(r, d, "colorAttachments");
  if (colors.type != ZX_ARRAY) {
    dom_exception(r, "TypeError", "Expected color attachments");
  }
  put(r, p.state, "formats", zx_array(r, NULL, 0));
  put(r, p.state, "colors", colors);
  size_t count = colors.heap->length;
  int valid = count <= 8;
  for (size_t i = 0; i < count && i < 8; i++) {
    ZxValue color = zx_get(r, colors, zx_number(i));
    if (color.type != ZX_NULL && color.type != ZX_VOID) {
      valid &= gp_attachment(r, &p, color, 0);
    } else {
      zx_array_push(r, field(r, p.state, "formats"), zx_null());
    }
  }
  ZxValue depth = field(r, d, "depthStencilAttachment");
  if (depth.type != ZX_VOID) {
    valid &= gp_attachment(r, &p, depth, 1);
  }
  put(r, p.state, "maxDrawCount",
      zx_number(gr_uint(r, field(r, d, "maxDrawCount"), 50000000, 0x1p53)));
  ZxValue q = field(r, d, "occlusionQuerySet");
  if (q.type != ZX_VOID) {
    ZxValue query = gc_require(r, q, "GPUQuerySet");
    valid &= !gr_dead(r, query) &&
             zx_same_value(field(r, query, "deviceState"), p.device) &&
             zx_same_value(field(r, query, "type"), zx_utf8(r, "occlusion"));
    put(r, p.state, "query", query);
    put(r, p.state, "used", gr_bytes(r, 4096));
    GpuEndpoint ref = {.resource = query};
    gc_record(r, p.state, ref, ref, 0, 0, 0);
  }
  valid &= gpu_pass_timing(r, p.state, d);
  put(r, p.state, "colors", zx_void());
  put(r, p.state, "sampleCount", zx_number(p.samples));
  put(r, p.state, "width", zx_number(p.width));
  put(r, p.state, "height", zx_number(p.height));
  if (zx_truth(field(r, encoder, "finished")) ||
      zx_truth(field(r, encoder, "locked"))) {
    gr_invalid(r, encoder, "Command encoder unavailable");
    put(r, p.state, "finished", zx_boolean(1));
  } else {
    put(r, encoder, "locked", zx_boolean(1));
    put(r, p.state, "encoder", encoder);
    if (!valid || !p.width) {
      put(r, encoder, "invalid", zx_boolean(1));
    }
  }
  ZxValue result =
      gpu_new(r, field(r, encoder, "scope"), "GPURenderPassEncoder", p.state);
  r->roots = roots.parent;
  return result;
}

static ZxValue gpu_render_call(ZxRuntime *r, ZxValue state, const char *method,
                               const ZxValue *args, size_t count) {
  if (!strcmp(method, "beginRenderPass")) {
    return gp_begin(r, state, count ? args[0] : zx_void());
  }
  ZxValue encoder = field(r, state, "encoder");
  if (zx_truth(field(r, state, "finished")) ||
      zx_truth(field(r, encoder, "finished"))) {
    gpu_validation(r, field(r, state, "deviceState"), "Render pass already finished");
    return zx_void();
  }
  int valid = 1;
  if (!strcmp(method, "end")) {
    valid = !gr_dead(r, state) && !zx_truth(field(r, state, "groups")) &&
            !zx_truth(field(r, state, "active"));
    put(r, state, "finished", zx_boolean(1));
    put(r, encoder, "locked", zx_boolean(0));
    gpu_append_pass(r, encoder, state);
  } else if (token_in("pushDebugGroup popDebugGroup insertDebugMarker", method)) {
    return gpu_command_call(r, state, method, args, count);
  } else if (!strcmp(method, "setViewport") || !strcmp(method, "setScissorRect")) {
    int viewport = !strcmp(method, "setViewport");
    unsigned n = viewport ? 6 : 4;
    if (count < n) {
      dom_exception(r, "TypeError", "Missing render bounds");
    }
    double v[6];
    for (unsigned i = 0; i < n; i++) {
      v[i] = viewport ? gp_number(r, args[i], 1) : gr_uint(r, args[i], -1, 0x1p32);
    }
    valid = v[0] >= 0 && v[1] >= 0 && v[2] >= 0 && v[3] >= 0 &&
            v[0] + v[2] <= field(r, state, "width").number &&
            v[1] + v[3] <= field(r, state, "height").number &&
            (!viewport || (v[4] >= 0 && v[4] <= v[5] && v[5] <= 1));
    if (valid) {
      ZxValue coords[6];
      for (unsigned i = 0; i < n; i++) {
        coords[i] = zx_number(v[i]);
      }
      put(r, state, viewport ? "viewport" : "scissor", zx_array(r, coords, n));
    }
  } else if (!strcmp(method, "setBlendConstant")) {
    double c[4];
    gp_color(r, count ? args[0] : zx_void(), c);
  } else if (!strcmp(method, "setStencilReference")) {
    (void)gr_uint(r, count ? args[0] : zx_void(), -1, 0x1p32);
  } else if (!strcmp(method, "beginOcclusionQuery")) {
    unsigned index = gr_uint(r, count ? args[0] : zx_void(), -1, 0x1p32);
    ZxValue q = field(r, state, "query");
    valid = q.type != ZX_VOID && !gr_dead(r, q) &&
            !zx_truth(field(r, state, "active")) && index < field(r, q, "count").number;
    if (valid) {
      size_t n;
      unsigned char *used = codec_bytes(r, field(r, state, "used"), &n);
      valid = index < n && !used[index];
      if (valid) {
        used[index] = 1;
        put(r, state, "active", zx_boolean(1));
      }
    }
  } else if (!strcmp(method, "endOcclusionQuery")) {
    valid = zx_truth(field(r, state, "active"));
    put(r, state, "active", zx_boolean(0));
  } else {
    dom_exception(r, "NotSupportedError", "Unsupported render command");
  }
  if (!valid) {
    put(r, encoder, "invalid", zx_boolean(1));
  }
  return zx_void();
}
#endif
