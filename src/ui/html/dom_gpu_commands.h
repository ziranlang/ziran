#ifndef ZIRAN_DOM_GPU_COMMANDS_H
#define ZIRAN_DOM_GPU_COMMANDS_H

/* CPU commands retain resource states and snapshot coordinates, never pointers
 * or caller-owned dictionaries. A queue validates the whole batch first. */
typedef struct {
  ZxValue resource;
  uint64_t offset, row, layer;
  unsigned xyz[3], mip, bpp;
  char format[64], aspect[64];
} GpuEndpoint;

static ZxValue gc_require(ZxRuntime *r, ZxValue value, const char *type) {
  ZxValue s = gpu_state(r, value, type);
  if (s.type == ZX_VOID) {
    dom_exception(r, "TypeError", "Incorrect WebGPU resource type");
  }
  return s;
}

static int gc_usage(ZxRuntime *r, ZxValue s, ZxValue device, unsigned usage) {
  return zx_same_value(field(r, s, "deviceState"), device) && !gr_dead(r, s) &&
         ((unsigned)field(r, s, "usage").number & usage) != 0;
}

static int gc_available(ZxRuntime *r, ZxValue s) {
  if (s.type == ZX_VOID) {
    return 1;
  }
  ZxValue map = field(r, s, "mapState");
  return !gr_dead(r, s) &&
         (map.type == ZX_VOID || zx_same_value(map, zx_utf8(r, "unmapped")));
}

static void gc_vector(ZxRuntime *r, ZxValue v, unsigned out[3], int extent) {
  const char *keys[] = {"x", "y", "z", "width", "height", "depthOrArrayLayers"};
  if (v.type == ZX_ARRAY) {
    size_t n = v.heap->length;
    if (n > 3 || (extent && !n)) {
      dom_exception(r, "TypeError", "Invalid GPU vector length");
    }
    for (unsigned i = 0; i < 3; i++) {
      out[i] = i < n ? (unsigned)gr_uint(r, zx_get(r, v, zx_number(i)), -1, 0x1p32)
                     : (unsigned)extent;
    }
  } else if (webidl_object(v)) {
    for (int i = 0; i < 3; i++) {
      int j = extent ? 2 - i : i;
      out[j] = (unsigned)gr_uint(r, field(r, v, keys[3 * extent + j]),
                                 extent && !j ? -1 : extent, 0x1p32);
    }
  } else if (extent || (v.type != ZX_VOID && v.type != ZX_NULL)) {
    dom_exception(r, "TypeError", "Expected GPU vector");
  }
}

static void gc_texture(ZxRuntime *r, ZxValue d, GpuEndpoint *p) {
  ZxValue aspect = field(r, d, "aspect");
  member_name(aspect.type == ZX_VOID ? zx_utf8(r, "all") : zx_text(r, aspect),
              p->aspect);
  if (!*p->aspect || strchr(p->aspect, ' ') ||
      !token_in("all depth-only stencil-only", p->aspect)) {
    dom_exception(r, "TypeError", "Invalid texture aspect");
  }
  p->mip = (unsigned)gr_uint(r, field(r, d, "mipLevel"), 0, 0x1p32);
  gc_vector(r, field(r, d, "origin"), p->xyz, 0);
  p->resource = gc_require(r, field(r, d, "texture"), "GPUTexture");
  member_name(field(r, p->resource, "format"), p->format);
  p->bpp = (unsigned)field(r, p->resource, "bytesPerTexel").number;
}

static int gc_location(ZxRuntime *r, GpuEndpoint *p, unsigned extent[3]) {
  ZxValue s = p->resource;
  unsigned dims[] = {(unsigned)field(r, s, "width").number,
                     (unsigned)field(r, s, "height").number,
                     (unsigned)field(r, s, "depthOrArrayLayers").number};
  int volume = zx_same_value(field(r, s, "dimension"), zx_utf8(r, "3d"));
  for (unsigned i = 0; i < p->mip; i++) {
    p->offset += (uint64_t)dims[0] * dims[1] * dims[2] * p->bpp;
    for (int j = 0; j < 2 + volume; j++) {
      if (dims[j] > 1) {
        dims[j] /= 2;
      }
    }
  }
  for (unsigned j = 0; j < 3; j++) {
    if (p->xyz[j] > dims[j] || extent[j] > dims[j] - p->xyz[j]) {
      return 0;
    }
  }
  p->row = dims[0] * p->bpp;
  p->layer = p->row * dims[1];
  p->offset += p->xyz[2] * p->layer + p->xyz[1] * p->row + p->xyz[0] * p->bpp;
  return 1;
}

