#include "scenes.h"
#include <sys/stat.h>
#include <unistd.h>

// native.py runs this executable inside its own temporary directory.
static void files(void) {
  assert(!mkdir("docs", 0700) && !mkdir("docs/sub", 0700));
  const char *names[] = {"docs/a.txt", "docs/b.csv", "docs/.secret"};
  for (int i = 0; i < 3; i++) {
    FILE *f = fopen(names[i], "wb");
    assert(f && fwrite("hello", 1, i + 2, f) == (size_t)i + 2 && !fclose(f));
  }
  char buf[128];
  cui_file_entry e[8];
  cui_file_list_fn list = cui_fs_list;
  assert(list(NULL, "docs/missing", e, 8, buf, sizeof buf, false) == -1);
  assert(list(NULL, "docs", e, 2, buf, sizeof buf, false) == 2);
  for (int hidden = 0; hidden < 2; hidden++) {
    int count = list(NULL, "docs", e, 8, buf, sizeof buf, hidden);
    assert(count == 3 + hidden);
    int mask = 0;
    for (int i = 0; i < count; i++) {
      assert(e[i].name >= buf && e[i].name < buf + sizeof buf);
      char path[180];
      snprintf(path, sizeof path, "docs/%s", e[i].name);
      struct stat st;
      assert(!stat(path, &st));
      assert(e[i].modified == st.st_mtime && e[i].modified > 0);
      if (e[i].dir) {
        assert(!strcmp(e[i].name, "sub") && !e[i].size);
        mask |= 8;
      } else {
        for (int j = 0; j < 3; j++) {
          if (!strcmp(names[j], path)) {
            assert(e[i].size == (unsigned)j + 2);
            mask |= 1 << j;
          }
        }
      }
    }
    assert(mask == (hidden ? 15 : 11));
  }
  puts("disk cui_fs_list cui_file_list_fn cui_file_entry cui_file_entry.dir "
       "cui_file_entry.name cui_file_entry.modified cui_file_entry.size");
}

typedef struct {
  int calls, limit;
  bool hidden;
  const char *path;
} Request;

static int listing(void *user, const char *path, cui_file_entry *out, int cap,
                   char *names, size_t len, bool hidden) {
  Request *r = user;
  assert(r && r->limit == cap && r->hidden == hidden && !strcmp(path, r->path));
  r->calls++;
  return cui_fs_list(NULL, path, out, cap, names, len, hidden);
}

static void browser(cui_ctx *ui) {
  const char *places[] = {"docs", "docs/sub"}, *other[] = {"docs", "docs/a.txt"};
#define FILES(field, value)                                                            \
  SHOW(cui_file_browser_opts.field, char path[128] = "docs";                           \
       cui_file_browser_opts o = {.max_entries = 8,                                    \
                                  .places = places,                                    \
                                  .place_count = 2};                                   \
       if (alt) o.field = value;                                                       \
       assert(!cui_file_browser_ex(ui, "dir", path, sizeof path, &o).error))
  FILES(width, CUI_PX(520));
  FILES(height, CUI_PX(220));
  FILES(hidden, true);
  FILES(filter, "*.csv");
  FILES(folders_only, true);
  FILES(no_places, true);
  FILES(places, other);
  FILES(place_count, 1);
  FILES(max_entries, 1);
  begin(5100);
  char missing[128] = "docs/missing";
  assert(cui_file_browser(ui, "bad", missing, sizeof missing, .no_places = true).error);
  finish();
  for (int file = 0; file < 2; file++) {
    char path[128] = "docs";
    Request r = {.limit = 7, .hidden = true, .path = "docs"};
    for (int f = 0; f < 5; f++) {
      if (f == 2 || f == 3) {
        cui_input_key(ui, file ? CUI_KEY_END : CUI_KEY_HOME, f == 2, 0);
      }
      if (f == 4) {
        cui_input_key(ui, CUI_KEY_ENTER, true, 0);
      }
      begin(5110 + file);
      cui_file_browser_result result = cui_file_browser(
          ui, "browse", path, sizeof path, .list = listing, .list_user = &r,
          .max_entries = 7, .hidden = true, .filter = "*.txt", .no_places = true);
      if (!f) {
        cui_focus_id(ui, cui_last_id(ui));
      }
      assert(result.navigated == (!file && f == 4));
      assert(!result.error);
      if (f == 3) {
        assert(result.selected &&
               !strcmp(result.selected, file ? "docs/a.txt" : "docs/sub"));
      }
      if (f == 4 && file) {
        assert(result.picked && !strcmp(result.picked, "docs/a.txt"));
      } else {
        assert(!result.picked);
      }
      finish();
    }
    cui_input_key(ui, CUI_KEY_ENTER, false, 0);
    assert(r.calls == 1 && !strcmp(path, file ? "docs" : "docs/sub"));
  }
  puts("browser cui_file_browser cui_file_browser_ex cui_file_browser_result "
       "cui_file_browser_result.selected cui_file_browser_result.picked "
       "cui_file_browser_result.navigated cui_file_browser_result.error "
       "cui_file_browser_opts cui_file_browser_opts.list "
       "cui_file_browser_opts.list_user");
}

static void picker(cui_ctx *ui) {
#define PICK(field, value, save_mode)                                                  \
  FRAMES(cui_file_picker_opts.field, 0, 0, 4, bool open = true; char out[128] = {0};   \
         cui_file_picker_opts opts = {.start = "docs",                                 \
                                      .save = save_mode,                               \
                                      .filter = "*.csv"};                              \
         if (alt) opts.field = value;                                                  \
         assert(!cui_file_picker_ex(ui, "pick", &open, out, sizeof out, &opts) &&      \
                open && !out[0]))
  PICK(title, "Import", false);
  PICK(filter, "*.txt", false);
  PICK(filter_label, "Tables", false);
  PICK(folders, true, false);
  PICK(save, true, false);
  PICK(name, "copy.csv", true);
  Request r = {.path = "docs/sub", .limit = 20000};
  bool open = true;
  char out[128] = {0};
  for (int f = 0; f < 5; f++) {
    if (f == 4) {
      cui_input_key(ui, CUI_KEY_ESCAPE, true, 0);
    }
    begin(5200);
    assert(!cui_file_picker(ui, "open", &open, out, sizeof out, .start = "docs/sub",
                            .list = listing, .list_user = &r));
    finish();
  }
  assert(!open && !out[0] && r.calls == 1);
  puts("file-dialog cui_file_picker cui_file_picker_ex cui_file_picker_opts "
       "cui_file_picker_opts.start cui_file_picker_opts.list "
       "cui_file_picker_opts.list_user");
}

void filesystem(void) {
  files();
  assert(zx_cui_engine_init(&engine));
  cui_set_reduced_motion(engine.ui, true);
  browser(engine.ui);
  picker(engine.ui);
  zx_cui_engine_close(&engine);
}
