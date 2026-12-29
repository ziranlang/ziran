#include "engine.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

// Give each case its own ID scope. Repeat the original after the variation
// so stale pixels and transient state cannot make an ignored field pass.
enum { W = 820, H = 360 };

typedef unsigned char Raster[H][W][4];
static Raster surface, reference;
static CuiEngine engine;

static void begin(int scope) {
  zx_cui_engine_begin(&engine, W, H, .016f, false);
  cui_push_id_int(engine.ui, scope);
}

static void finish(void) {
  cui_pop_id(engine.ui);
  zx_cui_engine_end(&engine);
  zx_cui_engine_render(&engine, surface, W, H, W * 4);
}

static void check(int pass, const char *name) {
  if (!pass) {
    memcpy(reference, surface, sizeof surface);
    return;
  }
  int changes = 0;
  for (int y = 0; y < H; y++) {
    for (int x = 0; x < W; x++) {
      changes += memcmp(surface[y][x], reference[y][x], 4) != 0;
    }
  }
  if (pass == 1 ? changes < 10 : changes != 0) {
    fprintf(stderr, "%s pass %d: %d changed pixels\n", name, pass, changes);
    assert(false);
  }
  if (pass == 2) {
    printf("panel-change %s\n", name);
  }
}

#define SHOW(member, ...) COMPARE(member, false, __VA_ARGS__)
#define COMPARE(member, expand, ...)                                                   \
  do {                                                                                 \
    for (int pass = 0; pass < 3; pass++) {                                             \
      bool alt = pass == 1;                                                            \
      for (int frame = 0; frame < (expand ? 3 : 2); frame++) {                         \
        if (expand) {                                                                  \
          cui_input_mouse_move(ui, 120, 90);                                           \
          if (frame)                                                                   \
            cui_input_mouse_button(ui, CUI_MOUSE_LEFT, frame == 1);                    \
        }                                                                              \
        begin(4 * __LINE__ + pass);                                                    \
        __VA_ARGS__;                                                                   \
        finish();                                                                      \
      }                                                                                \
      check(pass, #member);                                                            \
    }                                                                                  \
  } while (0)

static void jobs(cui_ctx *ui) {
  const char *stages[] = {"Build", "Test"};
  cui_pipeline_job job = {"Compile", 0, CUI_JOB_FAILED, 17, false};
  int selected = 0;
#define JOB(field, value)                                                              \
  SHOW(cui_pipeline_job.field, cui_pipeline_job j = job; if (alt) j.field = value;     \
       cui_pipeline(ui, "jobs", stages, 2, &j, 1))
  JOB(name, "Package");
  JOB(stage, 1);
  JOB(duration, 3601);
  JOB(allow_failure, true);
  SHOW(cui_pipeline_opts.width, cui_pipeline(ui, "jobs", stages, 2, &job, 1,
                                             .width = alt ? CUI_PX(360) : CUI_FILL));
  SHOW(cui_pipeline_opts.selected, cui_pipeline(ui, "jobs", stages, 2, &job, 1,
                                                .selected = alt ? &selected : NULL));
  static Raster states[6];
  const cui_job_status status[] = {CUI_JOB_PENDING, CUI_JOB_RUNNING, CUI_JOB_PASSED,
                                   CUI_JOB_FAILED,  CUI_JOB_SKIPPED, CUI_JOB_CANCELED};
  for (int i = 0; i < 6; i++) {
    job.status = status[i];
    begin(10000 + i);
    cui_pipeline(ui, "jobs", stages, 2, &job, 1);
    finish();
    for (int j = 0; j < i; j++) {
      assert(memcmp(states[j], surface, sizeof surface));
    }
    memcpy(states[i], surface, sizeof surface);
  }
  puts("job-states cui_pipeline_job cui_pipeline_job.status cui_pipeline_opts "
       "cui_pipeline cui_pipeline_ex cui_job_status CUI_JOB_PENDING CUI_JOB_RUNNING "
       "CUI_JOB_PASSED CUI_JOB_FAILED CUI_JOB_SKIPPED CUI_JOB_CANCELED");
  cui_test_item tests[] = {{"Suite", 0, CUI_JOB_FAILED, 0, NULL},
                           {"One", 1, CUI_JOB_PASSED, 2, NULL},
                           {"Two", 1, CUI_JOB_FAILED, 3, "Mismatch"},
                           {"Three", 1, CUI_JOB_SKIPPED, -1, NULL},
                           {"Four", 1, CUI_JOB_PASSED, 4, NULL}};
  for (int i = 0; i < 2; i++) {
    begin(10100 + i);
    cui_test_explorer_result r = cui_test_explorer(ui, "tests", tests, i ? 5 : 2);
    assert(r.total == (i ? 4 : 1) && r.passed == (i ? 2 : 1) && r.failed == i &&
           r.skipped == i);
    finish();
  }
  SHOW(cui_test_item.name, tests[1].name = alt ? "First" : "One";
       cui_test_explorer(ui, "tests", tests, 5));
  SHOW(cui_test_item.duration, tests[1].duration = alt ? 95 : 2;
       cui_test_explorer(ui, "tests", tests, 5));
  SHOW(cui_test_explorer_opts.width,
       cui_test_explorer(ui, "tests", tests, 5, .width = alt ? CUI_PX(500) : CUI_FILL));
  SHOW(cui_test_explorer_opts.height,
       cui_test_explorer(ui, "tests", tests, 5, .height = alt ? 145 : 300));
  puts("suite-counts cui_test_explorer cui_test_explorer_ex cui_test_item "
       "cui_test_item.status cui_test_item.depth cui_test_explorer_opts "
       "cui_test_explorer_result cui_test_explorer_result.passed "
       "cui_test_explorer_result.failed cui_test_explorer_result.skipped "
       "cui_test_explorer_result.total");
}

static void diagnostics(cui_ctx *ui) {
  cui_diagnostic d = {
      CUI_SEVERITY_ERROR, "Unused variable", "input.c", 8, 3, "cc", "W1"};
#define DIAG(field, v)                                                                 \
  SHOW(cui_diagnostic.field, cui_diagnostic item = d; if (alt) item.field = v;         \
       cui_problems_result r = cui_problems(ui, "lint", &item, 1);                     \
       assert(r.shown == 1))
  DIAG(file, "other.c");
  DIAG(message, "Missing name");
  DIAG(line, 123);
  DIAG(column, 16);
  DIAG(source, "clang");
  DIAG(code, "unused");
  SHOW(cui_problems_opts.width,
       cui_problems(ui, "lint", &d, 1, .width = alt ? CUI_PX(420) : CUI_FILL));
  SHOW(cui_problems_opts.height,
       cui_problems(ui, "lint", &d, 1, .height = alt ? 150 : 280));
  SHOW(cui_problems_opts.no_toolbar,
       cui_problems(ui, "lint", &d, 1, .no_toolbar = alt));
  const cui_severity severity[] = {CUI_SEVERITY_ERROR, CUI_SEVERITY_WARNING,
                                   CUI_SEVERITY_INFO, CUI_SEVERITY_HINT};
  static Raster icons[4];
  for (int i = 0; i < 4; i++) {
    d.severity = severity[i];
    begin(11000 + i);
    cui_problems(ui, "lint", &d, 1, .no_toolbar = true);
    finish();
    for (int j = 0; j < i; j++) {
      assert(memcmp(icons[j], surface, sizeof surface));
    }
    memcpy(icons[i], surface, sizeof surface);
  }
  puts("diagnostic-icons cui_diagnostic cui_diagnostic.severity cui_severity "
       "CUI_SEVERITY_ERROR CUI_SEVERITY_WARNING CUI_SEVERITY_INFO CUI_SEVERITY_HINT "
       "cui_problems cui_problems_ex cui_problems_opts cui_problems_result "
       "cui_problems_result.shown");
}

static void coverage(cui_ctx *ui) {
  cui_coverage_file files[] = {{"main.c", 10, 5, 10, 4, 5, 3},
                               {"layout.c", 30, 21, 4, 1, 8, 1}};
  for (int i = 0; i < 2; i++) {
    begin(12000 + i);
    cui_coverage_result r = cui_coverage(ui, "coverage", files, 1 + i);
    assert(r.lines == (i ? 65 : 50));
    finish();
  }
#define FILE_FIELD(field, v)                                                           \
  SHOW(cui_coverage_file.field, cui_coverage_file file = files[0];                     \
       if (alt) file.field = v; cui_coverage(ui, "coverage", &file, 1))
  FILE_FIELD(path, "source.c");
  FILE_FIELD(branches, 5);
  FILE_FIELD(branches_hit, 8);
  FILE_FIELD(functions, 10);
  FILE_FIELD(functions_hit, 5);
#define COVER(field, v)                                                                \
  SHOW(cui_coverage_opts.field, cui_coverage_opts o = {0}; if (alt) o.field = v;       \
       cui_coverage(ui, "coverage", files, 2, .field = o.field))
  COVER(width, CUI_PX(440));
  COVER(height, 98);
  COVER(low, 72);
  COVER(high, 60);
  COVER(plain, true);
  puts("weighted-coverage cui_coverage_file cui_coverage_file.lines "
       "cui_coverage_file.lines_hit cui_coverage_opts cui_coverage_result "
       "cui_coverage_result.lines cui_coverage cui_coverage_ex");
}

static void traces(cui_ctx *ui);
static void endpoints(cui_ctx *ui);

static void profiler(cui_ctx *ui);
static void figures(cui_ctx *ui);

void panels(void) {
  assert(zx_cui_engine_init(&engine));
  cui_set_reduced_motion(engine.ui, true);
  jobs(engine.ui);
  diagnostics(engine.ui);
  coverage(engine.ui);
  traces(engine.ui);
  endpoints(engine.ui);
  profiler(engine.ui);
  figures(engine.ui);
  zx_cui_engine_close(&engine);
}

static void traces(cui_ctx *ui) {
  const char *source[] = {"int main() {", "  return 17;", "}"};
  const char *other[] = {"int run() {", "  return 3;", "}"};
  cui_stack_frame trace = {"main", "src/main.c", 12, 3, false, source, 3, 11};
#define TRACE(field, v)                                                                \
  SHOW(cui_stack_frame.field, cui_stack_frame t = trace; if (alt) t.field = v;         \
       cui_stack_trace(ui, "trace", &t, 1))
  TRACE(function, "run");
  TRACE(file, "src/run.c");
  TRACE(line, 11);
  TRACE(column, 12);
  TRACE(external, true);
  TRACE(source, other);
  TRACE(source_count, 2);
  TRACE(source_first, 12);
#define STACK(field, v)                                                                \
  SHOW(cui_stack_trace_opts.field, cui_stack_trace_opts o = {0}; if (alt) o.field = v; \
       cui_stack_trace(ui, "trace", &trace, 1, .field = o.field))
  STACK(width, CUI_PX(370));
  STACK(title, "Type error");
  STACK(message, "Unexpected argument");
  STACK(lang, "c");
  puts("stack-source cui_stack_frame cui_stack_trace cui_stack_trace_ex "
       "cui_stack_trace_opts");
  const cui_blame_commit base = {"5d1a8e6", "Ada", "Return code", 1700000000};
  const int map[] = {0, 0, 0};
#define COMMIT_FIELD(field, v)                                                         \
  SHOW(cui_blame_commit.field, cui_blame_commit c = base; if (alt) c.field = v;        \
       cui_blame(ui, "blame", source, map, 3, &c, 1, .now = 1700003600))
  COMMIT_FIELD(hash, "7869cfa");
  COMMIT_FIELD(author, "Grace");
  COMMIT_FIELD(time, 1699000000);
#define BLAME(field, v)                                                                \
  SHOW(cui_blame_opts.field, cui_blame_opts o = {.now = 1700003600};                   \
       if (alt) o.field = v; cui_blame_ex(ui, "blame", source, map, 3, &base, 1, &o))
  BLAME(width, CUI_PX(350));
  BLAME(height, 120);
  BLAME(first_line, 243);
  BLAME(lang, "c");
  BLAME(now, 1700300000);
  puts("blame-source cui_blame_commit cui_blame_opts cui_blame cui_blame_ex");
}

static void endpoints(cui_ctx *ui) {
  const char *envs[] = {"Test", "Live"};
  cui_feature_flag flag = {.key = "editor",
                           .description = "Edit sources",
                           .on = {true, false},
                           .rollout = {20, 0}};
#define FLAG(field, v)                                                                 \
  SHOW(cui_feature_flag.field, cui_feature_flag item = flag; if (alt) item.field = v;  \
       cui_feature_flags(ui, "flags", &item, 1, envs, 2))
  FLAG(key, "console");
  FLAG(description, "Open terminal");
  SHOW(cui_feature_flag.on, flag.on[1] = alt;
       cui_feature_flags(ui, "flags", &flag, 1, envs, 2));
  SHOW(cui_feature_flag.rollout, flag.rollout[0] = alt ? 75 : 20;
       cui_feature_flags(ui, "flags", &flag, 1, envs, 2));
  SHOW(cui_feature_flags_opts.width,
       cui_feature_flags(ui, "flags", &flag, 1, envs, 2,
                         .width = alt ? CUI_PX(300) : CUI_FILL));
  SHOW(cui_feature_flags_opts.height,
       cui_feature_flags(ui, "flags", &flag, 1, envs, 2, .height = alt ? 220 : 112));
  puts("rollout cui_feature_flags cui_feature_flags_ex cui_feature_flags_opts "
       "cui_feature_flag");
  cui_set_click_on_press(ui, false);
  const cui_api_param param = {"limit", "query", "number", false, "Result count"};
  const cui_api_param other = {"page", "query", "number", false, "Page number"};
  cui_api_endpoint entry = {"GET", "/files/{id}", "List files", "Files", false, &param,
                            1};
#define ENDPOINT(field, v)                                                             \
  COMPARE(cui_api_endpoint.field, true, cui_api_endpoint item = entry;                 \
          if (alt) item.field = v; int sel = 0;                                        \
          cui_api_explorer(ui, "api", &item, 1, .selected = &sel))
  ENDPOINT(method, "PUT");
  ENDPOINT(path, "/source");
  ENDPOINT(summary, "Open source");
  ENDPOINT(tag, "Documents");
  ENDPOINT(deprecated, true);
  ENDPOINT(params, &other);
  ENDPOINT(param_count, 0);
#define PARAM(field, v)                                                                \
  COMPARE(cui_api_param.field, true, cui_api_param arg = param;                        \
          if (alt) arg.field = v; cui_api_endpoint item = entry; item.params = &arg;   \
          int sel = 0; cui_api_explorer(ui, "api", &item, 1, .selected = &sel))
  PARAM(name, "offset");
  PARAM(in, "path");
  PARAM(type, "string");
  PARAM(required, true);
  PARAM(description, "Starting offset");
  SHOW(cui_api_explorer_opts.width,
       cui_api_explorer(ui, "api", &entry, 1, .width = alt ? CUI_PX(410) : CUI_FILL));
  SHOW(cui_api_explorer_opts.height,
       cui_api_explorer(ui, "api", &entry, 1, .height = alt ? 180 : 300));
  SHOW(cui_api_explorer_opts.selected, int sel = alt ? 0 : -1;
       cui_api_explorer_result r =
           cui_api_explorer(ui, "api", &entry, 1, .selected = &sel);
       assert(r.selected == (alt ? 0 : -1)));
  puts("endpoint-details cui_api_explorer cui_api_explorer_ex cui_api_explorer_opts "
       "cui_api_endpoint cui_api_param cui_api_explorer_result "
       "cui_api_explorer_result.selected");
}

static void profiler(cui_ctx *ui) {
  assert(cui_path_has_extension("dir/a.PnG", "*.jpg; *.png"));
  assert(!cui_path_has_extension("dir.png/name", "png"));
  assert(!cui_path_has_extension("dir.png\\name", "png"));
  assert(!cui_path_has_extension("name.pngx", ".png"));
  char task[] = "- [ ] Ready";
  cui_markdown_result toggle = {.task_offset = 3, .task_checked = true};
  assert(cui_markdown_apply_task(task, &toggle) && !strcmp(task, "- [x] Ready"));
  toggle.task_checked = false;
  assert(cui_markdown_apply_task(task, &toggle) && task[3] == ' ');
  toggle.task_offset = 4;
  assert(!cui_markdown_apply_task(task, &toggle));
  puts("task-edit cui_markdown_apply_task cui_markdown_result "
       "cui_markdown_result.task_offset cui_markdown_result.task_checked "
       "cui_path_has_extension");
  cui_flame_span flame[] = {
      {"late", 5, 7, 1, 2}, {"root", 0, 8, 0, 1}, {"early", 1, 3, 1, 3}};
  cui_flame_sort(flame, 3);
  assert(!strcmp(flame[0].name, "root") && !strcmp(flame[1].name, "early") &&
         !strcmp(flame[2].name, "late"));
  cui_trace_span spans[] = {{"worker", 0, 8, 1, 0, 2},
                            {"late", 5, 7, 0, 1, 3},
                            {"root", 0, 8, 0, 0, 1},
                            {"early", 1, 3, 0, 1, 4}};
  cui_trace_sort(spans, 4);
  assert(!strcmp(spans[0].name, "root") && !strcmp(spans[1].name, "early") &&
         !strcmp(spans[2].name, "late") && !strcmp(spans[3].name, "worker"));
  cui_trace_track tracks[] = {{"Main", false}, {"Worker", false}};
  cui_trace_view trace = {.start = 0, .end = 8};
  cui_flame_view view = {.start = 0, .end = 8};
  int selected = -1;
  for (int f = 0; f < 4; f++) {
    begin(15000);
    tracks[0].collapsed = f == 3;
    cui_flame_graph(ui, "flame", flame, 3, &view, &selected, .height = 145,
                    .row_height = 26);
    cui_trace_view(ui, "trace", tracks, 2, spans, 4, &trace, &selected, .height = 205,
                   .row_height = 24);
    if (f) {
      cui_id id = cui_make_id(ui, "flame");
      cui_rect root = cui_flame_span_rect(ui, id, &flame[0]);
      cui_rect child = cui_flame_span_rect(ui, id, &flame[1]);
      assert(root.w > 600 && root.h == 25 && child.y == root.y + 26 &&
             child.w == root.w / 4 && child.x == root.x + root.w / 8);
      id = cui_make_id(ui, "trace");
      root = cui_trace_span_rect(ui, id, &spans[0]);
      child = cui_trace_span_rect(ui, id, &spans[2]);
      cui_rect worker = cui_trace_span_rect(ui, id, &spans[3]);
      assert(root.w > 400 && root.h == 23 && worker.y == root.y + (f == 3 ? 24 : 48));
      if (f == 3) {
        assert(!child.w);
      } else {
        assert(child.y == root.y + 24 && child.w == root.w / 4 &&
               child.x == root.x + root.w * 5 / 8);
      }
    }
    finish();
  }
  puts("profile-layout cui_flame_sort cui_flame_graph cui_flame_graph_ex "
       "cui_flame_span_rect cui_flame_span cui_flame_span.start cui_flame_span.end "
       "cui_flame_span.depth cui_flame_opts cui_flame_opts.row_height cui_trace_sort "
       "cui_trace_view cui_trace_view_ex cui_trace_span_rect cui_trace_track "
       "cui_trace_track.collapsed cui_trace_span cui_trace_span.track "
       "cui_trace_span.depth cui_trace_span.start cui_trace_span.end cui_trace_opts "
       "cui_trace_opts.row_height");
  const cui_color colors[] = {CUI_RGB(0xff3020), CUI_RGB(0x2070ff), CUI_RGB(0x20ff40)};
#define FLAME(option, v)                                                               \
  SHOW(cui_flame_opts.option, cui_flame_opts o = {.colors = colors, .color_count = 3}; \
       if (alt) o.option = v;                                                          \
       cui_flame_graph_ex(ui, "prof", flame, 3, &view, &selected, &o))
  FLAME(width, CUI_PX(500));
  FLAME(height, 150);
  FLAME(colors, NULL);
  FLAME(color_count, 1);
  SHOW(cui_flame_span.name, flame[1].name = alt ? "read" : "early";
       cui_flame_graph(ui, "prof", flame, 3, &view, &selected));
  SHOW(cui_flame_span.color_key, flame[1].color_key = alt ? 1 : 3; cui_flame_graph(
           ui, "prof", flame, 3, &view, &selected, .colors = colors, .color_count = 3));
  tracks[0].collapsed = false;
  cui_trace_marker marker = {"Pause", 4, CUI_TONE_DANGER};
  cui_trace_link link = {1, 3, CUI_TONE_INFO, 2, false};
#define TRACE_OPTION(field, v)                                                         \
  SHOW(cui_trace_opts.field, cui_trace_opts o = {.markers = &marker,                   \
                                                 .marker_count = 1,                    \
                                                 .links = &link,                       \
                                                 .link_count = 1,                      \
                                                 .colors = colors,                     \
                                                 .color_count = 3};                    \
       if (alt) o.field = v;                                                           \
       cui_trace_view_ex(ui, "prof", tracks, 2, spans, 4, &trace, &selected, &o))
  TRACE_OPTION(width, CUI_PX(540));
  TRACE_OPTION(height, 200);
  TRACE_OPTION(colors, NULL);
  TRACE_OPTION(color_count, 1);
  TRACE_OPTION(marker_count, 0);
  TRACE_OPTION(markers, NULL);
  TRACE_OPTION(links, NULL);
  TRACE_OPTION(link_count, 0);
#define TRACE_CHANGE(member, expr)                                                     \
  SHOW(member, expr;                                                                   \
       cui_trace_view(ui, "prof", tracks, 2, spans, 4, &trace, &selected,              \
                      .markers = &marker, .marker_count = 1, .links = &link,           \
                      .link_count = 1, .colors = colors, .color_count = 3))
  TRACE_CHANGE(cui_trace_span.name, spans[1].name = alt ? "parse" : "early");
  TRACE_CHANGE(cui_trace_span.color_key, spans[1].color_key = alt ? 2 : 4);
  TRACE_CHANGE(cui_trace_track.name, tracks[1].name = alt ? "Disk" : "Worker");
  TRACE_CHANGE(cui_trace_marker.time, marker.time = alt ? 3 : 4);
  TRACE_CHANGE(cui_trace_marker.tone,
               marker.tone = alt ? CUI_TONE_INFO : CUI_TONE_DANGER);
  TRACE_CHANGE(cui_trace_link.from, link.from = alt ? 2 : 1);
  TRACE_CHANGE(cui_trace_link.to, link.to = alt ? 2 : 3);
  TRACE_CHANGE(cui_trace_link.width, link.width = alt ? 5 : 2);
  TRACE_CHANGE(cui_trace_link.tone, link.tone = alt ? CUI_TONE_DANGER : CUI_TONE_INFO);
  TRACE_CHANGE(cui_trace_link.dashed, link.dashed = alt);
  TRACE_CHANGE(cui_trace_view.mark_end, trace.mark_end = alt ? 5 : 0);
  trace.mark_end = 5;
  TRACE_CHANGE(cui_trace_view.mark_start, trace.mark_start = alt ? 2 : 0);
  puts("trace-decoration cui_trace_marker cui_trace_link");
}

static void figures(cui_ctx *ui) {
  cui_input_mouse_move(ui, 800, 350);
  const char *names[] = {"North", "South", "East", "West"};
  const float samples[] = {8, 3, 7, 4, 6, 5, 9, 11};
  const float second[] = {2, 7, 4, 3};
  const cui_color red = CUI_RGB(0xee2244), blue = CUI_RGB(0x1244ee);
  const cui_color palette[] = {red, blue, CUI_RGB(0x77dd55), CUI_RGB(0xff55cc)};
  cui_viz_item data[] = {{"North", 12}, {"East", 54}, {"South", 34}};
  const cui_viz_item rings[] = {{"Move", .67f}, {"Rest", .38f}};
  const cui_series series[] = {{"Today", samples, 4, red},
                               {"Yesterday", second, 4, blue}};
  const cui_sankey_link links[] = {{0, 2, 5}, {1, 2, 3}, {2, 3, 8}};
  const cui_vec2 points[] = {{1, 2}, {2, 6}, {3, 1}, {5, 4}};
  const cui_scatter_series scatter[] = {{"North", points, NULL, 4, blue},
                                        {"West", points + 1, second, 2, red}};
  const cui_gauge_band bands[] = {{40, CUI_TONE_SUCCESS, "Safe"},
                                  {100, CUI_TONE_DANGER, "Hot"}};
  const cui_candle candles[] = {
      {4, 10, 2, 8, 30}, {8, 9, 3, 4, 50}, {4, 9, 1, 7, 40}, {7, 8, 1, 3, 15}};
  const cui_date start = {2024, 1, 1};
  int selected = 1;
  SHOW(cui_viz_item.label, data[0].label = alt ? "Central" : "North";
       cui_bar_list(ui, "items", data, 3));
  SHOW(cui_viz_item.value, data[0].value = alt ? 33 : 12;
       cui_split_bar(ui, "items", data, 3));
  SHOW(cui_viz_item.color, data[0].color = alt ? red : blue;
       cui_split_bar(ui, "items", data, 3));
  data[0].color = CUI_TRANSPARENT;
  puts("item-values cui_viz_item");
#define V_COUNTER(field, v)                                                            \
  SHOW(cui_counter_opts.field, cui_counter_opts o = {0}; if (alt) o.field = v;         \
       cui_counter(ui, "value", 12345.67, .field = o.field))
  V_COUNTER(format, "%.3f");
  V_COUNTER(size, 29);
  V_COUNTER(font, CUI_FONT_MONO);
  V_COUNTER(color, red);
  V_COUNTER(group_thousands, true);
  puts("render-counter cui_counter cui_counter_ex cui_counter_opts");
#define V_HEATMAP(field, v)                                                            \
  SHOW(cui_heatmap_opts.field, cui_heatmap_opts o = {0}; if (alt) o.field = v;         \
       cui_heatmap(ui, "heat", samples, 2, 4, .field = o.field))
  V_HEATMAP(row_labels, names);
  V_HEATMAP(col_labels, names);
  V_HEATMAP(cell, 37);
  SHOW(cui_heatmap_opts.min,
       cui_heatmap(ui, "heat", samples, 2, 4, .min = alt ? 5 : 0, .max = 12));
  V_HEATMAP(max, 20);
  V_HEATMAP(color, red);
  V_HEATMAP(width, CUI_PX(80));
  puts("render-heatmap cui_heatmap cui_heatmap_ex cui_heatmap_opts");
#define V_CALENDAR_HEATMAP(field, v)                                                   \
  SHOW(cui_calendar_heatmap_opts.field, cui_calendar_heatmap_opts o = {0};             \
       if (alt) o.field = v;                                                           \
       cui_calendar_heatmap(ui, "days", start, samples, 8, .field = o.field))
  V_CALENDAR_HEATMAP(cell, 22);
  V_CALENDAR_HEATMAP(color, red);
  puts("render-calendar_heatmap cui_calendar_heatmap cui_calendar_heatmap_ex "
       "cui_calendar_heatmap_opts");
#define V_TREEMAP(field, v)                                                            \
  SHOW(cui_treemap_opts.field, cui_treemap_opts o = {0}; if (alt) o.field = v;         \
       cui_treemap(ui, "tree", data, 3, .field = o.field))
  V_TREEMAP(width, CUI_PX(440));
  V_TREEMAP(height, 167);
  V_TREEMAP(format, "%.3f");
  V_TREEMAP(selected, &selected);
  puts("render-treemap cui_treemap cui_treemap_ex cui_treemap_opts");
#define V_RADAR(field, v)                                                              \
  SHOW(cui_radar_opts.field, cui_radar_opts o = {0}; if (alt) o.field = v;             \
       cui_radar_chart(ui, "radar", series, 2, names, 4, .field = o.field))
  V_RADAR(size, 170);
  V_RADAR(max, 18);
  V_RADAR(no_legend, true);
  puts("render-radar_chart cui_radar_chart cui_radar_chart_ex cui_radar_opts");
#define V_FUNNEL(field, v)                                                             \
  SHOW(cui_funnel_opts.field, cui_funnel_opts o = {0}; if (alt) o.field = v;           \
       cui_funnel(ui, "flow", data, 3, .field = o.field))
  V_FUNNEL(width, CUI_PX(500));

  V_FUNNEL(color, red);
  puts("render-funnel cui_funnel cui_funnel_ex cui_funnel_opts");
#define V_SANKEY(field, v)                                                             \
  SHOW(cui_sankey_opts.field, cui_sankey_opts o = {0}; if (alt) o.field = v;           \
       cui_sankey(ui, "sankey", names, 4, links, 3, .field = o.field))
  V_SANKEY(width, CUI_PX(470));
  V_SANKEY(height, 170);
  V_SANKEY(node_width, 27);
  V_SANKEY(node_colors, palette);
  V_SANKEY(format, "%.3f");
  puts("render-sankey cui_sankey cui_sankey_ex cui_sankey_opts");
#define V_WAFFLE(field, v)                                                             \
  SHOW(cui_waffle_opts.field, cui_waffle_opts o = {0}; if (alt) o.field = v;           \
       cui_waffle(ui, "grid", data, 3, .field = o.field))
  V_WAFFLE(cell, 16);
  V_WAFFLE(columns, 7);
  V_WAFFLE(rows, 6);
  cui_input_mouse_move(ui, 8, 8);
  V_WAFFLE(format, "%.3f");
  V_HEATMAP(format, "%.3f");
  cui_input_mouse_move(ui, 800, 350);
  puts("render-waffle cui_waffle cui_waffle_ex cui_waffle_opts");
#define V_SPLIT_BAR(field, v)                                                          \
  SHOW(cui_split_bar_opts.field, cui_split_bar_opts o = {0}; if (alt) o.field = v;     \
       cui_split_bar(ui, "split", data, 3, .field = o.field))
  V_SPLIT_BAR(width, CUI_PX(470));
  V_SPLIT_BAR(height, 45);
  V_SPLIT_BAR(format, "%.3f");
  V_SPLIT_BAR(no_legend, true);
  puts("render-split_bar cui_split_bar cui_split_bar_ex cui_split_bar_opts");
#define V_BAR_LIST(field, v)                                                           \
  SHOW(cui_bar_list_opts.field, cui_bar_list_opts o = {0}; if (alt) o.field = v;       \
       cui_bar_list(ui, "bars", data, 3, .field = o.field))
  V_BAR_LIST(width, CUI_PX(470));
  V_BAR_LIST(format, "%.3f");
  V_BAR_LIST(max_rows, 2);
  V_BAR_LIST(keep_order, true);
  V_BAR_LIST(color, red);
  puts("render-bar_list cui_bar_list cui_bar_list_ex cui_bar_list_opts");
#define V_RINGS(field, v)                                                              \
  SHOW(cui_rings_opts.field, cui_rings_opts o = {0}; if (alt) o.field = v;             \
       cui_activity_rings(ui, "rings", rings, 2, .field = o.field))
  V_RINGS(size, 212);
  V_RINGS(thickness, 6);
  V_RINGS(center, "52");
  V_RINGS(legend, true);
  puts("render-activity_rings cui_activity_rings cui_activity_rings_ex cui_rings_opts");
#define V_SCATTER(field, v)                                                            \
  SHOW(cui_scatter_opts.field, cui_scatter_opts o = {0}; if (alt) o.field = v;         \
       cui_scatter_chart(ui, "scatter", scatter, 2, .field = o.field))
  V_SCATTER(width, CUI_PX(470));
  V_SCATTER(height, 167);
  V_SCATTER(x_label, "Time");
  V_SCATTER(y_label, "Cost");
  V_SCATTER(x_format, "%.3f");
  V_SCATTER(y_format, "%.3f");
  V_SCATTER(no_legend, true);
  puts("render-scatter_chart cui_scatter_chart cui_scatter_chart_ex cui_scatter_opts");
#define V_RADIAL_GAUGE(field, v)                                                       \
  SHOW(cui_radial_gauge_opts.field, cui_radial_gauge_opts o = {0};                     \
       if (alt) o.field = v;                                                           \
       cui_radial_gauge(ui, "gauge", 65, 0, 100, .field = o.field))
  V_RADIAL_GAUGE(label, "Temp");
  V_RADIAL_GAUGE(format, "%.3f");
  V_RADIAL_GAUGE(unit, "C");
  V_RADIAL_GAUGE(size, 230);
  V_RADIAL_GAUGE(sweep, 150);
  V_RADIAL_GAUGE(ticks, -1);
  V_RADIAL_GAUGE(show_target, true);
  // The compatibility flag never draws a needle. Automatic style must
  // coincide with an arc without bands and with segments when bands exist.
  static Raster styles[3];
  const cui_gauge_style shape[] = {CUI_GAUGE_ARC, CUI_GAUGE_SEGMENTS, CUI_GAUGE_RING};
  for (int i = 0; i < 3; i++) {
    for (int f = 0; f < (i == 2 ? 2 : 3); f++) {
      begin(16000 + i * 3 + f);
      cui_radial_gauge(ui, "style", 65, 0, 100,
                       .style = f == 2 ? CUI_GAUGE_AUTO : shape[i], .no_needle = f == 1,
                       .bands = i == 1 ? bands : NULL, .band_count = i == 1 ? 2 : 0);
      finish();
      if (!f) {
        memcpy(styles[i], surface, sizeof surface);
      } else {
        assert(!memcmp(styles[i], surface, sizeof surface));
      }
    }
    for (int j = 0; j < i; j++) {
      assert(memcmp(styles[j], styles[i], sizeof surface));
    }
  }
  puts("gauge-shape cui_gauge_style CUI_GAUGE_AUTO CUI_GAUGE_ARC CUI_GAUGE_SEGMENTS "
       "CUI_GAUGE_RING cui_radial_gauge_opts.no_needle");
#define BAND(field, v)                                                                 \
  SHOW(cui_gauge_band.field, cui_gauge_band ranges[2];                                 \
       memcpy(ranges, bands, sizeof ranges); if (alt) ranges[1].field = v;             \
       cui_radial_gauge(ui, "bands", 65, 0, 100, .bands = ranges, .band_count = 2))
  BAND(tone, CUI_TONE_INFO);
  BAND(name, "Alarm");
  SHOW(cui_gauge_band.to, cui_gauge_band ranges[2];
       memcpy(ranges, bands, sizeof ranges); ranges[0].to = alt ? 70 : 40;
       cui_radial_gauge(ui, "bands", 65, 0, 100, .bands = ranges, .band_count = 2));
  puts("band-label cui_gauge_band");
  V_RADIAL_GAUGE(style, CUI_GAUGE_SEGMENTS);
  V_RADIAL_GAUGE(detail, "Warm");
  V_RADIAL_GAUGE(color, red);
  puts(
      "render-radial_gauge cui_radial_gauge cui_radial_gauge_ex cui_radial_gauge_opts");
#define V_CANDLESTICK(field, v)                                                        \
  SHOW(cui_candlestick_opts.field, cui_candlestick_opts o = {0}; if (alt) o.field = v; \
       cui_candlestick(ui, "candle", candles, 4, .field = o.field))
  V_CANDLESTICK(width, CUI_PX(470));
  V_CANDLESTICK(height, 165);
  V_CANDLESTICK(labels, names);
  V_CANDLESTICK(format, "%.4f");
  V_CANDLESTICK(no_volume, true);
  V_CANDLESTICK(ohlc, true);
  V_CANDLESTICK(up, blue);
  V_CANDLESTICK(down, blue);
  puts("render-candlestick cui_candlestick cui_candlestick_ex cui_candlestick_opts");

  SHOW(cui_rings_opts.caption, cui_activity_rings(ui, "ring", rings, 2, .center = "52",
                                                  .caption = alt ? "Total" : NULL));
  SHOW(cui_radial_gauge_opts.target,
       cui_radial_gauge(ui, "temp", 65, 0, 100, .show_target = true,
                        .target = alt ? 45 : 80));
  SHOW(cui_radial_gauge_opts.bands,
       cui_radial_gauge(ui, "temp", 65, 0, 100, .bands = alt ? bands : NULL,
                        .band_count = 2));
  SHOW(cui_radial_gauge_opts.band_count,
       cui_radial_gauge(ui, "temp", 65, 0, 100, .bands = bands,
                        .band_count = alt ? 2 : 0));
  SHOW(cui_candlestick_opts.overlays,
       cui_candlestick(ui, "price", candles, 4, .overlays = alt ? series : NULL,
                       .overlay_count = 1));
  SHOW(cui_candlestick_opts.overlay_count,
       cui_candlestick(ui, "price", candles, 4, .overlays = series,
                       .overlay_count = alt ? 2 : 1));
#define CANDLE(field, v)                                                               \
  SHOW(cui_candle.field, cui_candle c[4]; memcpy(c, candles, sizeof c);                \
       if (alt) c[0].field = v; cui_candlestick(ui, "price", c, 4))
  CANDLE(open, 6);
  CANDLE(high, 13);
  CANDLE(low, 0);
  CANDLE(close, 6);
  CANDLE(volume, 9);
#define SERIES(field, v)                                                               \
  SHOW(cui_scatter_series.field, cui_scatter_series c[2];                              \
       memcpy(c, scatter, sizeof c); if (alt) c[0].field = v;                          \
       cui_scatter_chart(ui, "points", c, 2))
  const cui_vec2 shifted[] = {{2, 2}, {3, 1}, {5, 1}, {6, 4}};
  SERIES(name, "Central");
  SERIES(points, shifted);
  SERIES(sizes, samples);
  SERIES(count, 3);
  SERIES(color, red);
#define FLOW(field, v)                                                                 \
  SHOW(cui_sankey_link.field, cui_sankey_link l[3]; memcpy(l, links, sizeof l);        \
       if (alt) l[0].field = v; cui_sankey(ui, "flow", names, 4, l, 3))
  FLOW(value, 8);
  FLOW(from, 1);
  FLOW(to, 3);
  puts("chart-inputs cui_scatter_series cui_candle cui_sankey_link");
}