static int gc_region(ZxRuntime *r, GpuEndpoint *p, unsigned extent[3], ZxValue device,
                     unsigned usage) {
  ZxValue s = p->resource;
  if (!gc_usage(r, s, device, usage) || p->mip >= field(r, s, "mipLevelCount").number ||
      field(r, s, "sampleCount").number != 1 || !p->bpp) {
    return 0;
  }
  if (!gc_location(r, p, extent)) {
    return 0;
  }
  if (strstr(p->format, "depth") || strstr(p->format, "stencil")) {
    if (extent[0] * p->bpp != p->row || extent[1] * p->row != p->layer) {
      return 0;
    }
    if (!strcmp(p->aspect, "depth-only")) {
      return !strncmp(p->format, "depth", 5) && !strstr(p->format, "stencil");
    }
    if (!strcmp(p->aspect, "stencil-only")) {
      return !strcmp(p->format, "stencil8");
    }
  }
  return !strcmp(p->aspect, "all");
}

static void gc_layout(ZxRuntime *r, ZxValue d, GpuEndpoint *p, int upload) {
  ZxValue row = field(r, d, "bytesPerRow");
  p->row = row.type == ZX_VOID ? UINT64_MAX : (uint64_t)gr_uint(r, row, 0, 0x1p32);
  p->offset = (uint64_t)gr_uint(r, field(r, d, "offset"), 0, 0x1p53);
  ZxValue rows = field(r, d, "rowsPerImage");
  p->layer = rows.type == ZX_VOID ? UINT64_MAX : (uint64_t)gr_uint(r, rows, 0, 0x1p32);
  if (!upload) {
    p->resource = gc_require(r, field(r, d, "buffer"), "GPUBuffer");
  }
}

/* Subtract each stride from available capacity before multiplying again. */
static int gc_span(GpuEndpoint *p, uint64_t capacity, unsigned extent[3], unsigned bpp,
                   int upload) {
  uint64_t bytes = (uint64_t)extent[0] * bpp;
  if (p->offset > capacity || (!upload && p->offset % bpp)) {
    return 0;
  }
  if (p->row == UINT64_MAX) {
    if (extent[1] > 1 || extent[2] > 1) {
      return 0;
    }
    p->row = bytes;
  } else if (p->row < bytes || (!upload && p->row % 256)) {
    return 0;
  }
  if (p->layer == UINT64_MAX) {
    if (extent[2] > 1) {
      return 0;
    }
    p->layer = extent[1];
  } else if (p->layer < extent[1]) {
    return 0;
  }
  p->layer *= p->row;
  if (!extent[2]) {
    return 1;
  }
  capacity -= p->offset;
  if (p->layer && extent[2] - 1 > capacity / p->layer) {
    return 0;
  }
  capacity -= (extent[2] - 1) * p->layer;
  return !extent[1] || (extent[1] - 1) * p->row + bytes <= capacity;
}

static void gc_transfer(unsigned char *dst, const unsigned char *src, GpuEndpoint a,
                        GpuEndpoint b, size_t bytes, unsigned rows, unsigned layers) {
  if (!bytes || !rows || !layers) {
    return;
  }
  for (unsigned z = 0; z < layers; z++) {
    for (unsigned y = 0; y < rows; y++) {
      unsigned char *out = dst + b.offset + z * b.layer + y * b.row;
      if (src) {
        memcpy(out, src + a.offset + z * a.layer + y * a.row, bytes);
      } else {
        memset(out, 0, bytes);
      }
    }
  }
}

