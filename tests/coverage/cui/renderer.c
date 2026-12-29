#include "engine.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Vertical bands cross the worker boundary. Every fourth band is clipped
   to expose the background. The full frame exceeds 200k pixels and 600 indices. */
enum { width = 512, height = 416, stride = width * 4 + 13, bands = width / 4 };

static cui_color expected(int x, int y, bool patched) {
  cui_color clear = CUI_RGB(0x112233);
  switch ((x / 4) % 4) {
  case 0:
    if (patched && x % 4 == 3 && (y == 207 || y == 208)) {
      return y == 207 ? CUI_RGB(0x962b50) : CUI_RGB(0x763d81);
    }
    return CUI_RGB(0xe26a35);
  case 1:
    return x % 4 == (y % 4) ? CUI_RGB(0x79cdab) : clear;
  case 2:
    /* A half-density Bayer pattern lights alternate cells. */
    return (x + y) % 2 ? clear : CUI_RGB(0xf78127);
  default:
    return y >= 7 && y < height - 9 ? CUI_RGB(0x914b26) : clear;
  }
}

static void check_frame(cui_sw_renderer *renderer, const cui_draw_data *data,
                        cui_sw_format format, bool patched, bool changed) {
  static unsigned char pixels[height][stride];
  if (!patched) {
    memset(pixels, 0xed, sizeof pixels);
  }
  cui_sw_render(renderer, data, pixels, width, height, stride, format);
  int x0, y0, w, h;
  assert(cui_sw_last_damage(renderer, &x0, &y0, &w, &h) == changed);
  if (changed) {
    assert(x0 == 0 && y0 <= 207 && x0 + w >= width - 12 && y0 + h >= 209);
  }
  for (int y = 0; y < height; ++y) {
    for (int x = 0; x < width; ++x) {
      cui_color c = expected(x, y, patched);
      const unsigned char *p = pixels[y] + x * 4;
      assert(p[format == CUI_SW_RGBA ? 0 : 2] == c.r && p[1] == c.g &&
             p[format == CUI_SW_RGBA ? 2 : 0] == c.b && p[3] == c.a);
    }
    for (int i = width * 4; i < stride; ++i) {
      assert(pixels[y][i] == 0xed);
    }
  }
}

