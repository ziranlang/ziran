#ifndef ZIRAN_DOM_GPU_EXTERNAL_H
#define ZIRAN_DOM_GPU_EXTERNAL_H

/* Source origins are two-dimensional. Destination origins and mips share
 * the texture copy layout used by writeTexture and command encoders. */
static void ge_origin(ZxRuntime *r, ZxValue v, unsigned xy[2]) {
  if (v.type == ZX_ARRAY) {
    if (v.heap->length > 2) {
      dom_exception(r, "TypeError", "Expected two-dimensional source origin");
    }
    for (unsigned i = 0; i < 2; i++) {
      xy[i] =
          i < v.heap->length ? gr_uint(r, zx_get(r, v, zx_number(i)), 0, 0x1p32) : 0;
    }
  } else if (webidl_object(v)) {
    xy[0] = gr_uint(r, field(r, v, "x"), 0, 0x1p32);
    xy[1] = gr_uint(r, field(r, v, "y"), 0, 0x1p32);
  } else if (v.type != ZX_VOID && v.type != ZX_NULL) {
    dom_exception(r, "TypeError", "Invalid source origin");
  }
}

/* Canvas storage is premultiplied native ARGB or floating RGBA. Convert to
 * straight sRGB before transforming primaries or applying destination alpha. */
static void ge_canvas_pixel(Canvas *c, const unsigned char *row, unsigned x,
                            double rgba[4]) {
  if (c->pending_opaque) {
    return;
  }
  if (c->floating) {
    const float *pixel = (const float *)row + x * (c->opaque ? 3 : 4);
    rgba[3] = c->opaque ? 1 : pixel[3];
    if (rgba[3]) {
      for (int i = 0; i < 3; i++) {
        rgba[i] = pixel[i] / rgba[3];
      }
    }
  } else {
    uint32_t pixel = ((const uint32_t *)row)[x];
    unsigned alpha = c->opaque ? 255 : pixel >> 24;
    rgba[3] = alpha / 255.;
    if (alpha) {
      for (int i = 0; i < 3; i++) {
        rgba[i] = ((pixel >> (16 - 8 * i)) & 255) / (double)alpha;
      }
    }
  }
}

/* Keep the private frame record, so closing the source expires this texture
 * without invalidating clones that share the same packed pixel storage. */
static ZxValue gpu_import_frame(ZxRuntime *r, ZxValue device, ZxValue d) {
  if (!webidl_object(d)) {
    dom_exception(r, "TypeError", "Expected external texture descriptor");
  }
  ZxValue s = own_fields(r);
  ZxRoots roots = {r->roots, &s, 1};
  r->roots = &roots;
  put(r, s, "deviceState", device);
  ZxValue label = field(r, d, "label");
  put(r, s, "label", label.type == ZX_VOID ? zx_utf8(r, "") : zx_text(r, label));
  gr_enum(r, d, s, "colorSpace", "srgb", "srgb display-p3");
  ZxValue keys[] = {field(r, d, "source"),
                    host_state(r).heap->items[HOST_VIDEO_FRAME_KEY]};
  ZxValue frame = zx_call(r, zx_builtin(r, ZX_BUILTIN_STATE_GET), keys, 2);
  if (frame.type != ZX_ARRAY) {
    dom_exception(r, "TypeError", "Expected a VideoFrame");
  }
  put(r, s, "frame", frame);
  if (frame.heap->items[VF_BYTES].type == ZX_VOID || gr_dead(r, s)) {
    gr_invalid(r, s, "External texture source unavailable");
  }
  ZxValue result = gpu_new(r, field(r, device, "scope"), "GPUExternalTexture", s);
  r->roots = roots.parent;
  return result;
}

