/* CSS units, 3D colors and accessible values use a decimal point, also in
   the user's locale. GTK apps run in it; here LC_NUMERIC selects it. */
#include "../../src/accessibility.h"
#include "../../src/ui/scene3d.h"
#include "../../src/zx/ui/internal.h"
#include <locale.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void zx_view_prepare(ZxRuntime *);
static int failures, reports;

static void expect(const char *name, const char *value, const char *wanted) {
  if (!value || strcmp(value, wanted)) {
    fprintf(stderr, "%s: expected %s, got %s\n", name, wanted, value ? value : "none");
    failures++;
  }
}

static ZxValue report(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t count) {
  (void)self;
  (void)count;
  static const char *const wanted[][2] = {
      {"plain", "30"}, {"unit", "60"}, {"pixels", "38"}};
  char number[40], *name = zx_to_utf8(r, args[0]);
  zx_format_number(args[1].number, number, sizeof number);
  for (size_t i = 0; i < sizeof wanted / sizeof *wanted; i++) {
    if (!strcmp(name, wanted[i][0])) {
      expect(name, number, wanted[i][1]);
      reports++;
    }
  }
  free(name);
  return zx_void();
}

static void expect_values(void) {
  const char *level = NULL, *progress = NULL;
  a11y_build(zx_ui.bundle);
  for (int i = 0; i < a11y_count(); i++) {
    const A11yNode *node = a11y_node(i);
    if (node && node->name && !strcmp(node->name, "Level")) {
      level = node->value;
    } else if (node && node->name && !strcmp(node->name, "Progress")) {
      progress = node->value;
    }
  }
  expect("gauge", level, "2.5");
  expect("progress", progress, "1.25");
}

static void expect_color(void) {
  float rgb[3] = {0}, same[3] = {1};
  char text[64];
  int read = scene3d_css_color("rgb(50.5%, 12.5%, 0%)", rgb) &&
             scene3d_css_color("rgb(5.05e1%, 1.25e1%, 0%)", same);
  int right = read && fabsf(rgb[0] - 0.505f) < 0.003f &&
              fabsf(rgb[1] - 0.125f) < 0.003f && !memcmp(rgb, same, sizeof rgb);
  snprintf(text, sizeof text, "%d %d", read, right);
  expect("3D color", text, "1 1");
}

int main(int argc, char **argv) {
  FILE *file = argc == 2 ? fopen(argv[1], "rb") : NULL;
  if (!file || !setlocale(LC_NUMERIC, "")) {
    fputs("usage: LC_NUMERIC=LOCALE decimal-comma IMAGE.zx\n", stderr);
    return 2;
  }
  fseek(file, 0, SEEK_END);
  long length = ftell(file);
  rewind(file);
  unsigned char *bytes = malloc(length);
  if (!bytes || fread(bytes, 1, length, file) != (size_t)length) {
    return 2;
  }
  fclose(file);
  ZxRuntime runtime = {0};
  zx_load(&runtime, bytes, length);
  zx_view_prepare(&runtime);
  zx_register_native(&runtime, "test.report", report);
  zx_start(&runtime);
  zx_ui_open(&runtime);
  for (int time = 16; time <= 160; time += 16) {
    zx_ui_frame(time);
  }
  expect_values();
  expect_color();
  zx_ui_close();
  zx_dispose(&runtime);
  free(bytes);
  printf("decimal sign %s: %d reports, %d failures\n", localeconv()->decimal_point,
         reports, failures);
  return failures || reports != 3;
}