static void bands_test(cui_sw_renderer *renderer, cui_renderer_iface api) {
  unsigned char mask[height][4] = {0};
  cui_color solid[height * 4];
  for (int y = 0; y < height; ++y) {
    mask[y][y % 4] = 255;
    for (int x = 0; x < 4; ++x) {
      solid[y * 4 + x] = CUI_RGB(0xe26a35);
    }
  }
  cui_texture image = api.texture_create(api.user, 4, height, CUI_TEXTURE_RGBA8, solid);
  cui_texture atlas = api.texture_create(api.user, 4, height, CUI_TEXTURE_R8, mask);
  assert(image && atlas && atlas != image);
  cui_vertex vertices[4 * bands];
  uint32_t indices[6 * bands];
  cui_draw_cmd commands[bands];
  for (int i = 0; i < bands; ++i) {
    int kind = i % 4;
    const int modes[] = {CUI_SHADE_IMAGE, CUI_SHADE_TEXT, CUI_SHADE_DITHER,
                         CUI_SHADE_SOLID};
    const cui_color colors[] = {CUI_RGB(0xffffff), CUI_RGB(0x79cdab),
                                CUI_RGBA(0x00000080), CUI_RGB(0x914b26)};
    for (int j = 0; j < 4; ++j) {
      int right = j == 1 || j == 2, bottom = j >= 2;
      vertices[4 * i + j] = (cui_vertex){.x = 4 * (i + right),
                                         .y = bottom * height,
                                         .u = right * (kind == 2 ? 4 : 1),
                                         .v = bottom * (kind == 2 ? height : 1),
                                         .lx = right * 4 - 2,
                                         .ly = bottom * height - height / 2,
                                         .hw = 2,
                                         .hh = height / 2,
                                         .mode = modes[kind],
                                         .color = colors[kind],
                                         .border_color = CUI_RGB(0xf78127)};
    }
    const uint32_t corners[] = {0, 1, 2, 0, 2, 3};
    for (int j = 0; j < 6; ++j) {
      indices[6 * i + j] = 4 * i + corners[j];
    }
    commands[i] =
        (cui_draw_cmd){.clip = kind == 3 ? (cui_rect){0, 7, width, height - 16}
                                         : (cui_rect){0, 0, width, height},
                       .texture = kind == 0 ? image : 0,
                       .index_offset = 6 * i,
                       .index_count = 6};
  }
  const cui_draw_data data = {.vertices = vertices,
                              .vertex_count = 4 * bands,
                              .indices = indices,
                              .index_count = 6 * bands,
                              .commands = commands,
                              .command_count = bands,
                              .width_px = width,
                              .height_px = height,
                              .clear_color = CUI_RGB(0x112233),
                              .font_atlas = atlas};
  cui_sw_set_threads(renderer, 1);
  check_frame(renderer, &data, CUI_SW_RGBA, false, true);
  cui_sw_set_threads(renderer, 2);
  cui_sw_set_incremental(renderer, true);
  check_frame(renderer, &data, CUI_SW_BGRA, false, true);
  /* The second pixel hangs off the texture. Each source row has an extra byte. */
  const unsigned char patch[2][9] = {{0x96, 0x2b, 0x50, 255, 0, 0, 0, 0, 123},
                                     {0x76, 0x3d, 0x81, 255, 0, 0, 0, 0, 124}};
  api.texture_update(api.user, image, 3, 207, 2, 2, patch, sizeof patch[0]);
  check_frame(renderer, &data, CUI_SW_BGRA, true, true);
  check_frame(renderer, &data, CUI_SW_BGRA, true, false);
  check_frame(renderer, &data, CUI_SW_RGBA, true, true);
  api.texture_destroy(api.user, image);
  api.texture_destroy(api.user, atlas);
  puts("bands cui_sw_set_threads cui_sw_format cui_draw_data cui_vertex cui_draw_cmd "
       "cui_color cui_rect CUI_SHADE_DITHER CUI_TEXTURE_R8 CUI_TEXTURE_RGBA8 "
       "cui_texture cui_renderer_iface.texture_update");
}

typedef struct {
  int live, allocations, growth;
} Heap;

static void *allocate(size_t size, void *user) {
  Heap *heap = user;
  heap->live++;
  heap->allocations++;
  return malloc(size);
}

static void *resize(void *ptr, size_t size, void *user) {
  Heap *heap = user;
  assert(size > 0);
  if (ptr) {
    heap->growth++;
  } else {
    heap->live++;
  }
  return realloc(ptr, size);
}

static void release(void *ptr, void *user) {
  Heap *heap = user;
  assert(ptr && heap->live > 0);
  heap->live--;
  free(ptr);
}

typedef struct {
  cui_renderer_iface api;
  cui_texture loaded;
  int destroyed;
} Images;

static const unsigned char colors[2][11] = {
    {8, 9, 10, 255, 91, 13, 72, 0, 7, 7, 7},
    {51, 21, 29, 128, 255, 1, 17, 255, 8, 8, 8}};

static cui_texture upload(void *user, int w, int h, cui_texture_format format,
                          const void *pixels) {
  Images *images = user;
  if (format == CUI_TEXTURE_RGBA8) {
    assert(w == 2 && h == 2 && !images->loaded);
    assert(!memcmp(pixels, colors[0], 8) &&
           !memcmp((const unsigned char *)pixels + 8, colors[1], 8));
  }
  cui_texture texture =
      images->api.texture_create(images->api.user, w, h, format, pixels);
  if (format == CUI_TEXTURE_RGBA8) {
    images->loaded = texture;
  }
  return texture;
}

