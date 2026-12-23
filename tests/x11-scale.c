/* The rules for the display's scale, without a display. Run by
 * tests/ui/display_scale.py. */
#undef NDEBUG
#include "platform/dpi.h"
#include "platform/x11/scale.h"
#include <assert.h>

/* Zero or NULL: not set. */
static unsigned rule(const char *scale, const char *fonts, int window, double unscaled,
                     double dpi) {
  X11Scale s = {scale, fonts, window, unscaled, dpi};
  return scale_dpi(&s);
}

static void check_rules(void) {
  assert(rule(NULL, NULL, 0, 0, 0) == 96);
  assert(rule(NULL, NULL, 1, 0, 96) == 96);
  /* Desktops without a setting publish what they compute from the display's size. */
  assert(rule(NULL, NULL, 1, 0, 95) == 96);
  assert(rule(NULL, NULL, 1, 0, 101) == 96);
  assert(rule(NULL, NULL, 0, 0, 120) == 120);
  assert(rule(NULL, NULL, 0, 0, 144) == 144);
  /* Xfce leaves the window's scale out of the DPI. */
  assert(rule(NULL, NULL, 2, 0, 96) == 192);
  assert(rule(NULL, NULL, 2, 0, 95) == 192);
  assert(rule(NULL, NULL, 2, 0, 120) == 240);
  /* One of the two, never both. */
  assert(rule(NULL, NULL, 2, 0, 192) == 192);
  assert(rule("2", NULL, 0, 0, 192) == 192);
  assert(rule("2", NULL, 2, 0, 192) == 192);
  /* GNOME publishes both and says which part is the text's. */
  assert(rule(NULL, NULL, 2, 96, 192) == 192);
  assert(rule(NULL, NULL, 2, 120, 240) == 240);
  /* The environment wins. */
  assert(rule("2", NULL, 0, 0, 0) == 192);
  assert(rule("1", NULL, 2, 96, 96) == 96);
  assert(rule(NULL, "1.5", 0, 0, 96) == 144);
  assert(rule("2", "0.5", 0, 0, 192) == 192);
  assert(rule("2", "0.5", 0, 0, 96) == 96);
  /* Nonsense counts as not set. */
  const char *const nonsense[] = {"0", "-1", "", "x", "1.5", "50", "nan", "inf", "2x"};
  for (size_t i = 0; i < sizeof nonsense / sizeof *nonsense; i++) {
    assert(rule(nonsense[i], NULL, 0, 0, 0) == 96);
    assert(rule(nonsense[i], NULL, 2, 0, 0) == 192);
  }
  const double amounts[] = {0, -96, 50, 1e9};
  for (size_t i = 0; i < sizeof amounts / sizeof *amounts; i++) {
    assert(rule(NULL, NULL, 0, 0, amounts[i]) == 96);
    assert(rule(NULL, NULL, (int)amounts[i], 0, 0) == 96);
    assert(rule(NULL, NULL, 2, 0, amounts[i]) == 192);
  }
  assert(rule(NULL, "0", 0, 0, 144) == 144 && rule(NULL, "-2", 0, 0, 144) == 144);
  assert(rule("5", "100", 0, 0, 96) == 96 * SCALE_LIMIT);
}

static void check_resource(void) {
  assert(scale_resource(NULL) == 0 && scale_resource("") == 0);
  assert(scale_resource("Xft.dpi:\t144\n") == 144);
  assert(scale_resource("Xft.antialias: 1\nXft.dpi: 120") == 120);
  assert(scale_resource("Xft.dpi: 96\nXft.dpi:192\n") == 192);
  assert(scale_resource("Xft.dpi:\n") == 0 && scale_resource("Xft.dpi: many\n") == 0);
  assert(scale_resource("Other.Xft.dpi: 144\n") == 0);
}

static size_t word(unsigned char *at, uint32_t value, int bytes, int big) {
  for (int i = 0; i < bytes; i++) {
    at[big ? bytes - 1 - i : i] = (unsigned char)(value >> 8 * i);
  }
  return (size_t)bytes;
}

static size_t entry(unsigned char *at, int kind, const char *name, int big) {
  size_t length = strlen(name);
  at[0] = (unsigned char)kind;
  word(at + 2, (uint32_t)length, 2, big);
  memcpy(at + 4, name, length);
  return 8 + ((length + 3) & ~(size_t)3);
}

static size_t settings(unsigned char *data, int big) {
  memset(data, 0, 256);
  data[0] = (unsigned char)big;
  size_t at = 8 + word(data + 8, 5, 4, big);
  at += entry(data + at, 1, "Net/ThemeName", big);
  at += word(data + at, 7, 4, big) + 8;
  at += entry(data + at, 0, "Xft/DPI", big);
  at += word(data + at, 144 * 1024, 4, big);
  at += entry(data + at, 2, "Net/Color", big) + 8;
  at += entry(data + at, 0, "Gdk/UnscaledDPI", big);
  at += word(data + at, 72 * 1024, 4, big);
  at += entry(data + at, 0, "Gdk/WindowScalingFactor", big);
  return at + word(data + at, 2, 4, big);
}

/* Every shortened or damaged message is read without leaving its bytes. */
static void check_settings(void) {
  for (int big = 0; big < 2; big++) {
    unsigned char data[256];
    size_t size = settings(data, big);
    X11Scale s = {0};
    scale_settings(&s, data, size);
    assert(s.dpi == 144 && s.unscaled == 72 && s.window == 2);
    for (size_t shorter = 0; shorter < size; shorter++) {
      unsigned char *part = malloc(shorter ? shorter : 1);
      memcpy(part, data, shorter);
      s = (X11Scale){0};
      scale_settings(&s, part, shorter);
      assert(!s.window);
      free(part);
    }
    for (size_t place = 0; place < size; place++) {
      unsigned char *damaged = malloc(size);
      memcpy(damaged, data, size);
      damaged[place] = 0xff;
      scale_settings(&s, damaged, size);
      free(damaged);
    }
  }
}

/* A window's size survives the way to pixels and back, and its pixels all lie in the
 * layout. */
static void check_units(void) {
  for (unsigned dpi = 96; dpi <= 96 * SCALE_LIMIT; dpi++) {
    for (int units = 1; units < 3000; units += 7) {
      int pixels = dpi_pixels(units, dpi);
      assert(dpi_units(pixels, dpi) == units);
      /* The size may end just before the last unit's own pixel. */
      int last = dpi_point(pixels - 1, dpi);
      int start = (int)floor(units * dpi / 96. +
                             .5); /* where a box that starts here is drawn */
      assert(dpi_point(start, dpi) == units && dpi_point(start - 1, dpi) == units - 1);
      assert(dpi_point(0, dpi) == 0 && (last == units - 1 || last == units - 2));
      assert(dpi_place_units(dpi_place_pixels(units, dpi), dpi) == units);
      assert(dpi_place_units(dpi_place_pixels(-units, dpi), dpi) == -units);
    }
  }
}

int main(void) {
  check_rules();
  check_resource();
  check_settings();
  check_units();
  puts("PASS display scale rules");
}
