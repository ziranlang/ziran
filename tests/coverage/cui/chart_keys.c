#include "scenes.h"

static void charts(cui_ctx *ui) {
  float values[140] = {2, 8, 4, 7, 6, 3, 8, 5};
  const char *labels[] = {"North", "West", "South", "East"};
  cui_series series[] = {{"Today", values, 4}, {"Yesterday", values + 4, 4}};
  SHOW(cui_series.name, series[0].name = alt ? "Forecast" : "Today";
       cui_line_chart(ui, "line", series, 2));
  SHOW(cui_chart_opts.smooth, cui_line_chart(ui, "line", series, 2, .smooth = alt));
  SHOW(cui_chart_opts.dither,
       cui_line_chart(ui, "line", series, 2, .area = true, .dither = alt));
  SHOW(cui_chart_opts.format,
       cui_line_chart(ui, "line", series, 2, .format = alt ? "%.2f cm" : "%.0f"));
  SHOW(cui_chart_opts.labels,
       cui_bar_chart(ui, "bars", series, 2, .labels = alt ? labels : NULL));
  SHOW(cui_chart_opts.label_count,
       cui_bar_chart(ui, "bars", series, 2, .labels = labels,
                     .label_count = alt ? 2 : 4));
#define NOTE(field, v)                                                                 \
  SHOW(cui_chart_annotation.field,                                                     \
       cui_chart_annotation a = {.kind = CUI_ANNOTATION_POINT,                         \
                                 .x = 1,                                               \
                                 .y = 6,                                               \
                                 .label = "Peak"};                                     \
       if (alt) a.field = v; cui_line_chart(ui, "marked", series, 2,                   \
                                            .annotations = &a, .annotation_count = 1))
  NOTE(label, "Threshold");
  NOTE(detail, "12:30");
  NOTE(accent, true);
  cui_date start = {2024, 1, 1};
  HOVER(cui_calendar_heatmap_opts.format, 40, 32,
        cui_calendar_heatmap(ui, "cal", start, values, 140, .cell = 26,
                             .format = alt ? "%.2f" : "%.0f", .unit = "km"));
  HOVER(cui_calendar_heatmap_opts.unit, 40, 32,
        cui_calendar_heatmap(ui, "cal", start, values, 140, .cell = 26,
                             .unit = alt ? "hours" : "km"));
  cui_viz_item stages[] = {{"Start", 20}, {"End", 12}};
  HOVER(cui_funnel_opts.format, 120, 16,
        cui_funnel(ui, "flow", stages, 2, .format = alt ? "%.2f" : "%.0f"));
  SHOW(cui_radar_opts.format, cui_radar_chart(ui, "radar", series, 2, labels, 4,
                                              .format = alt ? "%.2f" : "%.0f"));
  FRAMES(
      cui_nav_opts.group, 0, 0, 5,
      cui_nav_item(ui, "Home", .selected = true, .group = "pages");
      cui_nav_item(ui, "Accounts", .selected = true, .group = alt ? "users" : "pages"));
}

void chart_keys(void) {
  assert(zx_cui_engine_init(&engine));
  cui_set_reduced_motion(engine.ui, true);
  charts(engine.ui);
  zx_cui_engine_close(&engine);
}