static void gc_record(ZxRuntime *r, ZxValue s, GpuEndpoint a, GpuEndpoint b,
                      uint64_t bytes, unsigned rows, unsigned layers) {
  /* Descriptor getters may have finished the encoder during conversion. */
  if (zx_truth(field(r, s, "finished"))) {
    gpu_validation(r, field(r, s, "deviceState"), "Command encoder already finished");
    return;
  }
  if (zx_truth(field(r, s, "locked"))) {
    put(r, s, "invalid", zx_boolean(1));
    return;
  }
  ZxValue fields[] = {a.resource,       b.resource,         zx_number(a.offset),
                      zx_number(a.row), zx_number(a.layer), zx_number(b.offset),
                      zx_number(b.row), zx_number(b.layer), zx_number(bytes),
                      zx_number(rows),  zx_number(layers)};
  zx_array_push(r, field(r, s, "commands"), zx_array(r, fields, 11));
}

static void gpu_render_execute(ZxRuntime *r, ZxValue *v);
static void gpu_dispatch_execute(ZxRuntime *, ZxValue *);
static void gpu_draw_execute(ZxRuntime *, ZxValue *);
static int gpu_dispatch_available(ZxRuntime *, ZxValue *);

static void gc_execute(ZxRuntime *r, ZxValue cmd) {
  ZxValue *v = cmd.heap->items;
  if (cmd.heap->length == 7) {
    gpu_draw_execute(r, v);
    return;
  }
  if (cmd.heap->length == 6) {
    gpu_dispatch_execute(r, v);
    return;
  }
  if (cmd.heap->length == 3) {
    size_t length;
    unsigned char *data = codec_bytes(r, field(r, v[0], "data"), &length);
    size_t offset = 8 * (size_t)v[2].number;
    uint64_t ns = (uint64_t)(monotonic_ms() * 1000000.0);
    for (unsigned i = 0; i < 8; i++) {
      data[offset + i] = (unsigned char)(ns >> (8 * i));
    }
    return;
  }
  if (cmd.heap->length == 8) {
    gpu_render_execute(r, v);
    return;
  }
  GpuEndpoint a = {.resource = v[0],
                   .offset = v[2].number,
                   .row = v[3].number,
                   .layer = v[4].number};
  GpuEndpoint b = {.resource = v[1],
                   .offset = v[5].number,
                   .row = v[6].number,
                   .layer = v[7].number};
  size_t n;
  unsigned char *dst = codec_bytes(r, field(r, b.resource, "data"), &n);
  const unsigned char *src = a.resource.type == ZX_VOID
                                 ? NULL
                                 : codec_bytes(r, field(r, a.resource, "data"), &n);
  gc_transfer(dst, src, a, b, v[8].number, v[9].number, v[10].number);
}

static void gc_submit(ZxRuntime *r, ZxValue device, ZxValue list) {
  if (list.type != ZX_ARRAY) {
    dom_exception(r, "TypeError", "Expected command buffer sequence");
  }
  ZxValue batch = zx_array(r, NULL, 0);
  ZxRoots roots = {r->roots, &batch, 1};
  r->roots = &roots;
  for (size_t i = 0; i < list.heap->length; i++) {
    zx_array_push(r, batch,
                  gc_require(r, zx_get(r, list, zx_number(i)), "GPUCommandBuffer"));
  }
  int valid = !zx_truth(field(r, device, "destroyed"));
  for (size_t i = 0; i < batch.heap->length; i++) {
    ZxValue s = batch.heap->items[i], commands = field(r, s, "commands");
    valid &= zx_same_value(device, field(r, s, "deviceState")) && !gr_dead(r, s) &&
             !zx_truth(field(r, s, "submitted"));
    put(r, s, "submitted", zx_boolean(1));
    for (size_t j = 0; valid && j < commands.heap->length; j++) {
      ZxValue *v = commands.heap->items[j].heap->items;
      valid = commands.heap->items[j].heap->length == 6
                  ? gpu_dispatch_available(r, v)
                  : gc_available(r, v[0]) && gc_available(r, v[1]);
    }
  }
  for (size_t i = 0; i < batch.heap->length; i++) {
    ZxValue s = batch.heap->items[i], commands = field(r, s, "commands");
    for (size_t j = 0; valid && j < commands.heap->length; j++) {
      gc_execute(r, commands.heap->items[j]);
    }
    put(r, s, "commands", zx_void());
  }
  if (!valid) {
    gpu_validation(r, device, "Invalid command submission or unavailable resource");
  }
  r->roots = roots.parent;
}

