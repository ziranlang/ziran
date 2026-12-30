#ifndef ZIRAN_DOM_GPU_DRAW_H
#define ZIRAN_DOM_GPU_DRAW_H

/* Triangle rasterization for a single unorm color attachment, constant
 * fragment output and float vertex attributes. Unsupported state is rejected
 * at recording time. Buffer contents are fetched only on queue submission. */
typedef struct {
  double x, y, z;
} GpuPoint;

static double draw_edge(GpuPoint a, GpuPoint b, double x, double y) {
  return (b.x - a.x) * (y - a.y) - (b.y - a.y) * (x - a.x);
}

static int draw_inside(GpuPoint a, GpuPoint b, double x, double y) {
  double edge = draw_edge(a, b, x, y);
  return edge > 0 || (edge == 0 && (b.y < a.y || (a.y == b.y && b.x > a.x)));
}

static uint32_t draw_uint(const unsigned char *data, unsigned width) {
  uint32_t value = 0;
  for (unsigned i = 0; i < width; i++) {
    value |= (uint32_t)data[i] << (8 * i);
  }
  return value;
}

typedef struct {
  unsigned char *pixels;
  unsigned width, height, mask;
  unsigned char color[4];
  double left, top, right, bottom;
  int clockwise, front, back;
} GpuRaster;

static void draw_triangle(GpuRaster *out, GpuPoint a, GpuPoint b, GpuPoint c) {
  double area = draw_edge(a, b, c.x, c.y);
  if (!isfinite(area) || area == 0) {
    return;
  }
  int front = (area > 0) == out->clockwise;
  if (front ? out->front : out->back) {
    return;
  }
  if (area < 0) {
    GpuPoint swap = b;
    b = c;
    c = swap;
    area = -area;
  }
  double left = fmax(out->left, floor(fmin(a.x, fmin(b.x, c.x))));
  double top = fmax(out->top, floor(fmin(a.y, fmin(b.y, c.y))));
  double right = fmin(out->right, ceil(fmax(a.x, fmax(b.x, c.x))));
  double bottom = fmin(out->bottom, ceil(fmax(a.y, fmax(b.y, c.y))));
  if (left >= right || top >= bottom) {
    return;
  }
  for (unsigned row = (unsigned)top; row < bottom; row++) {
    double y = row + 0.5;
    for (unsigned col = (unsigned)left; col < right; col++) {
      double x = col + 0.5;
      if (!draw_inside(a, b, x, y) || !draw_inside(b, c, x, y) ||
          !draw_inside(c, a, x, y)) {
        continue;
      }
      double z = (a.z * draw_edge(b, c, x, y) + b.z * draw_edge(c, a, x, y) +
                  c.z * draw_edge(a, b, x, y)) /
                 area;
      if (!(z >= 0 && z <= 1)) {
        continue;
      }
      unsigned char *pixel = out->pixels + 4 * ((size_t)row * out->width + col);
      for (unsigned i = 0; i < 4; i++) {
        if (out->mask & (1u << i)) {
          pixel[i] = out->color[i];
        }
      }
    }
  }
}

static int draw_layout(ZxRuntime *r, ZxValue state, ZxValue p) {
  if (gr_dead(r, p) ||
      !zx_same_value(field(r, p, "deviceState"), field(r, state, "deviceState"))) {
    return 0;
  }
  ZxValue vs = field(r, p, "vertex"), fs = field(r, p, "fragment"),
          prim = field(r, p, "primitive"), ms = field(r, p, "multisample");
  if (fs.type != ZX_OBJECT || field(r, p, "depthStencil").type != ZX_VOID ||
      field(r, state, "depthStencilFormat").type != ZX_VOID ||
      field(r, state, "sampleCount").number != 1 || field(r, ms, "count").number != 1 ||
      (!gb_is(r, prim, "topology", "triangle-list") &&
       !gb_is(r, prim, "topology", "triangle-strip"))) {
    return 0;
  }
  ZxValue formats = field(r, state, "formats"), targets = field(r, fs, "targets"),
          buffers = field(r, vs, "buffers");
  if (formats.heap->length != 1 || targets.heap->length != 1 ||
      buffers.type != ZX_ARRAY || buffers.heap->length != 1) {
    return 0;
  }
  ZxValue t = targets.heap->items[0], layout = buffers.heap->items[0];
  if (t.type != ZX_OBJECT ||
      !zx_same_value(formats.heap->items[0], field(r, t, "format")) ||
      (!gb_is(r, t, "format", "rgba8unorm") && !gb_is(r, t, "format", "bgra8unorm")) ||
      field(r, t, "blend").type != ZX_VOID || layout.type != ZX_OBJECT ||
      !gb_is(r, layout, "stepMode", "vertex")) {
    return 0;
  }
  ZxValue inputs = field(r, field(r, vs, "entry"), "inputs"),
          fragInputs = field(r, field(r, fs, "entry"), "inputs");
  if (inputs.type != ZX_ARRAY || inputs.heap->length != 1 ||
      field(r, inputs.heap->items[0], "location").number < 0 ||
      fragInputs.type != ZX_ARRAY || fragInputs.heap->length) {
    return 0;
  }
  ZxValue attrs = field(r, layout, "attributes");
  if (attrs.heap->length != 1) {
    return 0;
  }
  ZxValue attr = attrs.heap->items[0];
  return gb_is(r, attr, "format", "float32x2") ||
         gb_is(r, attr, "format", "float32x3") || gb_is(r, attr, "format", "float32x4");
}

