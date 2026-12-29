#include "scenes.h"

static void tools_ui(cui_ctx *ui) {
  const char *formats[] = {"PNG", "JPEG"};
#define ASPECT(field, v)                                                               \
  SHOW(cui_aspect.field, cui_aspect size = {4, 3, "Photo"}; if (alt) size.field = v;   \
       int index = 0;                                                                  \
       cui_aspect_picker(ui, "Frame", &index, .ratios = &size, .count = 1))
  ASPECT(w, 8);
  ASPECT(h, 9);
  ASPECT(label, "Print");
  puts("dimensions cui_aspect");
  SHOW(cui_color_picker, cui_color c = alt ? CUI_RGB(0x22cc66) : CUI_RGB(0xff0066);
       cui_color_picker(ui, "paint", &c));
  HOVER(cui_gradient_slider_opts.tool_tooltip, 792, 55, float value = 50;
        cui_gradient_slider(ui, "Hue", &value, 0, 100, .tool = CUI_ICON_PLUS,
                            .tool_tooltip = alt ? "Pick hue" : NULL));
  HOVER(cui_step_slider_opts.tool_tooltip, 792, 55, int value = 1;
        cui_step_slider(ui, "Steps", &value, 0, 3, .tool = CUI_ICON_PLUS,
                        .tool_tooltip = alt ? "Change step" : NULL));
  HOVER(cui_option_action_opts.tooltip, 792, 55, int value = 1;
        cui_option_action(ui, "Export", formats, 2, &value, CUI_ICON_PLUS,
                          .tooltip = alt ? "Save image" : NULL));
  FRAMES(cui_level_meter_opts.decay, 0, 0, 20, float level = frame ? 0 : 0.9f;
         cui_level_meter(ui, "db", &level, 1, .decay = alt ? 80 : 10, .thickness = 16));
  FRAMES(cui_level_meter_opts.hold, 0, 0, 20, float level = frame ? 0 : 0.9f;
         cui_level_meter(ui, "db", &level, 1, .hold = alt ? 1 : -1, .thickness = 16));
}

static void palette(cui_ctx *ui) {
  // Locking changes the swatch state. Without a seed, shuffle only reports a press.
  cui_color original[] = {CUI_RGB(0xff0044), CUI_RGB(0x0055ff)}, unchanged[2];
  memcpy(unchanged, original, sizeof original);
  bool pinned[2] = {false, false};
  for (int f = 0; f < 7; f++) {
    cui_input_mouse_move(ui, f < 4 ? 60 : 792, 55);
    if (f == 2 || f == 3 || f == 5 || f == 6) {
      cui_input_mouse_button(ui, CUI_MOUSE_LEFT, f == 2 || f == 5);
    }
    begin(100);
    int flags = cui_palette_strip(ui, "Palette", unchanged, pinned, 2);
    finish();
    assert(flags == (f == 3 ? CUI_WELL_CHANGED : f == 6 ? CUI_WELL_ACTION : 0));
    assert(pinned[0] == (f >= 3) && !pinned[1]);
    assert(!memcmp(unchanged, original, sizeof original));
  }
  cui_color samples[3];
  for (int pass = 0; pass < 3; pass++) {
    uint32_t start = pass == 1 ? 52 : 23, seed = start;
    cui_color colors[] = {CUI_RGB(0xff0044), CUI_RGB(0x0055ff)};
    bool locked[] = {true, false};
    for (int f = 0; f < 4; f++) {
      cui_input_mouse_move(ui, 792, 55);
      if (f == 2 || f == 3) {
        cui_input_mouse_button(ui, CUI_MOUSE_LEFT, f == 2);
      }
      begin(101 + pass);
      int flags = cui_palette_strip(ui, "Palette", colors, locked, 2, .seed = &seed);
      finish();
      assert(flags == (f == 3 ? (CUI_WELL_ACTION | CUI_WELL_CHANGED) : 0));
    }
    assert(seed != start && colors[0].r == 255 && colors[0].g == 0 &&
           colors[0].b == 68);
    samples[pass] = colors[1];
  }
  assert(memcmp(samples, samples + 1, sizeof *samples) &&
         !memcmp(samples, samples + 2, sizeof *samples));
  puts("shuffle cui_palette_strip_opts.seed CUI_WELL_ACTION CUI_WELL_CHANGED");
}

static void steps(cui_ctx *ui) {
  for (int mode = 0; mode < 5; mode++) {
    float value = mode == 3 ? 0.25f : 33;
    for (int f = 0; f < 6; f++) {
      float x[] = {20, 20, 315, 315, 30}, y[] = {25, 75, 55, 16, 15};
      cui_input_mouse_move(ui, x[mode] + (mode == 4 && f >= 2 ? 6 : 0), y[mode]);
      if (f == 1 || f == 3 || f == 4 || f == 5) {
        cui_input_mouse_button(ui, CUI_MOUSE_LEFT, f == 1 || f == 4);
      }
      begin(300 + mode);
      switch (mode) {
      case 0:
        cui_knob(ui, "Gain", &value, 0, 100, .step = 10, .reset = 60);
        break;
      case 1:
        cui_fader(ui, "Mix", &value, 0, 100, .step = 10, .reset = 60);
        break;
      case 2:
        cui_gradient_slider(ui, "Hue", &value, 0, 100, .step = 25);
        break;
      case 3:
        cui_ratio_slider(ui, "Wet", "Dry", &value, .step = 0.25f);
        break;
      case 4:
        cui_scrub(ui, "Width", &value, 0, 100, .step = 3);
        break;
      }
      finish();
      if (!f && mode < 2) {
        assert(value == 30);
      }
      if (f == 3 && mode >= 2) {
        break;
      }
    }
    float expected[] = {60, 60, 50, 0.5f, 51};
    if (value != expected[mode]) {
      fprintf(stderr, "%d: %.3f\n", mode, value);
    }
    assert(value == expected[mode]);
  }
  puts("stepping cui_knob_opts.step cui_knob_opts.reset cui_fader_opts.step "
       "cui_fader_opts.reset cui_gradient_slider_opts.step cui_ratio_slider_opts.step "
       "cui_scrub_opts.step");
}

void dial_input(void) {
  assert(zx_cui_engine_init(&engine));
  cui_set_reduced_motion(engine.ui, true);
  steps(engine.ui);
  palette(engine.ui);
  tools_ui(engine.ui);
  zx_cui_engine_close(&engine);
}
