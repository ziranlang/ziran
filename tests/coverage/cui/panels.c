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

void panels(void) {
  assert(zx_cui_engine_init(&engine));
  cui_set_reduced_motion(engine.ui, true);
  jobs(engine.ui);
  diagnostics(engine.ui);
  coverage(engine.ui);
  traces(engine.ui);
  endpoints(engine.ui);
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