static void gc_write_buffer(ZxRuntime *r, ZxValue device, const ZxValue *args,
                            size_t count) {
  ZxValue s = gc_require(r, args[0], "GPUBuffer");
  uint64_t offset = gr_uint(r, args[1], -1, 0x1p53);
  uint64_t start = count > 3 ? gr_uint(r, args[3], 0, 0x1p53) : 0;
  int rest = count < 5 || args[4].type == ZX_VOID;
  uint64_t units = rest ? 0 : gr_uint(r, args[4], 0, 0x1p53);
  int kind = 0;
  size_t n = 0, total;
  zx_numeric_elements(args[2], &kind, &n);
  size_t width = zx_typed_bytes(kind);
  if (!width) {
    width = 1;
  }
  ZxValue view = codec_view(r, args[2], 1);
  const unsigned char *src = codec_bytes(r, view, &total);
  if (start > total / width || units > total / width - start) {
    dom_exception(r, "OperationError", "Invalid source range");
  }
  size_t bytes = rest ? total - start * width : units * width;
  if (bytes % 4) {
    dom_exception(r, "OperationError", "Write length must be a multiple of four");
  }
  if (!gc_usage(r, s, device, 8) || !gc_available(r, s) || offset % 4 ||
      offset + bytes > field(r, s, "size").number) {
    gpu_validation(r, device, "Invalid writeBuffer destination");
    return;
  }
  if (bytes) {
    memcpy(codec_bytes(r, field(r, s, "data"), &n) + offset, src + start * width,
           bytes);
  }
}

static int gc_copy_texture(ZxRuntime *r, ZxValue state, const char *method,
                           const ZxValue *args) {
  ZxValue device = field(r, state, "deviceState");
  int upload = !strcmp(method, "writeTexture"),
      fromBuffer = !strcmp(method, "copyBufferToTexture"),
      toBuffer = !strcmp(method, "copyTextureToBuffer");
  GpuEndpoint a = {0}, b = {0};
  unsigned extent[3];
  if (upload) {
    gc_texture(r, args[0], &b);
    gc_layout(r, args[2], &a, 1);
  } else {
    if (fromBuffer) {
      gc_layout(r, args[0], &a, 0);
    } else {
      gc_texture(r, args[0], &a);
    }
    if (toBuffer) {
      gc_layout(r, args[1], &b, 0);
    } else {
      gc_texture(r, args[1], &b);
    }
  }
  gc_vector(r, args[upload ? 3 : 2], extent, 1);
  unsigned bpp = toBuffer ? a.bpp : b.bpp;
  if (!upload && !fromBuffer && !gc_region(r, &a, extent, device, 1)) {
    return 0;
  }
  if (!toBuffer && !gc_region(r, &b, extent, device, 2)) {
    return 0;
  }
  size_t bytes = extent[0] * bpp;
  if (upload || fromBuffer || toBuffer) {
    GpuEndpoint *tex = toBuffer ? &a : &b, *buf = toBuffer ? &b : &a;
    if (strstr(tex->format, "depth24plus") || strstr(tex->format, "-stencil8") ||
        (!toBuffer && !strcmp(tex->format, "depth32float"))) {
      return 0;
    }
    if (upload) {
      ZxValue view = codec_view(r, args[1], 1);
      size_t total;
      const unsigned char *src = codec_bytes(r, view, &total);
      if (!gc_span(&a, total, extent, bpp, 1)) {
        return 0;
      }
      gc_transfer(codec_bytes(r, field(r, b.resource, "data"), &total), src, a, b,
                  bytes, extent[1], extent[2]);
      return 1;
    }
    if (!gc_usage(r, buf->resource, device, toBuffer ? 8 : 4) ||
        !gc_span(buf, field(r, buf->resource, "size").number, extent, bpp, 0)) {
      return 0;
    }
  } else {
    if (!gr_compatible(a.format, b.format) || strcmp(a.aspect, b.aspect)) {
      return 0;
    }
    if (zx_same_value(a.resource, b.resource) && a.mip == b.mip &&
        (zx_same_value(field(r, a.resource, "dimension"), zx_utf8(r, "3d")) ||
         (a.xyz[2] < b.xyz[2] + extent[2] && b.xyz[2] < a.xyz[2] + extent[2]))) {
      return 0;
    }
  }
  gc_record(r, state, a, b, bytes, extent[1], extent[2]);
  return 1;
}

