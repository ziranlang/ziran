/* Slice-5 image capture for the Windows host: rasters decode synchronously
 * through WIC (PNG, JPEG, GIF, BMP, TIFF, ICO; WebP when the system codec is
 * installed) and SVG rasters through a Direct2D software render target over a
 * WIC bitmap. Decoded pixels are premultiplied RGBA, the layout the shared
 * GPU scene expects; WIC hands over premultiplied BGRA, so only the red and
 * blue channels swap. The scene captures at scale 1 (device pixels, like the
 * X11 host), so SVG rasters size to the layout box directly. */
#include "images.h"
#include "../../ui/svg.h"
#define COBJMACROS
#include <initguid.h>
#include <windows.h>
#include <wincodec.h>
#include <d2d1.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

void layout_image_measure_host(int (*measure)(const AppImage *, int *, int *));

enum { IMAGE_BYTES = 64 << 20, SVG_ENTRIES = 256 };

typedef struct {
  const unsigned char *bytes;
  size_t length;
  int resource, edge, failed;
  unsigned used;
  GpuImage *image;
} Bitmap;

typedef struct {
  uint64_t hash, used;
  int width, height;
  float scale;
  GpuImage *image;
} SvgRaster;

static struct {
  IWICImagingFactory *factory;
  ID2D1Factory *d2d;
  Bitmap *bitmaps;
  size_t bitmap_count, bitmap_capacity, bitmap_bytes;
  SvgRaster *svgs;
  size_t svg_count, svg_capacity;
  uint64_t bitmap_clock, svg_clock;
} images;

static void evict(size_t bytes) {
  while (images.bitmap_bytes + bytes > IMAGE_BYTES) {
    size_t oldest = images.bitmap_count;
    for (size_t i = 0; i < images.bitmap_count; i++) {
      if (!images.bitmaps[i].failed &&
          (oldest == images.bitmap_count ||
           images.bitmaps[i].used < images.bitmaps[oldest].used)) {
        oldest = i;
      }
    }
    if (oldest == images.bitmap_count) {
      return;
    }
    Bitmap *b = &images.bitmaps[oldest];
    if (b->image) {
      images.bitmap_bytes -=
          (size_t)gpu_image_width(b->image) * gpu_image_height(b->image) * 4;
      gpu_image_release(b->image);
    }
    *b = images.bitmaps[--images.bitmap_count];
  }
}

