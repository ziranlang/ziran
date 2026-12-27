/* A label whose text changes on every capture, as a click counter does, must not
 * keep one DirectWrite mask per value it showed: memory stays flat however many
 * values pass, while the unchanged label next to it keeps its first mask. Includes
 * gpu_text.c to count the cached masks, so text.py links this one without it. */
#include "platform/windows/gpu_text.c"
#include "platform/windows/gpu_capture.h"
#include "platform/gpu/internal.h"
#include <assert.h>
#include <psapi.h>
#include <stdio.h>
#include "platform.h"

/* The window provider's measuring, for the shared text layout. */
int platform_text_width(int font, float size, int weight, int italic, float spacing,
                        const char *text) {
  WindowsTextFont *f = windows_font(font, size, weight, italic);
  return f ? windows_text_width(f, text, strlen(text), spacing) : 0;
}

/* Only SVG text asks, and this draws none. */
PlatformFontMetrics platform_font_metrics(int font, float size, int weight,
                                          int italic) {
  (void)font;
  (void)size;
  (void)weight;
  (void)italic;
  return (PlatformFontMetrics){0};
}

static size_t live_masks(void) {
  size_t live = 0;
  for (int set = 0; set < TEXT_SETS; set++) {
    for (int way = 0; way < TEXT_WAYS; way++) {
      live += cache.entries[set][way].text != NULL;
    }
  }
  return live;
}

/* The label's mask, as the capture cached it. */
static uint64_t label_mask(const char *text) {
  for (int set = 0; set < TEXT_SETS; set++) {
    for (int way = 0; way < TEXT_WAYS; way++) {
      const TextMask *entry = &cache.entries[set][way];
      if (entry->text && !strcmp(entry->text, text) && entry->mask) {
        return entry->mask->id;
      }
    }
  }
  return 0;
}

static size_t private_bytes(void) {
  PROCESS_MEMORY_COUNTERS_EX counters = {.cb = sizeof counters};
  GetProcessMemoryInfo(GetCurrentProcess(), (PROCESS_MEMORY_COUNTERS *)&counters,
                       sizeof counters);
  return counters.PrivateUsage;
}

int main(void) {
  const float scale = 1.25f;
  HMONITOR monitor = MonitorFromPoint((POINT){0, 0}, MONITOR_DEFAULTTOPRIMARY);
  assert(windows_capture_window(scale, 600, 120, monitor) >= 0);
  App *app = calloc(1, sizeof *app);
  assert(app);
  app->w = 480;
  app->h = 96;
  char value[64], error[256];
  app->ntext = 2;
  app->text[0] = (AppText){.text = value, .x = 8, .y = 8, .size = 14};
  app->text[1] = (AppText){.text = "Get started", .x = 8, .y = 48, .size = 14};
  app->paint[app->npaint++] = (AppPaint){.kind = PaintText, .index = 0};
  app->paint[app->npaint++] = (AppPaint){.kind = PaintText, .index = 1};
  uint64_t stable = 0;
  size_t warm = 0;
  for (int i = 0; i < 2000; i++) {
    /* The same glyphs every time, in a new order: only the digits change. */
    snprintf(value, sizeof value, "You're all set. Get started pressed %d times.",
             i + 1);
    GpuScene *scene =
        windows_gpu_capture_scene(app, windows_gpu_capture(), error, sizeof error);
    if (!scene) {
      fprintf(stderr, "capture %d: %s\n", i, error);
      return 1;
    }
    gpu_scene_destroy(scene);
    uint64_t label = label_mask("Get started");
    assert(label && (!i || label == stable));
    stable = label;
    if (i == 249) {
      warm = private_bytes();
    }
  }
  size_t live = live_masks(), now = private_bytes();
  /* Memory can also shrink, and an unsigned difference would wrap. */
  size_t grown = now > warm ? now - warm : 0;
  printf("2000 values: %zu cached masks, %zu pixel bytes, %zu KB more private "
         "memory than after 250\n",
         live, cache.bytes, grown / 1024);
  fflush(stdout);
  /* Each mask is seen again within 64 captures, or retired. */
  if (live > 66 || grown > (1 << 20)) {
    puts("FAIL a changing label keeps its old masks");
    return 1;
  }
  windows_capture_close();
  assert(!cache.bytes);
  free(app);
  puts("Windows text masks of a changing label retired");
  return 0;
}