static int gc_copy_buffer(ZxRuntime *r, ZxValue state, const char *method,
                          const ZxValue *args, size_t count) {
  ZxValue device = field(r, state, "deviceState");
  GpuEndpoint a = {.resource = zx_void()}, b = {0};
  uint64_t bytes;
  int resolve = !strcmp(method, "resolveQuerySet");
  if (resolve) {
    a.resource = gc_require(r, args[0], "GPUQuerySet");
    a.offset = 8 * (uint64_t)gr_uint(r, args[1], -1, 0x1p32);
    bytes = 8 * (uint64_t)gr_uint(r, args[2], -1, 0x1p32);
    b.resource = gc_require(r, args[3], "GPUBuffer");
    b.offset = gr_uint(r, args[4], -1, 0x1p53);
    if (!zx_same_value(field(r, a.resource, "deviceState"), device) ||
        gr_dead(r, a.resource) ||
        a.offset + bytes > 8 * field(r, a.resource, "count").number || b.offset % 256) {
      return 0;
    }
  } else if (!strcmp(method, "clearBuffer")) {
    b.resource = gc_require(r, args[0], "GPUBuffer");
    b.offset = count > 1 ? gr_uint(r, args[1], 0, 0x1p53) : 0;
    uint64_t capacity = field(r, b.resource, "size").number;
    bytes = count > 2 && args[2].type != ZX_VOID ? gr_uint(r, args[2], 0, 0x1p53)
                                                 : capacity - b.offset;
    if (b.offset > capacity) {
      return 0;
    }
  } else {
    int simple = count < 4;
    a.resource = gc_require(r, args[0], "GPUBuffer");
    a.offset = simple ? 0 : gr_uint(r, args[1], -1, 0x1p53);
    b.resource = gc_require(r, args[simple ? 1 : 2], "GPUBuffer");
    b.offset = simple ? 0 : gr_uint(r, args[3], -1, 0x1p53);
    size_t index = simple ? 2 : 4;
    uint64_t capacity = field(r, a.resource, "size").number;
    bytes = count > index && args[index].type != ZX_VOID
                ? gr_uint(r, args[index], 0, 0x1p53)
                : capacity - a.offset;
    if (!gc_usage(r, a.resource, device, 4) || zx_same_value(a.resource, b.resource) ||
        a.offset % 4 || a.offset > capacity || bytes > capacity - a.offset) {
      return 0;
    }
  }
  if (!gc_usage(r, b.resource, device, resolve ? 512 : 8) || b.offset % 4 ||
      bytes % 4 || b.offset + bytes > field(r, b.resource, "size").number) {
    return 0;
  }
  gc_record(r, state, a, b, bytes, 1, 1);
  return 1;
}