static GpuImage *decode_pixels(const unsigned char *bytes, size_t length, int edge,
                               int *width, int *height, int *failed) {
  *width = *height = 0;
  if (!images.factory || length < 4) {
    return NULL;
  }
  HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, length);
  if (!memory) {
    return NULL;
  }
  void *data = GlobalLock(memory);
  if (!data) {
    GlobalFree(memory);
    return NULL;
  }
  memcpy(data, bytes, length);
  GlobalUnlock(memory);
  IStream *stream = NULL;
  if (FAILED(CreateStreamOnHGlobal(memory, TRUE, &stream))) {
    GlobalFree(memory);
    return NULL;
  }
  IWICBitmapDecoder *decoder = NULL;
  HRESULT result = IWICImagingFactory_CreateDecoderFromStream(
      images.factory, stream, NULL, WICDecodeMetadataCacheOnDemand, &decoder);
  IStream_Release(stream);
  if (FAILED(result)) {
    *failed = 1;
    return NULL;
  }
  IWICBitmapFrameDecode *frame = NULL;
  if (FAILED(IWICBitmapDecoder_GetFrame(decoder, 0, &frame))) {
    IWICBitmapDecoder_Release(decoder);
    *failed = 1;
    return NULL;
  }
  UINT width_u = 0, height_u = 0;
  IWICBitmapFrameDecode_GetSize(frame, &width_u, &height_u);
  int source_w = width_u > 16384 ? 16384 : (int)width_u;
  int source_h = height_u > 16384 ? 16384 : (int)height_u;
  int longest = source_w > source_h ? source_w : source_h;
  /* The encoded dimensions stay in natural_w even when the edge clamp
   * downsamples, because crops key on the original pixel grid. */
  int scaled_w = source_w, scaled_h = source_h;
  if (edge > 0 && longest > edge) {
    scaled_w = source_w * edge / longest;
    scaled_h = source_h * edge / longest;
    scaled_w = scaled_w < 1 ? 1 : scaled_w;
    scaled_h = scaled_h < 1 ? 1 : scaled_h;
  }
  IUnknown *source = NULL;
  if (scaled_w != source_w || scaled_h != source_h) {
    IWICBitmapScaler *scaler = NULL;
    if (SUCCEEDED(IWICImagingFactory_CreateBitmapScaler(images.factory, &scaler)) &&
        SUCCEEDED(IWICBitmapScaler_Initialize(scaler, (IWICBitmapSource *)frame,
                                              scaled_w, scaled_h,
                                              WICBitmapInterpolationModeFant))) {
      source = (IUnknown *)scaler;
    } else if (scaler) {
      IWICBitmapScaler_Release(scaler);
    }
  }
  if (!source) {
    source = (IUnknown *)frame;
    IUnknown_AddRef(source);
  }
  IWICFormatConverter *converter = NULL;
  GpuImage *image = NULL;
  if (SUCCEEDED(IWICImagingFactory_CreateFormatConverter(images.factory, &converter)) &&
      SUCCEEDED(IWICFormatConverter_Initialize(
          converter, (IWICBitmapSource *)source, &GUID_WICPixelFormat32bppPBGRA,
          WICBitmapDitherTypeNone, NULL, 0.0, WICBitmapPaletteTypeCustom))) {
    size_t stride = (size_t)scaled_w * 4;
    unsigned char *rgba = malloc(stride * scaled_h);
    if (rgba) {
      WICRect all = {0, 0, scaled_w, scaled_h};
      if (SUCCEEDED(IWICFormatConverter_CopyPixels(converter, &all, (UINT)stride,
                                                   (UINT)(stride * scaled_h), rgba))) {
        for (size_t i = 0; i < stride * scaled_h; i += 4) {
          unsigned char blue = rgba[i];
          rgba[i] = rgba[i + 2];
          rgba[i + 2] = blue;
        }
        image = gpu_image_create(&(GpuPixels){rgba, scaled_w, scaled_h, stride, 0});
        if (image) {
          *width = scaled_w;
          *height = scaled_h;
        }
      }
      free(rgba);
    }
  }
  if (converter) {
    IWICFormatConverter_Release(converter);
  }
  IUnknown_Release(source);
  IWICBitmapFrameDecode_Release(frame);
  IWICBitmapDecoder_Release(decoder);
  if (!image) {
    *failed = 1;
  }
  return image;
}

static int measure(const AppImage *image, int *width, int *height) {
  int failed = 0;
  GpuImage *pixels =
      decode_pixels(image->bytes, image->length, 0, width, height, &failed);
  if (pixels) {
    gpu_image_release(pixels);
    return 1;
  }
  return 0;
}

static GpuImage *raw_rgba(const AppImage *loaded) {
  if (loaded->length < 8) {
    return NULL;
  }
  const unsigned char *p = loaded->bytes;
  unsigned width = p[0] | p[1] << 8 | p[2] << 16 | (unsigned)p[3] << 24;
  unsigned height = p[4] | p[5] << 8 | p[6] << 16 | (unsigned)p[7] << 24;
  if (!width || !height || width > 16384 || height > 16384 ||
      loaded->length - 8 != (size_t)width * height * 4) {
    return NULL;
  }
  unsigned char *rgba = malloc((size_t)width * height * 4);
  if (!rgba) {
    return NULL;
  }
  for (size_t i = 0; i < (size_t)width * height * 4; i += 4) {
    unsigned alpha = p[8 + i + 3];
    rgba[i] = (unsigned char)((p[8 + i] * alpha + 127) / 255);
    rgba[i + 1] = (unsigned char)((p[8 + i + 1] * alpha + 127) / 255);
    rgba[i + 2] = (unsigned char)((p[8 + i + 2] * alpha + 127) / 255);
    rgba[i + 3] = (unsigned char)alpha;
  }
  GpuImage *image = gpu_image_create(
      &(GpuPixels){rgba, (int)width, (int)height, (size_t)width * 4, 0});
  free(rgba);
  return image;
}

