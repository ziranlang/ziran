#include "platform/image.h"
#include "surface.h"
#include "zx/launch.h"
#include "zx/sha256.h"

#include <stdlib.h>
#include <time.h>

void zx_cui_register(ZxRuntime *, void *);

enum { WIDTH = 640, HEIGHT = 480, PIXELS = WIDTH * HEIGHT * 4 };

typedef enum { COUNTER, LABELS, BUTTONS, SLIDERS, FIELDS, SHORT, LONG, THEME } Scene;

static const char *const scenes[] = {"counter", "labels", "buttons", "sliders",
                                     "fields",  "short",  "long",    "theme"};

static bool button(cui_ctx *ui, const char *id, const char *label) {
  cui_push_id(ui, id);
  bool clicked =
      cui_button_ex(ui, label, &(cui_button_opts){.variant = CUI_BUTTON_PRIMARY});
  cui_pop_id(ui);
  return clicked;
}

static void slider(cui_ctx *ui, const char *id, const char *label, float value) {
  cui_push_id(ui, id);
  cui_slider_ex(ui, label, &value, 0, 100, &(cui_slider_opts){.width = CUI_FILL});
  cui_pop_id(ui);
}

/* Direct upstream calls, matching the widget options used by the ZX bindings. */
static void draw(cui_ctx *ui, Scene scene, int frame, int *clicks) {
  char id[32], label[80];
  cui_box_begin(ui,
                &(cui_box){.dir = CUI_COLUMN, .width = CUI_FILL, .pad = 16, .gap = 8});
  switch (scene) {
  case COUNTER:
    if (button(ui, "add", "Add sample")) {
      ++*clicks;
    }
    snprintf(label, sizeof label, "Samples %d", *clicks);
    cui_label(ui, label);
    break;
  case LABELS:
    cui_heading(ui, "Monitor", 1);
    for (int i = 0; i < 12; i++) {
      snprintf(label, sizeof label, "Channel %d · %d Hz", i, frame + i);
      cui_label(ui, label);
    }
    break;
  case BUTTONS:
    for (int i = 0; i < 4; i++) {
      cui_box_begin(
          ui, &(cui_box){.dir = CUI_ROW, .width = CUI_FILL, .gap = 8, .wrap = true});
      for (int j = 0; j < 4; j++) {
        int track = 4 * i + j;
        snprintf(id, sizeof id, "track%d", track);
        button(ui, id, track == frame % 16 ? "Stop" : "Play");
      }
      cui_box_end(ui);
    }
    break;
  case SLIDERS:
    for (int i = 0; i < 6; i++) {
      snprintf(id, sizeof id, "gain%d", i);
      snprintf(label, sizeof label, "Gain %d", i);
      slider(ui, id, label, (frame * 7 + i * 13) % 101);
    }
    break;
  case FIELDS: {
    cui_heading(ui, "Session", 1);
    snprintf(id, sizeof id, "Take %d", frame);
    cui_input_ex(ui, "name", id, sizeof id,
                 &(cui_input_opts){.placeholder = "Name", .width = CUI_FILL});
    snprintf(label, sizeof label, "Audio log\nRecorded %d samples.", frame);
    cui_textarea_ex(
        ui, "notes", label, sizeof label,
        &(cui_input_opts){.placeholder = "Notes", .width = CUI_FILL, .height = 96});
    break;
  }
  case SHORT:
  case LONG:
  case THEME: {
    int count = scene == LONG ? 256 : 32;
    float values[256];
    for (int i = 0; i < count; i++) {
      values[i] = ((i + frame) * 17) % 101;
    }
    if (scene == THEME) {
      cui_heading(ui, "Recording", 1);
      slider(ui, "gain", "Gain", 50);
      button(ui, "record", "Record");
    }
    cui_series series = {.name = "Signal", .values = values, .count = count};
    cui_line_chart_ex(ui, "signal", &series, 1,
                      &(cui_chart_opts){.area = true, .height = 200});
    break;
  }
  }
  cui_box_end(ui);
}

static ZxValue bounds(ZxRuntime *r, const char *id) {
  if (strcmp(id, "bench")) {
    zx_error("unknown surface");
  }
  ZxValue keys[] = {zx_utf8(r, "width"), zx_utf8(r, "height")};
  ZxValue values[] = {zx_number(WIDTH), zx_number(HEIGHT)};
  return zx_object(r, keys, values, 2);
}

static int64_t now(void) {
  struct timespec time;
  if (clock_gettime(CLOCK_MONOTONIC, &time)) {
    zx_error("cannot read monotonic clock");
  }
  return (int64_t)time.tv_sec * 1000000000 + time.tv_nsec;
}

