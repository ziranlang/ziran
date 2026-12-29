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

#define SHOW(member, ...) COMPARE(member, 0, __VA_ARGS__)
#define COMPARE(member, click_y, ...) AT(member, 120, click_y, __VA_ARGS__)
#define AT(member, click_x, click_y, ...)                                              \
  do {                                                                                 \
    for (int pass = 0; pass < 3; pass++) {                                             \
      bool alt = pass == 1;                                                            \
      for (int frame = 0; frame < (click_y ? 3 : 2); frame++) {                        \
        if (click_y) {                                                                 \
          cui_input_mouse_move(ui, click_x, click_y);                                  \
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
static void adjustments(cui_ctx *ui);

static void differences(cui_ctx *ui);
static void conversation(cui_ctx *ui);

void panels(void) {
  assert(zx_cui_engine_init(&engine));
  cui_set_reduced_motion(engine.ui, true);
  conversation(engine.ui);
  differences(engine.ui);
  jobs(engine.ui);
  diagnostics(engine.ui);
  coverage(engine.ui);
  traces(engine.ui);
  endpoints(engine.ui);
  profiler(engine.ui);
  figures(engine.ui);
  adjustments(engine.ui);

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
  COMPARE(cui_api_endpoint.field, 90, cui_api_endpoint item = entry;                   \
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
  COMPARE(cui_api_param.field, 90, cui_api_param arg = param; if (alt) arg.field = v;  \
          cui_api_endpoint item = entry; item.params = &arg; int sel = 0;              \
          cui_api_explorer(ui, "api", &item, 1, .selected = &sel))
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

static void adjustments(cui_ctx *ui) {
  float gain = 32, lo = 15, hi = 65, ratio = .35f;
  const float bins[] = {1, 2, 3, 8, 4, 5}, levels[] = {.15f, .72f},
              ticks[] = {10, 40, 70};
  const char *names[] = {"North", "South", "East", "West"};
  const char *icons[] = {CUI_ICON_PLUS, CUI_ICON_X, CUI_ICON_CHECK, CUI_ICON_BOLD};
  bool picked[] = {true, true, true, false};
  bool none[4] = {0};
  int idx = 0;
  cui_color red = CUI_RGB(0xee2244), blue = CUI_RGB(0x1244ee),
            palette[] = {red, blue, CUI_RGB(0x55ee22)};
  bool locks[3] = {0};
  uint32_t seed = 5432;
  bool fixed = false;
  const cui_gradient_stop stops[] = {{0, red}, {1, blue}};
  const cui_aspect ratios[] = {{3, 2, "Wide"}, {1, 1, "Square"}, {2, 3, "Tall"}};
#define A_MULTI_SELECT(field, v)                                                       \
  SHOW(cui_multi_select_opts.field, cui_multi_select_opts o = {0};                     \
       if (alt) o.field = v;                                                           \
       cui_multi_select(ui, "pick", names, 4, picked, .field = o.field))
  A_MULTI_SELECT(label, "Area");

  A_MULTI_SELECT(max_chips, 1);
  A_MULTI_SELECT(width, CUI_PX(270));
  puts(
      "render-multi_select cui_multi_select cui_multi_select_ex cui_multi_select_opts");
#define A_WHEEL(field, v)                                                              \
  SHOW(cui_wheel_opts.field, cui_wheel_opts o = {0}; if (alt) o.field = v;             \
       cui_wheel_picker(ui, "spin", names, 4, &idx, .field = o.field))
  A_WHEEL(rows, 3);
  A_WHEEL(width, CUI_PX(180));
  A_WHEEL(loop, true);
  A_WHEEL(join_left, true);
  A_WHEEL(join_right, true);
  puts("render-wheel_picker cui_wheel_picker cui_wheel_picker_ex cui_wheel_opts");
#define A_RULER(field, v)                                                              \
  SHOW(cui_ruler_opts.field, cui_ruler_opts o = {0}; if (alt) o.field = v;             \
       cui_ruler_slider(ui, "Width", &gain, 0, 100, .field = o.field))
  A_RULER(step, 5);
  A_RULER(major_every, 3);
  A_RULER(spacing, 20);
  A_RULER(format, "%.3f");
  A_RULER(unit, "cm");
  A_RULER(width, CUI_PX(400));
  puts("render-ruler_slider cui_ruler_slider cui_ruler_slider_ex cui_ruler_opts");
#define A_HISTOGRAM(field, v)                                                          \
  SHOW(cui_histogram_opts.field, cui_histogram_opts o = {0}; if (alt) o.field = v;     \
       cui_histogram_slider(ui, "Range", bins, 6, &lo, &hi, 0, 100, .field = o.field))
  A_HISTOGRAM(height, 148);
  A_HISTOGRAM(format, "%.3f");
  puts("render-histogram_slider cui_histogram_slider cui_histogram_slider_ex "
       "cui_histogram_opts");
#define A_KNOB(field, v)                                                               \
  SHOW(cui_knob_opts.field, cui_knob_opts o = {0}; if (alt) o.field = v;               \
       cui_knob(ui, "gain", &gain, 1, 100, .field = o.field))
  A_KNOB(label, "Gain");
  A_KNOB(format, "%.2f");
  A_KNOB(unit, "dB");
  A_KNOB(size, 120);
  A_KNOB(bipolar, true);
  A_KNOB(log_scale, true);
  A_KNOB(hide_value, true);
  A_KNOB(disabled, true);
  A_KNOB(color, red);
  puts("render-knob cui_knob cui_knob_ex cui_knob_opts");
#define A_FADER(field, v)                                                              \
  SHOW(cui_fader_opts.field, cui_fader_opts o = {0}; if (alt) o.field = v;             \
       cui_fader(ui, "mix", &gain, 0, 100, .field = o.field))
  A_FADER(label, "Mix");
  A_FADER(format, "%.3f");
  A_FADER(unit, "dB");
  A_FADER(length, 235);
  A_FADER(horizontal, true);
  A_FADER(hide_value, true);
  A_FADER(disabled, true);
  puts("render-fader cui_fader cui_fader_ex cui_fader_opts");
#define A_LEVEL_METER(field, v)                                                        \
  SHOW(cui_level_meter_opts.field, cui_level_meter_opts o = {0}; if (alt) o.field = v; \
       cui_level_meter(ui, "meter", levels, 2, .field = o.field))
  A_LEVEL_METER(min_db, -30);
  A_LEVEL_METER(max_db, 12);
  A_LEVEL_METER(length, 224);
  A_LEVEL_METER(thickness, 25);
  A_LEVEL_METER(horizontal, true);
  A_LEVEL_METER(scale, true);
  A_LEVEL_METER(segmented, true);
  puts("render-level_meter cui_level_meter cui_level_meter_ex cui_level_meter_opts");
#define A_SIGNATURE(field, v)                                                          \
  SHOW(cui_signature_opts.field, cui_signature_opts o = {0}; if (alt) o.field = v;     \
       cui_signature_pad(ui, "sign", .field = o.field))
  A_SIGNATURE(width, CUI_PX(440));
  A_SIGNATURE(height, 220);
  A_SIGNATURE(placeholder, "Initials");
  puts(
      "render-signature_pad cui_signature_pad cui_signature_pad_ex cui_signature_opts");
#define A_DROPZONE(field, v)                                                           \
  SHOW(cui_dropzone_opts.field, cui_dropzone_opts o = {0}; if (alt) o.field = v;       \
       cui_dropzone(ui, "upload", .field = o.field))
  A_DROPZONE(title, "Import");
  A_DROPZONE(description, "Choose");
  A_DROPZONE(icon, CUI_ICON_PLUS);
  A_DROPZONE(height, 210);
  A_DROPZONE(width, CUI_PX(450));
  A_DROPZONE(compact, true);
  puts("render-dropzone cui_dropzone cui_dropzone_ex cui_dropzone_opts");
#define A_STATUS_TAG(field, v)                                                         \
  SHOW(cui_status_tag_opts.field, cui_status_tag_opts o = {0}; if (alt) o.field = v;   \
       cui_status_tag(ui, "Event", CUI_TAG_CUSTOM, .field = o.field))
  A_STATUS_TAG(size, CUI_SIZE_SM);

  A_STATUS_TAG(icon, CUI_ICON_PLUS);
  A_STATUS_TAG(tone, CUI_TONE_DANGER);
  puts("render-status_tag cui_status_tag cui_status_tag_ex cui_status_tag_opts");
#define A_RATIO_SLIDER(field, v)                                                       \
  SHOW(cui_ratio_slider_opts.field, cui_ratio_slider_opts o = {0};                     \
       if (alt) o.field = v;                                                           \
       cui_ratio_slider(ui, "Dry", "Wet", &ratio, .field = o.field))
  A_RATIO_SLIDER(tone, CUI_TONE_DANGER);
  A_RATIO_SLIDER(height, 60);
  A_RATIO_SLIDER(width, CUI_PX(410));
  A_RATIO_SLIDER(disabled, true);
  puts(
      "render-ratio_slider cui_ratio_slider cui_ratio_slider_ex cui_ratio_slider_opts");
#define A_GRADIENT_SLIDER(field, v)                                                    \
  SHOW(cui_gradient_slider_opts.field, cui_gradient_slider_opts o = {0};               \
       if (alt) o.field = v;                                                           \
       cui_gradient_slider(ui, "Light", &gain, 0, 100, .field = o.field))
  A_GRADIENT_SLIDER(track, CUI_GRADIENT_TEMPERATURE);
  A_GRADIENT_SLIDER(format, "%.3f");
  A_GRADIENT_SLIDER(value, "Medium");
  A_GRADIENT_SLIDER(swatch, true);
  A_GRADIENT_SLIDER(tool, CUI_ICON_PLUS);
  A_GRADIENT_SLIDER(plain, true);
  A_GRADIENT_SLIDER(disabled, true);
  puts("render-gradient_slider cui_gradient_slider cui_gradient_slider_ex "
       "cui_gradient_slider_opts");
#define A_STEP_SLIDER(field, v)                                                        \
  SHOW(cui_step_slider_opts.field, cui_step_slider_opts o = {0}; if (alt) o.field = v; \
       cui_step_slider(ui, "Step", &idx, 0, 3, .field = o.field))
  A_STEP_SLIDER(labels, names);
  A_STEP_SLIDER(format, "%03d");
  A_STEP_SLIDER(value, "First");
  A_STEP_SLIDER(tool, CUI_ICON_PLUS);
  A_STEP_SLIDER(plain, true);
  A_STEP_SLIDER(disabled, true);
  puts("render-step_slider cui_step_slider cui_step_slider_ex cui_step_slider_opts");
#define A_PALETTE_STRIP(field, v)                                                      \
  SHOW(cui_palette_strip_opts.field, cui_palette_strip_opts o = {0};                   \
       if (alt) o.field = v;                                                           \
       cui_palette_strip(ui, "Swatches", palette, locks, 3, .field = o.field))
  A_PALETTE_STRIP(value, "RGB");
  A_PALETTE_STRIP(no_shuffle, true);
  A_PALETTE_STRIP(height, 78);
  A_PALETTE_STRIP(plain, true);
  puts("render-palette_strip cui_palette_strip cui_palette_strip_ex "
       "cui_palette_strip_opts");
#define A_ASPECT_PICKER(field, v)                                                      \
  SHOW(cui_aspect_picker_opts.field, cui_aspect_picker_opts o = {0};                   \
       if (alt) o.field = v; cui_aspect_picker(ui, "Ratio", &idx, .field = o.field))
  A_ASPECT_PICKER(custom, true);
  A_ASPECT_PICKER(base, 720);
  A_ASPECT_PICKER(value, "Crop");
  A_ASPECT_PICKER(plain, true);
  puts("render-aspect_picker cui_aspect_picker cui_aspect_picker_ex "
       "cui_aspect_picker_opts");
#define A_OPTION_ACTION(field, v)                                                      \
  SHOW(cui_option_action_opts.field, cui_option_action_opts o = {0};                   \
       if (alt) o.field = v; cui_option_action(ui, "Choose", names, 4, &idx,           \
                                               CUI_ICON_PLUS, .field = o.field))
  A_OPTION_ACTION(action_on, true);
  A_OPTION_ACTION(action_disabled, true);
  A_OPTION_ACTION(value, "Mode");
  A_OPTION_ACTION(plain, true);
  puts("render-option_action cui_option_action cui_option_action_ex "
       "cui_option_action_opts");
#define A_SEED_FIELD(field, v)                                                         \
  SHOW(cui_seed_field_opts.field, cui_seed_field_opts o = {0}; if (alt) o.field = v;   \
       cui_seed_field(ui, "Seed", &seed, &fixed, .field = o.field))
  A_SEED_FIELD(value, "Randomize");
  A_SEED_FIELD(random_text, "Shuffle");
  A_SEED_FIELD(plain, true);
  puts("render-seed_field cui_seed_field cui_seed_field_ex cui_seed_field_opts");

  SHOW(cui_multi_select_opts.placeholder,
       cui_multi_select(ui, "empty", names, 4, none,
                        .placeholder = alt ? "Region" : "Pick"));
  SHOW(cui_fader_opts.meter,
       cui_fader(ui, "mix", &gain, 0, 100, .meter = alt ? levels : NULL,
                 .meter_channels = 2));
  SHOW(cui_fader_opts.meter_channels,
       cui_fader(ui, "mix", &gain, 0, 100, .meter = levels,
                 .meter_channels = alt ? 2 : 1));
  SHOW(cui_fader_opts.ticks, cui_fader(ui, "mix", &gain, 0, 100,
                                       .ticks = alt ? ticks : NULL, .tick_count = 3));
  SHOW(cui_fader_opts.tick_count,
       cui_fader(ui, "mix", &gain, 0, 100, .ticks = ticks, .tick_count = alt ? 3 : 1));
  SHOW(cui_gradient_slider_opts.color,
       cui_gradient_slider(ui, "Alpha", &gain, 0, 100, .track = CUI_GRADIENT_OPACITY,
                           .color = alt ? blue : red));
  SHOW(cui_gradient_slider_opts.tool_on,
       cui_gradient_slider(ui, "Light", &gain, 0, 100, .tool = CUI_ICON_PLUS,
                           .tool_on = alt));
  SHOW(cui_gradient_slider_opts.stops,
       cui_gradient_slider(ui, "Light", &gain, 0, 100, .stops = alt ? stops : NULL,
                           .stop_count = 2));
  SHOW(cui_gradient_slider_opts.stop_count,
       cui_gradient_slider(ui, "Light", &gain, 0, 100, .stops = stops,
                           .stop_count = alt ? 2 : 0));
  SHOW(cui_step_slider_opts.tool_on,
       cui_step_slider(ui, "Step", &idx, 0, 3, .tool = CUI_ICON_PLUS, .tool_on = alt));
  SHOW(cui_aspect_picker_opts.ratios,
       cui_aspect_picker(ui, "Ratio", &idx, .ratios = alt ? ratios : NULL, .count = 3));
  SHOW(cui_aspect_picker_opts.count,
       cui_aspect_picker(ui, "Ratio", &idx, .ratios = ratios, .count = alt ? 2 : 3));
  SHOW(cui_aspect_picker_opts.custom_label,
       cui_aspect_picker(ui, "Ratio", &idx, .custom = true,
                         .custom_label = alt ? "Free" : "Custom"));
  fixed = true;
  SHOW(cui_seed_field_opts.fixed_text,
       cui_seed_field(ui, "Seed", &seed, &fixed,
                      .fixed_text = alt ? "Locked" : "Fixed"));

  const cui_gradient_track tracks[] = {CUI_GRADIENT_HUE, CUI_GRADIENT_TEMPERATURE,
                                       CUI_GRADIENT_OPACITY};
  const cui_color expected[] = {CUI_RGB(0xff0000), CUI_RGB(0x5b8def),
                                CUI_RGBA(0xee224400)};
  for (int i = 0; i < 3; i++) {
    begin(20000 + i);
    float pos = 0;
    cui_color result = {0};
    cui_gradient_slider(ui, "Track", &pos, 0, 1, .track = tracks[i], .color = red,
                        .color_out = &result);
    assert(!memcmp(&result, &expected[i], sizeof result));
    finish();
  }
  puts("gradient-start cui_gradient_track CUI_GRADIENT_HUE CUI_GRADIENT_TEMPERATURE "
       "CUI_GRADIENT_OPACITY cui_gradient_slider_opts.color_out");
  const cui_tag_status status[] = {
      CUI_TAG_PENDING, CUI_TAG_IN_PROGRESS, CUI_TAG_SUBMITTED, CUI_TAG_IN_REVIEW,
      CUI_TAG_SUCCESS, CUI_TAG_FAILED,      CUI_TAG_EXPIRED,   CUI_TAG_CUSTOM};
  const cui_loader_style styles[] = {CUI_LOADER_DOTS, CUI_LOADER_BARS, CUI_LOADER_PULSE,
                                     CUI_LOADER_ORBIT, CUI_LOADER_GRID};
  static unsigned char rows[8][64][W][4];
  for (int i = 0; i < 8; i++) {
    begin(21000 + i);
    cui_status_tag(ui, NULL, status[i]);
    finish();
    for (int j = 0; j < i; j++) {
      assert(memcmp(rows[j], surface, sizeof rows[j]));
    }
    memcpy(rows[i], surface, sizeof rows[i]);
  }
  // All loaders share one clock sample. The last three boxes are controls
  // for repeatability, size and color, respectively.
  begin(21100);
  cui_row(ui, .gap = 0) {
    for (int i = 0; i < 8; i++) {
      cui_box(ui, .width = CUI_PX(90), .height = CUI_PX(64)) {
        cui_loader(ui, .style = styles[i < 5 ? i : 0], .size = i == 6 ? 24 : 52,
                   .color = i == 7 ? blue : red);
      }
    }
  }
  finish();
  int areas[8] = {0};
  for (int i = 0; i < 8; i++) {
    for (int y = 0; y < 64; y++) {
      memcpy(rows[i][y], &surface[y][i * 90], 90 * 4);
      for (int x = 0; x < 90; x++) {
        unsigned char *pixel = rows[i][y][x];
        areas[i] += i == 7 ? pixel[2] > pixel[0] + 25 : pixel[0] > pixel[2] + 25;
      }
    }
    assert(areas[i] > 10);
    if (i < 5) {
      for (int j = 0; j < i; j++) {
        bool different = false;
        for (int y = 0; y < 64; y++) {
          different |= memcmp(rows[j][y], rows[i][y], 90 * 4) != 0;
        }
        assert(different);
      }
    }
  }
  for (int y = 0; y < 64; y++) {
    assert(!memcmp(rows[0][y], rows[5][y], 90 * 4));
  }
  assert(areas[0] > 3 * areas[6]);
  puts("loader-controls cui_loader_opts.size cui_loader_opts.color");
  puts("loader-forms cui_loader cui_loader_ex cui_loader_opts cui_loader_opts.style "
       "cui_loader_style CUI_LOADER_DOTS CUI_LOADER_BARS CUI_LOADER_PULSE "
       "CUI_LOADER_ORBIT CUI_LOADER_GRID");
  puts("tag-defaults cui_tag_status CUI_TAG_PENDING CUI_TAG_IN_PROGRESS "
       "CUI_TAG_SUBMITTED CUI_TAG_IN_REVIEW CUI_TAG_SUCCESS CUI_TAG_FAILED "
       "CUI_TAG_EXPIRED CUI_TAG_CUSTOM");
  for (int f = 0; f < 3; f++) {
    cui_input_mouse_move(ui, 20, 44);
    if (f) {
      cui_input_mouse_button(ui, CUI_MOUSE_LEFT, f == 1);
    }
    begin(22000);
    assert(!cui_status_tag(ui, "Same", CUI_TAG_SUCCESS, .id = "a", .removable = true));
    assert(cui_status_tag(ui, "Same", CUI_TAG_SUCCESS, .id = "b", .removable = true) ==
           (f == 2));
    finish();
  }
  puts("tag-identity cui_status_tag_opts.id cui_status_tag_opts.removable");
  COMPARE(cui_multi_select_opts.icons, 16,
          cui_multi_select(ui, "select", names, 4, none, .icons = alt ? icons : NULL));
  COMPARE(cui_multi_select_opts.searchable, 16,
          cui_multi_select(ui, "select", names, 4, none, .searchable = alt));
}

static void differences(cui_ctx *ui) {
  const char before[] = "a\nb\nc\nd\n", after[] = "a\nx\ny\nc\n";
  cui_diff_hunk h[2];
  cui_diff_stats stats;
  assert(cui_diff_compute(before, 8, after, 8, 0, h, 2, &stats) == 2);
  assert(h[0].old_start == 1 && h[0].old_count == 1 && h[0].new_start == 1 &&
         h[0].new_count == 2);
  assert(h[1].old_start == 3 && h[1].old_count == 1 && h[1].new_start == 4 &&
         !h[1].new_count);
  assert(stats.old_lines == 4 && stats.new_lines == 4 && stats.added == 2 &&
         stats.removed == 2 && stats.hunks == 2 && !stats.approximate);
  assert(cui_diff_compute("a\r\nb", 4, "a\nb\n", 4, 0, h, 2, &stats) == 1);
  assert(cui_diff_compute("a\r\nb", 4, "a\nb\n", 4, CUI_DIFF_IGNORE_EOL, h, 2,
                          &stats) == 0);
  cui_diff_range old[3], newer[3];
  int n, m;
  assert(cui_diff_words("one blue sky", -1, "one red sky", -1, old, &n, newer, &m, 3));
  assert(n == 1 && m == 1 && old[0].start == 4 && old[0].length == 4 &&
         newer[0].start == 4 && newer[0].length == 3);
  puts(
      "line-edits cui_diff_compute cui_diff_hunk cui_diff_hunk.old_start "
      "cui_diff_hunk.new_start cui_diff_hunk.old_count cui_diff_hunk.new_count "
      "cui_diff_stats cui_diff_stats.added cui_diff_stats.removed cui_diff_stats.hunks "
      "cui_diff_stats.old_lines cui_diff_stats.new_lines CUI_DIFF_IGNORE_EOL "
      "cui_diff_words cui_diff_range cui_diff_range.start cui_diff_range.length");
  int current = -1;
  for (int f = 0; f < 5; f++) {
    begin(30000);
    if (f == 1) {
      current = 1;
    }
    cui_diff_result r = cui_diff_view(ui, "edits", before, after, .current = &current,
                                      .mode = f == 2 ? CUI_DIFF_INLINE : CUI_DIFF_SPLIT,
                                      .split_min_width = f == 3 ? 900 : 560);
    assert(r.added == 2 && r.removed == 2 && r.changes == 2 &&
           r.current == (f ? 1 : -1) && r.current_changed == (f == 1) &&
           r.recomputed == (f == 0));
    bool split = f != 2 && f != 3;
    assert(r.mode == (split ? CUI_DIFF_SPLIT : CUI_DIFF_INLINE));
    cui_diff_row rows[6];
    int count = cui_diff_view_rows(ui, "edits", rows, 0, 6);
    assert(count == (split ? 5 : 6));
    assert(rows[0].kind == CUI_DIFF_ROW_SAME && rows[0].change == -1);
    assert(rows[1].kind == (split ? CUI_DIFF_ROW_CHANGED : CUI_DIFF_ROW_REMOVED) &&
           rows[1].old_line == 1 && rows[1].new_line == (split ? 1 : -1));
    assert(rows[2].kind == CUI_DIFF_ROW_ADDED && rows[2].old_line == -1 &&
           rows[2].new_line == (split ? 2 : 1) && rows[2].change == 0);
    assert(rows[count - 1].kind == CUI_DIFF_ROW_REMOVED && rows[count - 1].change == 1);
    finish();
  }
  for (int f = 0; f < 3; f++) {
    begin(30001);
    cui_diff_result r = cui_diff_view(ui, "fold", "0\n1\n2\n3\n4\n5\n6\n7\nold\n",
                                      "0\n1\n2\n3\n4\n5\n6\n7\nnew\n", .context = f + 1,
                                      .no_fold = f == 2);
    cui_diff_row row;
    cui_diff_view_rows(ui, "fold", &row, 0, 1);
    assert(r.folds == (f != 2) && r.hidden == (f == 2 ? 0 : 7 - f) &&
           row.hidden == r.hidden &&
           row.kind == (f == 2 ? CUI_DIFF_ROW_SAME : CUI_DIFF_ROW_FOLD));
    finish();
  }
  puts("diff-rows cui_diff_view cui_diff_view_ex cui_diff_view_rows cui_diff_mode "
       "CUI_DIFF_SPLIT CUI_DIFF_INLINE cui_diff_opts cui_diff_opts.current "
       "cui_diff_opts.mode cui_diff_opts.split_min_width cui_diff_opts.context "
       "cui_diff_opts.no_fold cui_diff_result cui_diff_result.current "
       "cui_diff_result.current_changed cui_diff_result.added cui_diff_result.removed "
       "cui_diff_result.changes cui_diff_result.recomputed cui_diff_result.folds "
       "cui_diff_result.hidden cui_diff_result.mode cui_diff_row cui_diff_row_kind "
       "cui_diff_row.kind cui_diff_row.old_line cui_diff_row.new_line "
       "cui_diff_row.change cui_diff_row.hidden CUI_DIFF_ROW_SAME CUI_DIFF_ROW_CHANGED "
       "CUI_DIFF_ROW_ADDED CUI_DIFF_ROW_REMOVED CUI_DIFF_ROW_FOLD");
#define DIFF(field, v)                                                                 \
  SHOW(cui_diff_opts.field, cui_diff_opts o = {0}; if (alt) o.field = v;               \
       cui_diff_view(ui, "code", "int a = 1;\n", "int a = 2;\n", .field = o.field))
  DIFF(language, "c");
  DIFF(old_title, "old.c");
  DIFF(new_title, "new.c");
  DIFF(width, CUI_PX(420));
  DIFF(height, 190);
  DIFF(size, 20);
  SHOW(cui_diff_opts.ignore_eol,
       cui_diff_result r =
           cui_diff_view(ui, "endings", "a\r\nb", "a\nb\n", .ignore_eol = alt);
       assert(r.changes == !alt));
}

static void conversation(cui_ctx *ui) {
  const cui_color red = CUI_RGB(0xee2244);
  const char *copy = "**Start** with these steps";
  const char *long_text =
      "First line\nSecond line\nThird line\nFourth line\nFifth line\nSixth line";
  const char *md = "# Header\n\nNew **idea** and unfinished *word";
  int likes = 17, vote = 1, model = 0;
  bool liked = true, open = true;
  cui_plan_step plan[] = {{"Prepare", "Read notes", CUI_TASK_DONE},
                          {"Check", "Review", CUI_TASK_RUNNING}};
  cui_check_step steps[] = {{"Prepare", "Read notes", "Open", false},
                            {"Check", "Review", "Inspect", true}};
  const cui_prompt_suggestion suggestions[] = {{CUI_ICON_PLUS, "Add", "Insert"},
                                               {CUI_ICON_X, "Remove", "Delete"}};
  const cui_model models[] = {{"Quick", "Local", "New", CUI_ICON_PLUS},
                              {"Deep", "Remote", "Pro", CUI_ICON_X}};
  char text[100] = "";
  const char *attachments[] = {"notes.txt", "photo.jpg"};
  const float levels[] = {.1f, .8f, .3f, .65f, .95f};
#define B_MARKDOWN(field, v)                                                           \
  SHOW(cui_markdown_opts.field, cui_markdown_opts o = {0}; if (alt) o.field = v;       \
       cui_markdown(ui, "doc", md, .field = o.field))
  B_MARKDOWN(width, CUI_PX(90));
  B_MARKDOWN(length, 15);
  B_MARKDOWN(size, 22);
  B_MARKDOWN(color, red);
  B_MARKDOWN(streaming, true);
  B_MARKDOWN(compact, true);
  puts("render-markdown cui_markdown cui_markdown_ex cui_markdown_opts");
#define B_CHAT(field, v)                                                               \
  SHOW(cui_chat_opts.field, cui_chat_opts o = {0}; if (alt) o.field = v;               \
       cui_chat_message(ui, copy, .field = o.field))
  B_CHAT(mine, true);
  B_CHAT(author, "Ada");
  B_CHAT(grouped, true);
  B_CHAT(last_in_group, true);
  B_CHAT(markdown, true);
  puts("render-chat_message cui_chat_message cui_chat_message_ex cui_chat_opts");
#define B_COMMENT(field, v)                                                            \
  SHOW(cui_comment_opts.field, cui_comment_opts o = {0}; if (alt) o.field = v;         \
       cui_comment(ui, "comment", "Grace", copy, .field = o.field))
  B_COMMENT(time, "Yesterday");
  B_COMMENT(depth, 2);
  B_COMMENT(likes, &likes);
  B_COMMENT(liked, &liked);
  SHOW(cui_comment_opts.edited,
       cui_comment(ui, "comment", "Grace", copy, .time = "Today", .edited = alt));
  B_COMMENT(badge, "Author");
  puts("render-comment cui_comment cui_comment_ex cui_comment_opts");
#define B_TOOL_CALL(field, v)                                                          \
  SHOW(cui_tool_call_opts.field, cui_tool_call_opts o = {0}; if (alt) o.field = v;     \
       cui_tool_call(ui, "tool", "Lookup", .field = o.field))
  B_TOOL_CALL(status, CUI_TASK_FAILED);
  B_TOOL_CALL(icon, CUI_ICON_PLUS);
  B_TOOL_CALL(detail, "Sources");
  puts("render-tool_call cui_tool_call cui_tool_call_ex cui_tool_call_opts");
#define B_AGENT_PLAN(field, v)                                                         \
  SHOW(cui_agent_plan_opts.field, cui_agent_plan_opts o = {0}; if (alt) o.field = v;   \
       cui_agent_plan(ui, "plan", plan, 2, .field = o.field))
  B_AGENT_PLAN(title, "Steps");
  puts("render-agent_plan cui_agent_plan cui_agent_plan_ex cui_agent_plan_opts");
#define B_AGENT_STATUS(field, v)                                                       \
  SHOW(cui_agent_status_opts.field, cui_agent_status_opts o = {0};                     \
       if (alt) o.field = v; cui_agent_status(ui, "Working", .field = o.field))
  B_AGENT_STATUS(status, CUI_TASK_DONE);
  B_AGENT_STATUS(icon, CUI_ICON_X);
  B_AGENT_STATUS(seconds, 72);
  puts(
      "render-agent_status cui_agent_status cui_agent_status_ex cui_agent_status_opts");
  for (int pass = 0; pass < 3; pass++) {
    for (int frame = 0; frame < 24; frame++) {
      cui_input_mouse_move(ui, 12, 10);
      begin(4 * __LINE__ + pass);
      cui_context_meter(ui, "meter", 240, 500, .unit = pass == 1 ? "bytes" : "tokens");
      finish();
    }
    check(pass, "cui_context_opts.unit");
  }
  puts("render-context_meter cui_context_meter cui_context_meter_ex cui_context_opts");
#define B_RESPONSE_ACTIONS(field, v)                                                   \
  SHOW(cui_response_actions_opts.field, cui_response_actions_opts o = {0};             \
       if (alt) o.field = v; cui_response_actions(ui, "response", .field = o.field))
  B_RESPONSE_ACTIONS(copy_text, copy);
  B_RESPONSE_ACTIONS(vote, &vote);
  B_RESPONSE_ACTIONS(no_regenerate, true);
  B_RESPONSE_ACTIONS(no_share, true);
  puts("render-response_actions cui_response_actions cui_response_actions_ex "
       "cui_response_actions_opts");
#define B_PROMPT_SUGGESTIONS(field, v)                                                 \
  SHOW(cui_prompt_suggestions_opts.field, cui_prompt_suggestions_opts o = {0};         \
       if (alt) o.field = v;                                                           \
       cui_prompt_suggestions(ui, "prompts", suggestions, 2, .field = o.field))
  B_PROMPT_SUGGESTIONS(columns, 1);
  puts("render-prompt_suggestions cui_prompt_suggestions cui_prompt_suggestions_ex "
       "cui_prompt_suggestions_opts");
#define B_MODEL_PICKER(field, v)                                                       \
  SHOW(cui_model_picker_opts.field, cui_model_picker_opts o = {0};                     \
       if (alt) o.field = v;                                                           \
       cui_model_picker(ui, "models", models, 2, &model, .field = o.field))
  B_MODEL_PICKER(ghost, true);
  puts(
      "render-model_picker cui_model_picker cui_model_picker_ex cui_model_picker_opts");
#define B_COMPOSER(field, v)                                                           \
  SHOW(cui_composer_opts.field, cui_composer_opts o = {0}; if (alt) o.field = v;       \
       cui_chat_composer(ui, "draft", text, sizeof text, .field = o.field))
  B_COMPOSER(placeholder, "Question");
  B_COMPOSER(busy, true);
  B_COMPOSER(width, CUI_PX(430));
  B_COMPOSER(mic, true);
  B_COMPOSER(recording, true);
  puts("render-chat_composer cui_chat_composer cui_chat_composer_ex cui_composer_opts");
#define B_VOICE_ORB(field, v)                                                          \
  SHOW(cui_voice_orb_opts.field, cui_voice_orb_opts o = {0}; if (alt) o.field = v;     \
       cui_voice_orb(ui, "orb", CUI_VOICE_IDLE, .5f, .field = o.field))
  B_VOICE_ORB(size, 96);
  B_VOICE_ORB(color, red);
  puts("render-voice_orb cui_voice_orb cui_voice_orb_ex cui_voice_orb_opts");
#define B_EXPANDABLE_TEXT(field, v)                                                    \
  SHOW(cui_expandable_text_opts.field, cui_expandable_text_opts o = {0};               \
       if (alt) o.field = v;                                                           \
       cui_expandable_text(ui, "long", long_text, .field = o.field))
  B_EXPANDABLE_TEXT(lines, 1);
  B_EXPANDABLE_TEXT(size, 23);
  B_EXPANDABLE_TEXT(color, red);
  B_EXPANDABLE_TEXT(fade_to, red);
  puts("render-expandable_text cui_expandable_text cui_expandable_text_ex "
       "cui_expandable_text_opts");
#define B_BANNER(field, v)                                                             \
  SHOW(cui_banner_opts.field, cui_banner_opts o = {0}; if (alt) o.field = v;           \
       cui_banner(ui, "Notice", &open, .field = o.field))
  B_BANNER(tone, CUI_TONE_DANGER);
  B_BANNER(icon, CUI_ICON_X);
  B_BANNER(action, "Details");
  B_BANNER(dismissible, true);
  puts("render-banner cui_banner cui_banner_ex cui_banner_opts");
#define B_COUNTDOWN(field, v)                                                          \
  SHOW(cui_countdown_opts.field, cui_countdown_opts o = {0}; if (alt) o.field = v;     \
       cui_countdown(ui, "timer", 192345, .field = o.field))
  B_COUNTDOWN(hide_days, true);
  B_COUNTDOWN(compact, true);
  puts("render-countdown cui_countdown cui_countdown_ex cui_countdown_opts");
#define B_CHECKLIST(field, v)                                                          \
  SHOW(cui_checklist_opts.field, cui_checklist_opts o = {0}; if (alt) o.field = v;     \
       cui_checklist(ui, "tasks", steps, 2, .field = o.field))
  B_CHECKLIST(title, "Setup");
  B_CHECKLIST(description, "Configure");
  puts("render-checklist cui_checklist cui_checklist_ex cui_checklist_opts");

  SHOW(cui_chat_opts.time,
       cui_chat_message(ui, copy, .author = "Ada", .time = alt ? "12:30" : NULL));
  SHOW(cui_chat_opts.status,
       cui_chat_message(ui, copy, .mine = true, .last_in_group = true,
                        .status = alt ? "Read" : NULL));
  SHOW(cui_tool_call_opts.seconds,
       cui_tool_call(ui, "tool", "Search", .status = CUI_TASK_DONE,
                     .seconds = alt ? 75 : 0));
  COMPARE(cui_tool_call_opts.input, 20,
          cui_tool_call(ui, "tool", "Search", .input = alt ? "name" : "query"));
  COMPARE(cui_tool_call_opts.output, 20,
          cui_tool_call(ui, "tool", "Search", .output = alt ? "value" : "result"));
#define STEP(field, v)                                                                 \
  SHOW(cui_check_step.field, cui_check_step item = steps[0]; if (alt) item.field = v;  \
       cui_checklist(ui, "todo", &item, 1))
  STEP(title, "Begin");
  STEP(description, "First");
  STEP(action, "Edit");
  STEP(done, true);
#define PLAN(field, v)                                                                 \
  SHOW(cui_plan_step.field, cui_plan_step item = plan[1]; if (alt) item.field = v;     \
       cui_agent_plan(ui, "steps", &item, 1))
  PLAN(title, "Finish");
  PLAN(detail, "Review files");
  PLAN(status, CUI_TASK_FAILED);
#define PROMPT(field, v)                                                               \
  SHOW(cui_prompt_suggestion.field, cui_prompt_suggestion item = suggestions[0];       \
       if (alt) item.field = v; cui_prompt_suggestions(ui, "suggest", &item, 1))
  PROMPT(icon, CUI_ICON_X);
  PROMPT(title, "Replace");
  PROMPT(detail, "Create");
#define PERSON(field, v)                                                               \
  SHOW(cui_presence_user.field,                                                        \
       cui_presence_user person = {.name = "Ada", .color = red};                       \
       if (alt) person.field = v; cui_presence(ui, "who", &person, 1, 3, 48))
  PERSON(name, "Grace");
  PERSON(color, CUI_RGB(0x1244ee));
  PERSON(idle, true);
  SHOW(cui_source.title,
       cui_source item = {alt ? "Docs" : "Help", "https://ziran-lang.org", NULL};
       cui_source_list(ui, "source", &item, 1));
  SHOW(cui_source.url,
       cui_source item = {"Docs", alt ? "https://waozi.xyz" : "https://ziran-lang.org",
                          NULL};
       cui_source_list(ui, "source", &item, 1));
  puts("content-data cui_presence cui_presence_user cui_source cui_source_list "
       "cui_plan_step cui_check_step cui_prompt_suggestion");
#define PLAYER(field, v)                                                               \
  SHOW(cui_now_playing.field, cui_now_playing np = {.title = "Title",                  \
                                                    .artist = "Artist",                \
                                                    .duration = 180,                   \
                                                    .position = 21};                   \
       if (alt) np.field = v; cui_now_playing(ui, "player", &np))
  PLAYER(title, "Music");
  PLAYER(artist, "Artist name");
  PLAYER(art_color, red);
  PLAYER(duration, 240);
  PLAYER(position, 96);
  PLAYER(playing, true);
  SHOW(cui_now_playing_opts.width, cui_now_playing np = {.title = "Title"};
       cui_now_playing(ui, "play", &np, .width = alt ? CUI_PX(400) : CUI_FILL));
  SHOW(cui_now_playing_opts.compact, cui_now_playing np = {.title = "Title"};
       cui_now_playing(ui, "play", &np, .compact = alt));
  puts("player-options cui_now_playing cui_now_playing_ex cui_now_playing_opts");
#define DRAFT(field, v)                                                                \
  SHOW(cui_composer_opts.field, cui_composer_opts o = {.models = models,               \
                                                       .model_count = 2,               \
                                                       .model = &model,                \
                                                       .attachments = attachments,     \
                                                       .attachment_count = 2};         \
       if (alt) o.field = v; cui_chat_composer_ex(ui, "draft", text, sizeof text, &o))
  DRAFT(models, NULL);
  DRAFT(model_count, 0);
  DRAFT(attachment_count, 1);
  DRAFT(attachments, NULL);
  SHOW(cui_composer_opts.model, int current = alt ? 1 : 0;
       cui_chat_composer(ui, "draft", text, sizeof text, .model = &current,
                         .models = models, .model_count = 2));
  SHOW(cui_composer_opts.max_lines, char many[64] = "1\n2\n3\n4";
       cui_chat_composer(ui, "draft", many, sizeof many, .max_lines = alt ? 1 : 4));
#define RECORDING(field, v)                                                            \
  SHOW(cui_composer_opts.field, cui_composer_opts o = {.recording = true,              \
                                                       .levels = levels,               \
                                                       .level_count = 5,               \
                                                       .record_seconds = 6};           \
       if (alt) o.field = v; cui_chat_composer_ex(ui, "audio", text, sizeof text, &o))
  RECORDING(levels, NULL);
  RECORDING(level_count, 2);
  RECORDING(record_seconds, 150);
#define MODEL(field, v)                                                                \
  AT(cui_model.field, 24, 17, cui_model item = models[0]; if (alt) item.field = v;     \
     cui_model_picker(ui, "model", &item, 1, &model))
  MODEL(name, "Smart");
  MODEL(detail, "Other");
  MODEL(icon, CUI_ICON_X);
  MODEL(badge, "Beta");
  puts("picker-data cui_model");
}