static Bitmap *bitmap(const AppImage *loaded, int *created) {
  *created = 0;
  for (size_t i = 0; i < images.bitmap_count; i++) {
    Bitmap *b = &images.bitmaps[i];
    if (b->bytes == loaded->bytes && b->length == loaded->length &&
        b->resource == loaded->resource && b->edge == loaded->decode_edge) {
      b->used = ++images.bitmap_clock;
      return b;
    }
  }
  if (images.bitmap_count == images.bitmap_capacity) {
    size_t capacity = images.bitmap_capacity ? images.bitmap_capacity * 2 : 32;
    Bitmap *grown = realloc(images.bitmaps, capacity * sizeof *grown);
    if (!grown) {
      return NULL;
    }
    images.bitmaps = grown;
    images.bitmap_capacity = capacity;
  }
  Bitmap *b = &images.bitmaps[images.bitmap_count++];
  *b = (Bitmap){loaded->bytes,
                loaded->length,
                loaded->resource,
                loaded->decode_edge,
                0,
                ++images.bitmap_clock,
                NULL};
  *created = 1;
  return b;
}

/* One flattened SVG path under the cache hash: the header mirrors the web
 * rasterizer's wire format, so the hash keys stay comparable. */
static uint64_t hash_doubles(const double *p, size_t n) {
  uint64_t h = 14695981039346656037ull;
  const unsigned char *bytes = (const unsigned char *)p;
  for (size_t i = 0; i < n * sizeof *p; i++) {
    h = (h ^ bytes[i]) * 1099511628211ull;
  }
  return h;
}

static D2D1_COLOR_F color(uint32_t c) {
  /* SvgPath colors arrive RRGGBBAA, alpha in the top byte. */
  return (D2D1_COLOR_F){(c >> 16 & 255) / 255.0f, (c >> 8 & 255) / 255.0f,
                        (c & 255) / 255.0f, (c >> 24) / 255.0f};
}

/* The four-arc bezier approximation of an ellipse (kappa 0.55228475): the
 * geometry sink takes a closed, filled figure, matching the canvas
 * ellipse + closePath the web rasterizer draws. */
static D2D1_POINT_2F pt(float x, float y) {
  return (D2D1_POINT_2F){x, y};
}

static int ellipse_sink(ID2D1GeometrySink *sink, float cx, float cy, float rx,
                        float ry) {
  if (rx <= 0 || ry <= 0) {
    return 0;
  }
  const float k = 0.5522847498f;
  float kx = rx * k, ky = ry * k;
  D2D1_BEZIER_SEGMENT arcs[4] = {
      {pt(cx + rx, cy + ky), pt(cx + kx, cy + ry), pt(cx, cy + ry)},
      {pt(cx - kx, cy + ry), pt(cx - rx, cy + ky), pt(cx - rx, cy)},
      {pt(cx - rx, cy - ky), pt(cx - kx, cy - ry), pt(cx, cy - ry)},
      {pt(cx + kx, cy - ry), pt(cx + rx, cy - ky), pt(cx + rx, cy)},
  };
  ID2D1GeometrySink_BeginFigure(sink, pt(cx + rx, cy), D2D1_FIGURE_BEGIN_FILLED);
  for (int i = 0; i < 4; i++) {
    ID2D1GeometrySink_AddBezier(sink, &arcs[i]);
  }
  ID2D1GeometrySink_EndFigure(sink, D2D1_FIGURE_END_CLOSED);
  return 1;
}