static ZxValue gpu_command_call(ZxRuntime *r, ZxValue state, const char *method,
                                const ZxValue *args, size_t count) {
  ZxValue device = field(r, state, "deviceState"), scope = field(r, state, "scope");
  int finish = !strcmp(method, "finish");
  if (finish || !strcmp(method, "createCommandEncoder")) {
    ZxValue d = count ? args[0] : zx_void(), label = zx_void();
    if (d.type != ZX_VOID && d.type != ZX_NULL) {
      if (!webidl_object(d)) {
        dom_exception(r, "TypeError", "Expected command descriptor");
      }
      label = field(r, d, "label");
    }
    label = label.type == ZX_VOID ? zx_utf8(r, "") : zx_text(r, label);
    ZxValue s = own_fields(r);
    ZxRoots roots = {r->roots, &s, 1};
    r->roots = &roots;
    put(r, s, "label", label);
    put(r, s, "deviceState", device);
    if (finish) {
      int invalid = gr_dead(r, state) || zx_truth(field(r, state, "locked")) ||
                    zx_truth(field(r, state, "finished")) ||
                    zx_truth(field(r, state, "groups"));
      put(r, s, "commands", field(r, state, "commands"));
      put(r, state, "commands", zx_void());
      put(r, state, "finished", zx_boolean(1));
      if (invalid) {
        gr_invalid(r, s, "Invalid command encoder at finish");
      }
    } else {
      put(r, s, "commands", zx_array(r, NULL, 0));
    }
    ZxValue result =
        gpu_new(r, scope, finish ? "GPUCommandBuffer" : "GPUCommandEncoder", s);
    r->roots = roots.parent;
    return result;
  }
  if (!strcmp(method, "onSubmittedWorkDone")) {
    return zx_promise_resolve(r, zx_promise_new(r), zx_void());
  }
  if (!count && strcmp(method, "popDebugGroup")) {
    dom_exception(r, "TypeError", "Missing command argument");
  }
  if (!strcmp(method, "submit")) {
    gc_submit(r, device, args[0]);
  } else if (!strcmp(method, "writeBuffer")) {
    if (count < 3) {
      dom_exception(r, "TypeError", "Missing buffer data");
    }
    gc_write_buffer(r, device, args, count);
  } else if (!strcmp(method, "writeTexture")) {
    if (count < 4) {
      dom_exception(r, "TypeError", "Missing texture data");
    }
    if (!gc_copy_texture(r, state, method, args)) {
      gpu_validation(r, device, "Invalid texture write");
    }
  } else if (zx_truth(field(r, state, "finished"))) {
    gpu_validation(r, device, "Command encoder already finished");
  } else if (zx_truth(field(r, state, "locked"))) {
    put(r, state, "invalid", zx_boolean(1));
  } else if (!strcmp(method, "pushDebugGroup") ||
             !strcmp(method, "insertDebugMarker") || !strcmp(method, "popDebugGroup")) {
    int pop = !strcmp(method, "popDebugGroup");
    if (!pop) {
      (void)zx_text(r, args[0]);
    }
    ZxValue groups = field(r, state, "groups");
    double depth = groups.type == ZX_VOID ? 0 : groups.number;
    if (pop && !depth) {
      put(r, state, "invalid", zx_boolean(1));
    } else if (strcmp(method, "insertDebugMarker")) {
      put(r, state, "groups", zx_number(depth + (pop ? -1 : 1)));
    }
  } else {
    int valid;
    if (!strcmp(method, "clearBuffer") || !strcmp(method, "resolveQuerySet") ||
        !strcmp(method, "copyBufferToBuffer")) {
      if (count < (!strcmp(method, "resolveQuerySet") ? 5u
                   : !strcmp(method, "clearBuffer")   ? 1u
                                                      : 2u)) {
        dom_exception(r, "TypeError", "Missing buffer arguments");
      }
      valid = gc_copy_buffer(r, state, method, args, count);
    } else if (!strcmp(method, "copyBufferToTexture") ||
               !strcmp(method, "copyTextureToBuffer") ||
               !strcmp(method, "copyTextureToTexture")) {
      if (count < 3) {
        dom_exception(r, "TypeError", "Missing texture arguments");
      }
      valid = gc_copy_texture(r, state, method, args);
    } else {
      dom_exception(r, "NotSupportedError", "Unsupported GPU command");
    }
    if (!valid) {
      put(r, state, "invalid", zx_boolean(1));
    }
  }
  return zx_void();
}

#include "dom_gpu_timing.h"
#include "dom_gpu_render.h"

#endif
