#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "bundle.h"
#include "platform.h"

static int total_clicks;
static int sent;
static int exposed;
static long applies;
static long redraws;

int platform_open(const App *a) {
  (void)a;
  return 1;
}

int platform_apply(const App *a) {
  (void)a;
  applies++;
  return 0;
}

void platform_redraw(const App *a) {
  (void)a;
  redraws++;
}

void platform_close(void) {
}

int platform_poll(int timeout_ms, int *x, int *y, unsigned long *key, char *text,
                  int capacity) {
  (void)timeout_ms;
  (void)key;
  (void)text;
  (void)capacity;
  if (!exposed) {
    exposed = 1;
    return PlatformExpose;
  }
  if (sent < total_clicks) {
    sent++;
    if (x) {
      *x = 30;
    }
    if (y) {
      *y = 60;
    }
    return PlatformClick;
  }
  return PlatformQuit;
}

int platform_text_width(int font, int size, int weight, int italic, float spacing,
                        const char *s) {
  size_t points = 0;
  for (const unsigned char *point = (const unsigned char *)s; *point; point++) {
    if ((*point & 0xc0) != 0x80) {
      points++;
    }
  }
  int extra = (int)lroundf(points * spacing);

  (void)font;
  (void)weight;
  (void)italic;
  int width = size <= 10 ? 6 : size <= 13 ? 7 : size <= 15 ? 8 : size <= 18 ? 9 : 10;
  return (int)strlen(s) * width + extra;
}

int platform_text_height(int font, int size, int weight, int italic) {
  (void)font;
  (void)weight;
  (void)italic;
  return size <= 10 ? 10 : size <= 15 ? 13 : size <= 18 ? 15 : 20;
}

static double cpu_us(void) {
  struct timespec ts;
  clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &ts);
  return (double)ts.tv_sec * 1e6 + (double)ts.tv_nsec / 1e3;
}

int main(int argc, char **argv) {
  static unsigned char data[128 * 1024];
  double start, end;
  int rc;
  size_t len = 0;
  FILE *f;

  if (argc != 3) {
    return 2;
  }
  total_clicks = atoi(argv[2]);
  start = cpu_us();
  f = fopen(argv[1], "rb");
  if (!f) {
    perror(argv[1]);
    return 1;
  }
  len = fread(data, 1, sizeof data, f);
  fclose(f);
  rc = bundle_run_memory(data, len);
  end = cpu_us();
  printf("%d %.3f %.6f applies=%ld redraws=%ld\n", total_clicks, end - start,
         (end - start) / (total_clicks ? total_clicks : 1), applies, redraws);
  return rc;
}