/* WIDTH and HEIGHT are device pixels; SCALE of them make one unit of the drawing. */
static GpuImage *svg_raster(const SvgImage *svg, int width, int height, float scale) {
  if (!images.factory || !images.d2d || width <= 0 || height <= 0 || width > 16384 ||
      height > 16384) {
    return NULL;
  }
  size_t count = 0;
  for (size_t i = 0; i < svg->count; i++) {
    count += 8 + svg->paths[i].count * 3;
  }
  double *data = malloc((count ? count : 1) * sizeof *data);
  if (!data) {
    return NULL;
  }
  size_t at = 0;
  for (size_t i = 0; i < svg->count; i++) {
    const SvgPath *path = &svg->paths[i];
    double header[8] = {(double)path->count,  path->fill,
                        path->stroke,         path->stroke_width,
                        (double)path->closed, (double)path->ellipse,
                        (double)path->cap,    (double)path->join};
    memcpy(data + at, header, sizeof header);
    at += 8;
    for (size_t j = 0; j < path->count; j++) {
      data[at++] = path->points[j].x;
      data[at++] = path->points[j].y;
      data[at++] = path->points[j].move;
    }
  }
  uint64_t hash = hash_doubles(data, count);
  for (size_t i = 0; i < images.svg_count; i++) {
    SvgRaster *r = &images.svgs[i];
    if (r->hash == hash && r->width == width && r->height == height &&
        r->scale == scale) {
      free(data);
      r->used = ++images.svg_clock;
      gpu_image_retain(r->image);
      return r->image;
    }
  }
  free(data);
  IWICBitmap *bitmap = NULL;
  if (FAILED(IWICImagingFactory_CreateBitmap(images.factory, width, height,
                                             &GUID_WICPixelFormat32bppPBGRA,
                                             WICBitmapNoCache, &bitmap))) {
    return NULL;
  }
  ID2D1RenderTarget *target = NULL;
  D2D1_RENDER_TARGET_PROPERTIES properties = {
      .type = D2D1_RENDER_TARGET_TYPE_SOFTWARE,
      .pixelFormat = {.format = DXGI_FORMAT_B8G8R8A8_UNORM,
                      .alphaMode = D2D1_ALPHA_MODE_PREMULTIPLIED},
      .dpiX = 96 * scale,
      .dpiY = 96 * scale,
      .usage = D2D1_RENDER_TARGET_USAGE_NONE,
      .minLevel = D2D1_FEATURE_LEVEL_DEFAULT};
  GpuImage *image = NULL;
  if (SUCCEEDED(ID2D1Factory_CreateWicBitmapRenderTarget(images.d2d, bitmap,
                                                         &properties, &target))) {
    ID2D1SolidColorBrush *brush = NULL;
    ID2D1RenderTarget_BeginDraw(target);
    ID2D1RenderTarget_Clear(target, NULL);
    int ok = 1;
    for (size_t i = 0; ok && i < svg->count; i++) {
      const SvgPath *path = &svg->paths[i];
      if (!(path->fill >> 24) && !(path->stroke >> 24)) {
        continue;
      }
      ID2D1PathGeometry *geometry = NULL;
      if (FAILED(ID2D1Factory_CreatePathGeometry(images.d2d, &geometry))) {
        ok = 0;
        break;
      }
      ID2D1GeometrySink *sink = NULL;
      if (SUCCEEDED(ID2D1PathGeometry_Open(geometry, &sink))) {
        ID2D1GeometrySink_SetFillMode(sink, D2D1_FILL_MODE_WINDING);
        int shaped = 0;
        if (path->ellipse && path->count >= 2) {
          shaped = ellipse_sink(
              sink, (float)path->points[0].x, (float)path->points[0].y,
              (float)fabs(path->points[1].x), (float)fabs(path->points[1].y));
        } else if (path->count) {
          ID2D1GeometrySink_BeginFigure(
              sink, pt((float)path->points[0].x, (float)path->points[0].y),
              D2D1_FIGURE_BEGIN_FILLED);
          for (size_t j = 1; j < path->count; j++) {
            ID2D1GeometrySink_AddLine(
                sink, pt((float)path->points[j].x, (float)path->points[j].y));
          }
          ID2D1GeometrySink_EndFigure(sink, path->closed ? D2D1_FIGURE_END_CLOSED
                                                         : D2D1_FIGURE_END_OPEN);
          shaped = 1;
        }
        if (shaped && SUCCEEDED(ID2D1GeometrySink_Close(sink))) {
          if (path->fill >> 24) {
            D2D1_COLOR_F fill = color(path->fill);
            if (!brush) {
              ID2D1RenderTarget_CreateSolidColorBrush(target, &fill, NULL, &brush);
            } else {
              ID2D1SolidColorBrush_SetColor(brush, &fill);
            }
            if (brush) {
              ID2D1RenderTarget_FillGeometry(target, (ID2D1Geometry *)geometry,
                                             (ID2D1Brush *)brush, NULL);
            }
          }
          if (path->stroke >> 24 && path->stroke_width > 0) {
            D2D1_STROKE_STYLE_PROPERTIES properties2 = {
                .startCap = path->cap == 1   ? D2D1_CAP_STYLE_ROUND
                            : path->cap == 2 ? D2D1_CAP_STYLE_SQUARE
                                             : D2D1_CAP_STYLE_FLAT,
                .endCap = path->cap == 1   ? D2D1_CAP_STYLE_ROUND
                          : path->cap == 2 ? D2D1_CAP_STYLE_SQUARE
                                           : D2D1_CAP_STYLE_FLAT,
                .dashCap = D2D1_CAP_STYLE_FLAT,
                .lineJoin = path->join == 1   ? D2D1_LINE_JOIN_ROUND
                            : path->join == 2 ? D2D1_LINE_JOIN_BEVEL
                                              : D2D1_LINE_JOIN_MITER,
                .miterLimit = 4.0f,
                .dashStyle = D2D1_DASH_STYLE_SOLID,
                .dashOffset = 0.0f};
            ID2D1StrokeStyle *stroke = NULL;
            if (SUCCEEDED(ID2D1Factory_CreateStrokeStyle(images.d2d, &properties2, NULL,
                                                         0, &stroke))) {
              D2D1_COLOR_F stroke_color = color(path->stroke);
              if (!brush) {
                ID2D1RenderTarget_CreateSolidColorBrush(target, &stroke_color, NULL,
                                                        &brush);
              } else {
                ID2D1SolidColorBrush_SetColor(brush, &stroke_color);
              }
              if (brush) {
                ID2D1RenderTarget_DrawGeometry(target, (ID2D1Geometry *)geometry,
                                               (ID2D1Brush *)brush, path->stroke_width,
                                               stroke);
              }
              ID2D1StrokeStyle_Release(stroke);
            }
          }
        }
        ID2D1GeometrySink_Release(sink);
      }
      ID2D1PathGeometry_Release(geometry);
    }
    if (brush) {
      ID2D1SolidColorBrush_Release(brush);
    }
    ok = ok && SUCCEEDED(ID2D1RenderTarget_EndDraw(target, NULL, NULL));
    if (ok) {
      unsigned char *rgba = malloc((size_t)width * height * 4);
      if (rgba) {
        WICRect all = {0, 0, width, height};
        if (SUCCEEDED(IWICBitmap_CopyPixels(bitmap, &all, (UINT)width * 4,
                                            (UINT)(width * height * 4), rgba))) {
          for (size_t i = 0; i < (size_t)width * height * 4; i += 4) {
            unsigned char blue = rgba[i];
            rgba[i] = rgba[i + 2];
            rgba[i + 2] = blue;
          }
          image =
              gpu_image_create(&(GpuPixels){rgba, width, height, (size_t)width * 4, 0});
        }
        free(rgba);
      }
    }
    ID2D1RenderTarget_Release(target);
  }
  IWICBitmap_Release(bitmap);
  if (!image) {
    return NULL;
  }
  if (images.svg_count == SVG_ENTRIES) {
    size_t oldest = 0;
    for (size_t i = 1; i < images.svg_count; i++) {
      if (images.svgs[i].used < images.svgs[oldest].used) {
        oldest = i;
      }
    }
    gpu_image_release(images.svgs[oldest].image);
    images.svgs[oldest] = images.svgs[--images.svg_count];
  }
  if (images.svg_count == images.svg_capacity) {
    size_t capacity = images.svg_capacity ? images.svg_capacity * 2 : 32;
    SvgRaster *grown = realloc(images.svgs, capacity * sizeof *grown);
    if (grown) {
      images.svgs = grown;
      images.svg_capacity = capacity;
    }
  }
  if (images.svg_count < images.svg_capacity) {
    gpu_image_retain(image);
    images.svgs[images.svg_count++] =
        (SvgRaster){hash, ++images.svg_clock, width, height, scale, image};
  }
  return image;
}

