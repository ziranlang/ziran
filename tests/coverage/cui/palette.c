#include "engine.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

/* Assign each theme slot a distinct opaque color, then paint through its
   public alias. Recolor the same canvas to exercise incremental rendering. */
#define ENTRY(n) {CUI_TOKEN_##n, CUI_COLOR_##n, " CUI_TOKEN_" #n " CUI_COLOR_" #n}

static const struct {
  cui_token slot;
  cui_color color;
  const char *names;
} samples[] = {ENTRY(BACKGROUND),
               ENTRY(SURFACE),
               ENTRY(SURFACE_RAISED),
               ENTRY(SURFACE_MUTED),
               ENTRY(FOREGROUND),
               ENTRY(TEXT_SECONDARY),
               ENTRY(TEXT_MUTED),
               ENTRY(BORDER),
               ENTRY(BORDER_SUBTLE),
               ENTRY(BORDER_STRONG),
               ENTRY(ACCENT),
               ENTRY(ACCENT_STRONG),
               ENTRY(ACCENT_SUBTLE),
               ENTRY(ACCENT_FOREGROUND),
               ENTRY(SUCCESS),
               ENTRY(WARNING),
               ENTRY(DANGER),
               ENTRY(INFO),
               ENTRY(HOVER),
               ENTRY(SCRIM),
               {CUI_TOKEN_SERIES_1, CUI_COLOR_SERIES(0), NULL},
               {CUI_TOKEN_SERIES_2, CUI_COLOR_SERIES(1), NULL},
               {CUI_TOKEN_SERIES_3, CUI_COLOR_SERIES(2), NULL},
               {CUI_TOKEN_SERIES_4, CUI_COLOR_SERIES(3), NULL},
               {CUI_TOKEN_SERIES_5, CUI_COLOR_SERIES(4), NULL},
               {CUI_TOKEN_SERIES_6, CUI_COLOR_SERIES(5), NULL}};

enum { count = sizeof samples / sizeof *samples, width = (count + 2) * 8 };

static void swatches(cui_ctx *ui, cui_rect box, void *user) {
  (void)user;
  for (int i = 0; i < count + 2; i++) {
    cui_rect r = {box.x + 8 * i, box.y, 8, 8};
    cui_color color = i < count    ? samples[i].color
                      : i == count ? CUI_COLOR_SERIES(6)
                                   : CUI_COLOR_SERIES(17);
    cui_draw_rect(ui, r, CUI_CORNERS(0), color);
    cui_draw_rect(ui, r, CUI_CORNERS(0), CUI_TRANSPARENT);
  }
}

static void grid(CuiEngine *e) {
  cui_ctx *ui = e->ui;
  unsigned char pixels[8][width][4];
  assert(cui_token_color(ui, CUI_TOKEN_NONE).a == 0);
  assert(cui_color_of(ui, CUI_TOKEN_COLOR(CUI_TOKEN_COUNT)).a == 0);
  for (int pass = 0; pass < 2; pass++) {
    cui_color expected[count];
    for (int i = 0; i < count; i++) {
      expected[i] = (cui_color){30 + 7 * i, 200 - 5 * i, pass ? 191 : 63, 255};
      cui_theme_get(ui)->colors[samples[i].slot] = expected[i];
    }
    zx_cui_engine_begin(e, width, 8, .016f, false);
    cui_canvas(ui, "colors", CUI_PX(width), CUI_PX(8), swatches, NULL, 0);
    zx_cui_engine_end(e);
    assert(zx_cui_engine_render(e, pixels, width, 8, 4 * width));
    for (int i = 0; i < count + 2; i++) {
      int index = i < count ? i : i == count ? count - 6 : count - 1;
      cui_color c = expected[index];
      for (int y = 1; y < 7; y++) {
        for (int x = 1; x < 7; x++) {
          unsigned char *p = pixels[y][8 * i + x];
          assert(p[0] == c.r && p[1] == c.g && p[2] == c.b && p[3] == c.a);
        }
      }
    }
  }
  printf("swatches cui_theme.colors cui_color.r cui_color.g cui_color.b cui_color.a "
         "CUI_TRANSPARENT cui_token_color cui_color_of CUI_TOKEN_COLOR CUI_TOKEN_NONE "
         "CUI_TOKEN_COUNT CUI_COLOR_SERIES CUI_TOKEN_SERIES_1 CUI_TOKEN_SERIES_2 "
         "CUI_TOKEN_SERIES_3 CUI_TOKEN_SERIES_4 CUI_TOKEN_SERIES_5 "
         "CUI_TOKEN_SERIES_6");
  for (int i = 0; i < count; i++) {
    if (samples[i].names) {
      fputs(samples[i].names, stdout);
    }
  }
  putchar('\n');
}