static void measure(Scene scene, const char *image, int frames) {
  ZxRuntime runtime = {.bounds = bounds};
  ZxRuntime *r = &runtime;
  ZxValue on_frame, down, up, count;
  CuiSurface *surface = NULL;
  cui_sw_renderer *renderer = NULL;
  cui_ctx *ui = NULL;
  unsigned char *pixels = NULL;
  if (image) {
    zx_load_file(r, image);
    zx_cui_register(r, NULL);
    ZxValue name = zx_utf8(r, scenes[scene]);
    zx_launch_call(r, zx_utf8(r, "mount"), zx_array(r, &name, 1));
    surface = zx_cui_surface(zx_cui_property(r, r->root, "surface"));
    ZxValue element = zx_cui_property(r, r->root, "element");
    ZxValue props = zx_cui_property(r, element, "props");
    on_frame = zx_cui_property(r, props, "onFrame");
    down = zx_cui_property(r, props, "onPointerDown");
    up = zx_cui_property(r, props, "onPointerUp");
    count = zx_cui_property(r, r->root, "count");
    zx_collect(r);
  } else {
    renderer = cui_sw_create();
    pixels = calloc(1, PIXELS);
    if (!renderer || !pixels) {
      zx_error("cannot allocate CUI renderer");
    }
    cui_sw_set_threads(renderer, 1);
    cui_sw_set_incremental(renderer, true);
    ui = cui_create(&(cui_ctx_desc){.renderer = cui_sw_iface(renderer)});
    if (!ui) {
      zx_error("cannot create CUI context");
    }
  }

  // Frame zero establishes layout and hit targets before the first warmup.
  int clicks = 0;
  for (int frame = 0; frame <= frames; frame++) {
    bool pointer = scene == COUNTER && frame > 0;
    int64_t start = now();
    if (image) {
      if (pointer) {
        ZxValue keys[] = {zx_utf8(r, "clientX"), zx_utf8(r, "clientY")};
        ZxValue values[] = {zx_number(40), zx_number(28)};
        ZxValue event = zx_object(r, keys, values, 2);
        zx_call(r, frame % 2 ? down : up, &event, 1);
      }
      ZxValue time = zx_number((frame + 1) * 16);
      zx_call(r, on_frame, &time, 1);
      if (r->allocation_bytes >= r->next_collection_bytes) {
        zx_collect(r);
      }
    } else {
      if (pointer) {
        cui_input_mouse_move(ui, 40, 28);
        cui_input_mouse_button(ui, CUI_MOUSE_LEFT, frame % 2);
      }
      cui_set_viewport(ui, WIDTH, HEIGHT, 1);
      cui_set_theme(ui, scene == THEME && frame % 2 ? CUI_THEME_DARK : CUI_THEME_LIGHT);
      cui_begin_frame(ui, frame ? 0.016f : 0);
      draw(ui, scene, frame, &clicks);
      cui_end_frame(ui);
      cui_sw_render(renderer, cui_get_draw_data(ui), pixels, WIDTH, HEIGHT, WIDTH * 4,
                    CUI_SW_RGBA);
    }
    int64_t ns = now() - start;
    if (image) {
      if (!surface->image || !surface->pixels || surface->width != WIDTH ||
          surface->height != HEIGHT) {
        zx_error("missing CUI surface image");
      }
      pixels = surface->pixels + 8; // Skip the two little-endian dimensions.
      if (pointer) {
        clicks = (int)zx_call(r, count, NULL, 0).number;
      }
    }
    if (pointer && clicks != frame / 2) {
      zx_error("unexpected counter at frame %d: %d", frame, clicks);
    }
    char digest[65];
    zx_sha256_hex((const char *)pixels, PIXELS, digest);
    printf("%s %d %lld %s\n", scenes[scene], frame, (long long)ns, digest);
  }
  if (image) {
    zx_dispose(r);
  } else {
    cui_destroy(ui);
    cui_sw_destroy(renderer);
    free(pixels);
  }
}

int main(int argc, char **argv) {
  if (argc != 3 && argc != 4) {
    return 1;
  }
  printf("%d %d\n", WIDTH, HEIGHT);
  for (size_t i = 0; i < sizeof scenes / sizeof *scenes; i++) {
    if (!strcmp(argv[1], scenes[i])) {
      measure((Scene)i, argc == 4 ? argv[3] : NULL, atoi(argv[2]));
      return 0;
    }
  }
  return 1;
}