int windows_capture_image(void *user, GpuBuilder *builder, const AppImage *image,
                          float scale) {
  (void)user;
  if (image->w <= 0 || image->h <= 0) {
    return 1;
  }
  if (image->svg) {
    int width = (int)lroundf(image->w * scale);
    int height = (int)lroundf(image->h * scale);
    GpuImage *svg = svg_raster(image->svg, width, height, scale);
    if (!svg) {
      return 0;
    }
    /* Pixel for pixel: a drawing off the grid would be blurred by the filter. */
    float x = (float)image->x, y = (float)image->y;
    gpu_builder_align(builder, &x, &y);
    int ok = gpu_builder_image(builder, svg, x, y, width / scale, height / scale,
                               (float)image->radius, 0xffffffff, 0, 0, 1, 1);
    gpu_image_release(svg);
    return ok;
  }
  if (image->scene3d) {
    /* 3D frames stay explicit later-slice work: fail the capture rather
     * than drawing nothing. */
    return 0;
  }
  AppImage loaded = *image;
  if (!app_load_image(&loaded) || !loaded.bytes) {
    return 0;
  }
  int raw = loaded.mime && !strcmp(loaded.mime, "image/x-ziran-rgba");
  if (raw) {
    GpuImage *frame = raw_rgba(&loaded);
    int ok = 0;
    if (frame) {
      float natural_w = loaded.natural_w > 0 ? (float)loaded.natural_w
                                             : (float)gpu_image_width(frame);
      float natural_h = loaded.natural_h > 0 ? (float)loaded.natural_h
                                             : (float)gpu_image_height(frame);
      float u0 = 0, v0 = 0, u1 = 1, v1 = 1;
      if (loaded.sw > 0 && loaded.sh > 0) {
        u0 = loaded.sx / natural_w;
        v0 = loaded.sy / natural_h;
        u1 = (loaded.sx + loaded.sw) / natural_w;
        v1 = (loaded.sy + loaded.sh) / natural_h;
      }
      uint32_t tint = loaded.tinted ? (uint32_t)(loaded.tint << 8) | 255 : 0xffffffff;
      ok = gpu_builder_image(builder, frame, (float)(loaded.x + loaded.frame_x),
                             (float)(loaded.y + loaded.frame_y), (float)loaded.w,
                             (float)loaded.h, (float)loaded.radius, tint, u0, v0, u1,
                             v1);
      gpu_image_release(frame);
    }
    app_image_result(&loaded, ok);
    return ok;
  }
  int created;
  Bitmap *entry = bitmap(&loaded, &created);
  if (!entry) {
    return 0;
  }
  if (created && !entry->failed) {
    int width = 0, height = 0, failed = 0;
    entry->image = decode_pixels(loaded.bytes, loaded.length, loaded.decode_edge,
                                 &width, &height, &failed);
    entry->failed = failed;
    if (entry->image) {
      evict((size_t)width * height * 4);
      images.bitmap_bytes += (size_t)width * height * 4;
    }
  }
  if (entry->failed) {
    app_image_result(&loaded, 0);
    return 0;
  }
  GpuImage *ready = entry->image;
  if (!ready) {
    return 1;
  }
  float natural_w =
      loaded.natural_w > 0 ? (float)loaded.natural_w : (float)gpu_image_width(ready);
  float natural_h =
      loaded.natural_h > 0 ? (float)loaded.natural_h : (float)gpu_image_height(ready);
  float u0 = 0, v0 = 0, u1 = 1, v1 = 1;
  if (loaded.sw > 0 && loaded.sh > 0) {
    u0 = loaded.sx / natural_w;
    v0 = loaded.sy / natural_h;
    u1 = (loaded.sx + loaded.sw) / natural_w;
    v1 = (loaded.sy + loaded.sh) / natural_h;
  }
  uint32_t tint = loaded.tinted ? (uint32_t)(loaded.tint << 8) | 255 : 0xffffffff;
  int ok =
      gpu_builder_image(builder, ready, (float)(loaded.x + loaded.frame_x),
                        (float)(loaded.y + loaded.frame_y), (float)loaded.w,
                        (float)loaded.h, (float)loaded.radius, tint, u0, v0, u1, v1);
  app_image_result(&loaded, ok);
  return ok;
}