static void accents(CuiEngine *e) {
  const struct {
    cui_accent value;
    const char *name;
  } choices[] = {{CUI_ACCENT_VIOLET, "violet"}, {CUI_ACCENT_BLUE, "blue"},
                 {CUI_ACCENT_GREEN, "green"},   {CUI_ACCENT_AMBER, "amber"},
                 {CUI_ACCENT_ORANGE, "orange"}, {CUI_ACCENT_CORAL, "coral"},
                 {CUI_ACCENT_ROSE, "rose"},     {CUI_ACCENT_NEUTRAL, "neutral"}};

  assert(sizeof choices / sizeof *choices == CUI_ACCENT_COUNT);
  cui_ctx *ui = e->ui;
  cui_set_reduced_motion(ui, true);
  cui_color seen[CUI_ACCENT_COUNT];
  for (int i = 0; i < CUI_ACCENT_COUNT; i++) {
    cui_accent accent = choices[i].value;
    assert(!strcmp(cui_accent_name(accent), choices[i].name));
    cui_set_accent(ui, accent);
    zx_cui_engine_begin(e, 32, 16, 0, false);
    assert(cui_get_accent(ui) == accent);
    cui_color c = cui_color_of(ui, CUI_COLOR_ACCENT);
    assert(c.a == 255);
    assert((c.r == c.g && c.g == c.b) == (accent == CUI_ACCENT_NEUTRAL));
    for (int j = 0; j < i; j++) {
      assert(c.r != seen[j].r || c.g != seen[j].g || c.b != seen[j].b);
    }
    seen[i] = c;
    zx_cui_engine_end(e);
  }
  puts("accents cui_accent_name cui_set_accent cui_get_accent CUI_ACCENT_COUNT "
       "CUI_ACCENT_NEUTRAL CUI_ACCENT_VIOLET CUI_ACCENT_BLUE CUI_ACCENT_GREEN "
       "CUI_ACCENT_AMBER CUI_ACCENT_ORANGE CUI_ACCENT_CORAL CUI_ACCENT_ROSE");
}

void palette(void) {
  CuiEngine e = {0};
  assert(zx_cui_engine_init(&e));
  grid(&e);
  accents(&e);
  zx_cui_engine_close(&e);
  cui_color black = cui_oklch(0, 0, 90, 1), white = cui_oklch(1, 0, 270, 1);
  assert(!black.r && !black.g && !black.b && black.a == 255);
  assert(white.r == 255 && white.g == 255 && white.b == 255 && white.a == 255);
  /* An OKLab midpoint on the neutral axis has linear intensity 0.5^3.
     Encoding 0.125 as sRGB gives 99 at eight bits. */
  cui_color mid = cui_mix(black, white, .5f);
  assert(mid.r == 99 && mid.g == 99 && mid.b == 99 && mid.a == 255);
  cui_color faded = cui_alpha(CUI_RGBA(0x214365c0), .5f);
  assert(faded.r == 0x21 && faded.g == 0x43 && faded.b == 0x65 && faded.a == 96);
  puts("mixing cui_oklch cui_mix cui_alpha");
}