static void drop(void *user, cui_texture texture) {
  Images *images = user;
  if (texture == images->loaded) {
    images->destroyed++;
  }
  images->api.texture_destroy(images->api.user, texture);
}

static void context_test(cui_renderer_iface api) {
  Heap heap = {0};
  Images images = {.api = api};
  cui_ctx_desc desc = {
      .allocator = {allocate, resize, release, &heap},
      .renderer = {.user = &images, .texture_create = upload, .texture_destroy = drop},
      .theme = CUI_THEME_DARK,
      .accent = CUI_ACCENT_ROSE,
      .direction = CUI_DIRECTION_RTL,
      .no_default_fonts = true};
  cui_ctx *ui = cui_create(&desc);
  assert(ui && heap.allocations && cui_get_theme_mode(ui) == CUI_THEME_DARK);
  assert(cui_get_accent(ui) == CUI_ACCENT_ROSE);
  assert(cui_measure_text(ui, CUI_FONT_BODY, 16, "Test", -1).width == 0);
  const char *file = "píxeles.png";
  int w, h;
  assert(!cui_image_load(ui, file, &w, &h));
  assert(!cui_write_png("missing/image.png", colors, 2, 2, sizeof colors[0]));
  assert(cui_write_png(file, colors, 2, 2, sizeof colors[0]));
  cui_texture texture = cui_image_load(ui, file, &w, &h);
  assert(texture && texture == images.loaded && w == 2 && h == 2);
  cui_image_destroy(ui, texture);
  assert(images.destroyed == 1);
  cui_set_renderer(ui, NULL);
  assert(!cui_image_load(ui, file, NULL, NULL));
  cui_set_renderer(ui, &api);
  texture = cui_image_load(ui, file, NULL, NULL);
  assert(texture);
  cui_image_destroy(ui, texture);
  cui_set_viewport(ui, 320, 100, 1);
  cui_begin_frame(ui, 0.016f);
  cui_box(ui, .width = CUI_FILL, .height = CUI_PX(50), .dir = CUI_ROW) {
    cui_box(ui, .id = "start", .direction = CUI_DIRECTION_INHERIT, .width = CUI_PX(20),
            .height = CUI_PX(10)) {
    }
  }
  cui_end_frame(ui);
  assert(cui_get_rect(ui, cui_make_id(ui, "start")).x == 300);
  /* Grow the drop buffer after storing the first path. Both strings must survive. */
  char long_path[2049];
  memset(long_path, 'z', sizeof long_path - 1);
  long_path[sizeof long_path - 1] = 0;
  const char *paths[] = {"a", long_path};
  cui_input_file_drop(ui, paths, 2, 0, 0);
  assert(!strcmp(cui_dropped_file(ui, 0), paths[0]) &&
         !strcmp(cui_dropped_file(ui, 1), paths[1]));
  cui_destroy(ui);
  assert(heap.growth > 0);
  assert(heap.live == 0);
  puts("ownership cui_ctx cui_create cui_destroy cui_ctx_desc cui_ctx_desc.renderer "
       "cui_ctx_desc.allocator cui_ctx_desc.theme cui_ctx_desc.accent "
       "cui_ctx_desc.direction cui_ctx_desc.no_default_fonts CUI_DIRECTION_INHERIT "
       "cui_allocator cui_allocator.alloc cui_allocator.realloc cui_allocator.free "
       "cui_allocator.user");
  puts("png cui_write_png cui_image_load cui_image_destroy cui_set_renderer "
       "cui_texture_format cui_renderer_iface.user cui_renderer_iface.texture_create "
       "cui_renderer_iface.texture_destroy");
}

void renderer(void) {
  cui_sw_renderer *r = cui_sw_create();
  assert(r);
  cui_renderer_iface api = cui_sw_iface(r);
  assert(api.user == r);
  bands_test(r, api);
  context_test(api);
  cui_sw_destroy(r);
  puts("software cui_sw_renderer cui_sw_create cui_sw_iface cui_sw_destroy "
       "cui_renderer_iface");
}