int windows_images_prepare(void) {
  if (images.factory) {
    return 1;
  }
  CoInitializeEx(NULL, COINIT_MULTITHREADED);
  if (FAILED(CoCreateInstance(&CLSID_WICImagingFactory, NULL, CLSCTX_INPROC_SERVER,
                              &IID_IWICImagingFactory, (void **)&images.factory))) {
    return 0;
  }
  D2D1_FACTORY_OPTIONS options = {D2D1_DEBUG_LEVEL_NONE};
  if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, &IID_ID2D1Factory,
                               &options, (void **)&images.d2d))) {
    IWICImagingFactory_Release(images.factory);
    images.factory = NULL;
    return 0;
  }
  layout_image_measure_host(measure);
  return 1;
}

void windows_images_close(void) {
  for (size_t i = 0; i < images.bitmap_count; i++) {
    if (images.bitmaps[i].image) {
      gpu_image_release(images.bitmaps[i].image);
    }
  }
  free(images.bitmaps);
  images.bitmaps = NULL;
  images.bitmap_count = images.bitmap_capacity = images.bitmap_bytes = 0;
  for (size_t i = 0; i < images.svg_count; i++) {
    gpu_image_release(images.svgs[i].image);
  }
  free(images.svgs);
  images.svgs = NULL;
  images.svg_count = images.svg_capacity = 0;
  if (images.d2d) {
    ID2D1Factory_Release(images.d2d);
    images.d2d = NULL;
  }
  if (images.factory) {
    IWICImagingFactory_Release(images.factory);
    images.factory = NULL;
  }
  layout_image_measure_host(NULL);
  CoUninitialize();
}