static ZxValue gpu_draw_call(ZxRuntime *r, ZxValue s, const char *method,
                             const ZxValue *args, size_t n) {
  int indexed = strstr(method, "Indexed") != NULL,
      indirect = strstr(method, "Indirect") != NULL;
  if (n < (indirect ? 2u : 1u)) {
    dom_exception(r, "TypeError", "Missing drawing arguments");
  }
  ZxValue device = field(r, s, "deviceState"), params = own_fields(r);
  ZxRoots roots = {r->roots, &params, 1};
  r->roots = &roots;
  int valid = 1;
  ZxValue buffer = zx_void();
  if (!strcmp(method, "setPipeline")) {
    ZxValue p = gc_require(r, args[0], "GPURenderPipeline");
    valid = !gr_dead(r, p) && zx_same_value(field(r, p, "deviceState"), device);
    put(r, s, "pipeline", p);
  } else {
    if (indirect) {
      buffer = gc_require(r, args[0], "GPUBuffer");
      uint64_t offset = gr_uint(r, args[1], -1, 0x1p53);
      valid = gc_usage(r, buffer, device, 256) && offset % 4 == 0 &&
              offset + (indexed ? 20 : 16) <= field(r, buffer, "size").number;
      put(r, params, "offset", zx_number(offset));
    } else {
      ZxValue values[5];
      for (unsigned i = 0; i < (indexed ? 5u : 4u); i++) {
        ZxValue v = n > i ? args[i] : zx_void();
        if (i == 3 && indexed) {
          double base = v.type == ZX_VOID ? 0 : trunc(webidl_number(r, v).number);
          if (!isfinite(base) || base < INT32_MIN || base > INT32_MAX) {
            dom_exception(r, "TypeError", "Invalid base vertex");
          }
          values[i] = zx_number(base);
        } else {
          values[i] = zx_number(gr_uint(r, v, i == 0 ? -1 : i == 1 ? 1 : 0, 0x1p32));
        }
      }
      put(r, params, "values", zx_array(r, values, indexed ? 5 : 4));
    }
    ZxValue p = field(r, s, "pipeline"), vertex = field(r, s, "vertexBuffer"),
            index = indexed ? field(r, s, "indexBuffer") : zx_void();
    valid &= p.type == ZX_OBJECT && draw_layout(r, s, p) && vertex.type == ZX_ARRAY &&
             (!indexed || index.type == ZX_ARRAY);
    if (valid && indexed &&
        gb_is(r, field(r, p, "primitive"), "topology", "triangle-strip")) {
      valid = gb_is(r, field(r, p, "primitive"), "stripIndexFormat",
                    index.heap->items[3].number == 2 ? "uint16" : "uint32");
    }
    if (valid) {
      put(r, params, "pipeline", p);
      put(r, params, "vertex", vertex);
      put(r, params, "index", index);
      ZxValue cmd[] = {vertex.heap->items[0], buffer, params, field(r, s, "viewport"),
                       field(r, s, "scissor")};
      if (!zx_truth(field(r, s, "finished"))) {
        zx_array_push(r, field(r, s, "commands"), zx_array(r, cmd, 5));
      }
    }
  }
  if (zx_truth(field(r, s, "finished"))) {
    gpu_validation(r, device, "Render encoder already finished");
  } else if (!valid) {
    put(r, s, "invalid", zx_boolean(1));
  }
  r->roots = roots.parent;
  return zx_void();
}

/* The pass supplies the target and current viewport at replay. Bundle draw
 * records can be reused on a different compatible attachment. */