static ZxValue gpu_external_call(ZxRuntime *r, ZxValue state, const ZxValue *args,
                                 size_t count) {
  if (count < 3 || !webidl_object(args[0]) || !webidl_object(args[1])) {
    dom_exception(r, "TypeError",
                  "Expected external image copy descriptors and extent");
  }
  ZxValue device = field(r, state, "deviceState");
  int flip = zx_truth(field(r, args[0], "flipY"));
  unsigned origin[2] = {0}, extent[3];
  ge_origin(r, field(r, args[0], "origin"), origin);
  ZxValue source = field(r, args[0], "source");
  ZxValue keep[] = {source, zx_void()};
  ZxRoots roots = {r->roots, keep, 2};
  r->roots = &roots;
  GpuEndpoint dst = {0};
  gc_texture(r, args[1], &dst);
  keep[1] = dst.resource;
  ZxValue space = field(r, args[1], "colorSpace");
  space = space.type == ZX_VOID ? zx_utf8(r, "srgb") : zx_text(r, space);
  PixelFormat output = {.p3 = zx_same_value(space, zx_utf8(r, "display-p3"))};
  if (!output.p3 && !zx_same_value(space, zx_utf8(r, "srgb"))) {
    dom_exception(r, "TypeError", "Invalid destination color space");
  }
  int premultiply = zx_truth(field(r, args[1], "premultipliedAlpha"));
  gc_vector(r, args[2], extent, 1);
  Canvas *canvas = canvas_source(r, source);
  unsigned width, height;
  const unsigned char *pixels = NULL;
  size_t pitch = 0;
  PixelFormat input = {0};
  if (canvas) {
    if (canvas->lost || !canvas->surface) {
      dom_exception(r, "InvalidStateError", "Canvas is unavailable");
    }
    width = canvas->width;
    height = canvas->height;
  } else {
    if (zx_userdata_data(source, &canvas_class)) {
      dom_exception(r, "InvalidStateError", "Canvas source is closed");
    }
    if (source.type != ZX_OBJECT ||
        !zx_same_value(
            zx_call(r, zx_builtin(r, ZX_BUILTIN_GET_PROTOTYPE_OF), &source, 1),
            class_prototype(r, class_fields(r), "ImageData"))) {
      dom_exception(r, "TypeError", "Expected canvas or ImageData");
    }
    width = gr_uint(r, field(r, source, "width"), -1, 32768);
    height = gr_uint(r, field(r, source, "height"), -1, 32768);
    input = pixel_format(r, source);
    ZxValue data = field(r, source, "data");
    size_t size = 0;
    int kind = 0;
    pixels = zx_numeric_elements(data, &kind, &size);
    if (!pixels || kind != (input.floating ? ZX_TA_F16 : ZX_TA_CLAMPED) ||
        size != (size_t)width * height * 4 ||
        !zx_buffer_attached(zx_view_storage(data))) {
      dom_exception(r, "InvalidStateError", "Invalid ImageData storage");
    }
    pitch = width * (input.floating ? 8 : 4);
  }
  if (origin[0] > width || extent[0] > width - origin[0] || origin[1] > height ||
      extent[1] > height - origin[1] || extent[2] > 1) {
    dom_exception(r, "OperationError", "External copy exceeds source bounds");
  }
  if (!gc_region(r, &dst, extent, device, 2) ||
      !gc_usage(r, dst.resource, device, 16) ||
      !zx_same_value(field(r, dst.resource, "dimension"), zx_utf8(r, "2d")) ||
      !token_in("r8unorm r16float r32float rg8unorm rg16float rg32float rgba8unorm "
                "rgba8unorm-srgb bgra8unorm bgra8unorm-srgb rgb10a2unorm rgba16float "
                "rgba32float",
                dst.format)) {
    gpu_validation(r, device, "Invalid external image destination");
  } else if (extent[0] && extent[1] && extent[2]) {
    if (canvas) {
      raster.surface_flush(canvas->surface);
      pixels = raster.image_surface_get_data(canvas->surface);
      pitch = raster.image_surface_get_stride(canvas->surface);
    }
    size_t capacity;
    unsigned char *out =
        codec_bytes(r, field(r, dst.resource, "data"), &capacity) + dst.offset;
    /* External image copies already contain encoded color values. Avoid the
     * additional sRGB encoding applied to render clear colors. */
    char *suffix = strstr(dst.format, "-srgb");
    if (suffix) {
      *suffix = 0;
    }
    for (unsigned y = 0; y < extent[1]; y++) {
      unsigned sy = origin[1] + (flip ? extent[1] - 1 - y : y);
      const unsigned char *row = pixels + sy * pitch;
      for (unsigned x = 0; x < extent[0]; x++) {
        double rgba[4] = {0};
        unsigned sx = origin[0] + x;
        if (canvas) {
          ge_canvas_pixel(canvas, row, sx, rgba);
        } else {
          for (int i = 0; i < 4; i++) {
            unsigned index = 4 * sx + i;
            rgba[i] = input.floating ? ziran_unpack_float(row + index * 2, 2)
                                     : row[index] / 255.;
          }
          convert_pixels(rgba, input, 1);
        }
        convert_pixels(rgba, output, 0);
        if (premultiply) {
          for (int i = 0; i < 3; i++) {
            rgba[i] *= rgba[3];
          }
        }
        gp_pack(out + y * dst.row + x * dst.bpp, dst.format, dst.bpp, rgba);
      }
    }
  }
  r->roots = roots.parent;
  return zx_void();
}
#endif