static void gpu_draw_execute(ZxRuntime *r, ZxValue *v) {
  ZxValue params = v[2], target = v[5], p = field(r, params, "pipeline"),
          vertex = field(r, params, "vertex"), index = field(r, params, "index"),
          vs = field(r, p, "vertex"), fs = field(r, p, "fragment"),
          prim = field(r, p, "primitive");
  ZxValue color = field(r, fs, "targets").heap->items[0],
          layout = field(r, vs, "buffers").heap->items[0],
          attr = field(r, layout, "attributes").heap->items[0];
  ZxValue entry = field(r, vs, "entry"), constants = field(r, vs, "constants");
  size_t size;
  int indexed = index.type == ZX_ARRAY,
      strip = gb_is(r, prim, "topology", "triangle-strip");
  unsigned args[5] = {0};
  if (v[1].type != ZX_VOID) {
    const unsigned char *indirect = codec_bytes(r, field(r, v[1], "data"), &size) +
                                    (size_t)field(r, params, "offset").number;
    for (int i = 0; i < 4 + indexed; i++) {
      args[i] = draw_uint(indirect + 4 * i, 4);
    }
    if (args[3 + indexed]) {
      return; // indirect-first-instance is not enabled.
    }
  } else {
    ZxValue values = field(r, params, "values");
    for (int i = 0; i < 4 + indexed; i++) {
      args[i] = (uint32_t)(int64_t)values.heap->items[i].number;
    }
  }
  if (!args[1] || args[0] < 3) {
    return;
  }
  const unsigned char *data = codec_bytes(r, field(r, v[0], "data"), &size) +
                              (size_t)vertex.heap->items[1].number;
  uint64_t stride = field(r, layout, "arrayStride").number,
           offset = field(r, attr, "offset").number,
           bytes = vertex.heap->items[2].number;
  unsigned components = gb_is(r, attr, "format", "float32x2")   ? 2
                        : gb_is(r, attr, "format", "float32x3") ? 3
                                                                : 4;
  if (bytes < offset + 4 * components) {
    return;
  }
  uint64_t max_vertex = stride ? (bytes - offset - 4 * components) / stride : 0;
  if (!stride) {
    return; // identical positions form degenerate triangles.
  }
  const unsigned char *indices = NULL;
  unsigned width = 0;
  if (indexed) {
    width = index.heap->items[3].number;
    if (((uint64_t)args[2] + args[0]) * width > index.heap->items[2].number) {
      return;
    }
    indices = codec_bytes(r, field(r, index.heap->items[0], "data"), &size) +
              (size_t)index.heap->items[1].number;
  } else if ((uint64_t)args[2] + args[0] > max_vertex + 1) {
    return;
  }
  double rgba[4];
  if (!gpu_shader_eval(r, field(r, fs, "entry"), field(r, fs, "constants"), NULL,
                       rgba)) {
    return;
  }
  GpuRaster out = {.width = target.heap->items[2].number,
                   .height = target.heap->items[3].number,
                   .mask = field(r, color, "writeMask").number,
                   .clockwise = gb_is(r, prim, "frontFace", "cw"),
                   .front = gb_is(r, prim, "cullMode", "front"),
                   .back = gb_is(r, prim, "cullMode", "back")};
  out.pixels = codec_bytes(r, field(r, target.heap->items[0], "data"), &size) +
               (size_t)target.heap->items[1].number;
  if (!(1u & (unsigned)field(r, field(r, p, "multisample"), "mask").number)) {
    return;
  }
  int bgra = gb_is(r, color, "format", "bgra8unorm");
  if (bgra) {
    out.mask = (out.mask & 10) | ((out.mask & 1) << 2) | ((out.mask & 4) >> 2);
  }
  gp_pack(out.color, bgra ? "bgra8unorm" : "rgba8unorm", 4, rgba);
  double viewport[] = {0, 0, out.width, out.height};
  out.right = out.width;
  out.bottom = out.height;
  if (v[3].type == ZX_ARRAY) {
    for (int i = 0; i < 4; i++) {
      viewport[i] = v[3].heap->items[i].number;
    }
  }
  if (v[4].type == ZX_ARRAY) {
    ZxValue *sc = v[4].heap->items;
    out.left = sc[0].number;
    out.top = sc[1].number;
    out.right = fmin(out.width, out.left + sc[2].number);
    out.bottom = fmin(out.height, out.top + sc[3].number);
  }
  GpuPoint points[3];
  unsigned count = 0;
  for (unsigned i = 0; i < args[0]; i++) {
    uint64_t k = (uint64_t)args[2] + i;
    if (indexed) {
      uint32_t raw = draw_uint(indices + k * width, width);
      if (strip && raw == (width == 2 ? UINT16_MAX : UINT32_MAX)) {
        count = 0;
        continue;
      }
      k = (uint64_t)((int64_t)raw + (int32_t)args[3]);
    }
    double inputs[1][4] = {{0}}, clip[4];
    if (k <= max_vertex) {
      for (unsigned j = 0; j < components; j++) {
        inputs[0][j] = ziran_unpack_float(data + k * stride + offset + 4 * j, 4);
      }
    }
    if (!gpu_shader_eval(r, entry, constants, inputs, clip)) {
      return;
    }
    GpuPoint point = {NAN, NAN, NAN};
    if (clip[3] > 0) {
      point.x = viewport[0] + (1 + clip[0] / clip[3]) * viewport[2] / 2;
      point.y = viewport[1] + (1 - clip[1] / clip[3]) * viewport[3] / 2;
      point.z = clip[2] / clip[3];
    }
    points[count % 3] = point;
    count++;
    if (count < 3) {
      continue;
    }
    unsigned first = count % 3, second = (count + 1) % 3;
    if (strip && !(count & 1)) {
      unsigned swap = first;
      first = second;
      second = swap;
    }
    draw_triangle(&out, points[first], points[second], points[(count + 2) % 3]);
    if (!strip) {
      count = 0;
    }
  }
}
#endif
