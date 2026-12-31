#include "changes.h"
#include "engine.h"
#include "selection.h"
#include <assert.h>
#include <stdio.h>

/* Compute reference offsets from literal scalar widths, independently of
   either production conversion. Vary alignment across both word sizes. */
static void offsets(void) {
  static const char *const glyphs[] = {"é", "界", "😀", "a", "\n", "א", "\u0301", "🥥"};
  static const int widths[] = {2, 3, 4, 1, 1, 2, 2, 4};
  char field[512];
  int bytes[513], units[513];
  for (int pad = 0; pad < 64; pad++) {
    int n = 0, u = 0;
    bytes[0] = units[0] = 0;
    for (int i = -pad; i < 96; i++) {
      int k = i < 0 ? 3 : i % 8;
      memcpy(field + n, glyphs[k], widths[k]);
      n += widths[k];
      if (widths[k] == 4) {
        bytes[++u] = n;
      }
      bytes[++u] = n;
      units[n] = u;
    }
    bytes[u + 1] = n;
    for (int a = 0; a <= u + 1; a++) {
      assert(zx_cui_caret_position(field, bytes[a]) == units[bytes[a]]);
      for (int c = 0; c <= u + 1; c++) {
        int left, right;
        zx_cui_selection(field, n, a, c, &left, &right);
        assert(left == bytes[a] && right == bytes[c]);
      }
    }
    int left, right;
    zx_cui_selection(field, n, -1, 7, &left, &right);
    assert(left == bytes[7] && right == left);
    zx_cui_selection(field, n, 2, -1, &left, &right);
    assert(left == bytes[2] && right == n);
  }
}

/* Repeated four-byte leads fill a vector lane to 128 units. Shift them
   across run boundaries and test both halves of each surrogate pair. */
static void long_offsets(void) {
  char field[4096 + 16];
  for (int pad = 0; pad < 16; pad++) {
    memset(field, 'a', pad);
    for (int i = 0; i < 1024; i++) {
      memcpy(field + pad + 4 * i, "😀", 4);
    }
    int size = pad + 4096;
    for (int i = 0; i <= 4096; i++) {
      assert(zx_cui_caret_position(field, pad + i) == pad + 2 * ((i + 3) / 4));
    }
    for (int i = 0; i <= 2048; i++) {
      int j = 2048 - i, left, right;
      zx_cui_selection(field, size, pad + i, pad + j, &left, &right);
      assert(left == pad + 4 * ((i + 1) / 2));
      assert(right == pad + 4 * ((j + 1) / 2));
    }
    assert(zx_cui_byte_offset(field, size, INT32_MAX) == size);
  }
}

typedef struct {
  char clipboard[65536];
  cui_rect caret;
  int placements;
} Host;

static void copy(void *data, const char *text) {
  Host *host = data;
  assert(strlen(text) < sizeof host->clipboard);
  strcpy(host->clipboard, text);
}

static const char *paste(void *data) {
  return ((Host *)data)->clipboard;
}

static void position(void *data, cui_rect rect) {
  Host *host = data;
  host->caret = rect;
  host->placements++;
}

static void key(cui_ctx *ui, cui_key k, int mods) {
  cui_input_key(ui, k, true, mods);
  cui_input_key(ui, k, false, mods);
}

typedef struct {
  const char *id;
  char text[65536];
  size_t capacity;
  bool multiline, search, locked, password, disabled;
} Field;

static int draw(CuiEngine *e, Field *f) {
  cui_ctx *ui = e->ui;
  size_t cap = f->capacity ? f->capacity : sizeof f->text;
  zx_cui_engine_begin(e, 400, 200, 0.016f, false);
  int flags;
  if (f->multiline) {
    flags = cui_textarea(ui, f->id, f->text, cap, .autofocus = true, .height = 92,
                         .width = CUI_PX(260));
  } else if (f->search) {
    flags = cui_search(ui, f->id, f->text, cap, .autofocus = true);
  } else {
    flags =
        cui_input(ui, f->id, f->text, cap, .autofocus = true, .read_only = f->locked,
                  .password = f->password, .disabled = f->disabled);
  }
  zx_cui_engine_end(e);
  return flags;
}

static void step(CuiEngine *e, Field *f, cui_key k, int mods, int flags,
                 const char *expected) {
  if (k) {
    key(e->ui, k, mods);
  }
  int actual = draw(e, f);
  if (mods) {
    cui_input_key(e->ui, CUI_KEY_NONE, false, 0);
    assert(cui_key_mods(e->ui) == 0);
  }
  if (actual != flags || strcmp(f->text, expected)) {
    fprintf(stderr, "%s key %d: flags %d expected %d, got %zu bytes expected %zu\n",
            f->id, k, actual, flags, strlen(f->text), strlen(expected));
    assert(false);
  }
}

static void fields(CuiEngine *e, Host *host) {
  cui_ctx *ui = e->ui;
  Field f = {.id = "title"};
  step(e, &f, 0, 0, CUI_FOCUSED, "");
  assert(cui_wants_keyboard(ui) && cui_focused_id(ui) == cui_make_id(ui, "title"));
  step(e, &f, 0, 0, 0, "");
  float left = host->caret.x;
  cui_input_text(ui, "é界");
  cui_input_text(ui, "😀\r\n\t");
  step(e, &f, 0, 0, CUI_CHANGED, "é界😀");
  assert(host->placements >= 3 && host->caret.w == 1 && host->caret.h > 0 &&
         host->caret.x > left);
  step(e, &f, CUI_KEY_LEFT, CUI_MOD_SHIFT, 0, "é界😀");
  step(e, &f, CUI_KEY_C, CUI_MOD_PRIMARY, 0, "é界😀");
  assert(!strcmp(host->clipboard, "😀"));
  step(e, &f, CUI_KEY_X, CUI_MOD_PRIMARY, CUI_CHANGED, "é界");
  step(e, &f, CUI_KEY_Z, CUI_MOD_PRIMARY, CUI_CHANGED, "é界😀");
  step(e, &f, CUI_KEY_Y, CUI_MOD_PRIMARY, CUI_CHANGED, "é界");
  cui_set_clipboard_text(ui, "א\r\n文\tB");
  assert(!strcmp(cui_get_clipboard_text(ui), "א\r\n文\tB"));
  step(e, &f, CUI_KEY_V, CUI_MOD_PRIMARY, CUI_CHANGED, "é界א 文 B");
  step(e, &f, CUI_KEY_HOME, 0, 0, "é界א 文 B");
  step(e, &f, CUI_KEY_DELETE, 0, CUI_CHANGED, "界א 文 B");
  step(e, &f, CUI_KEY_END, 0, 0, "界א 文 B");
  step(e, &f, CUI_KEY_BACKSPACE, 0, CUI_CHANGED, "界א 文 ");
  step(e, &f, CUI_KEY_ENTER, 0, CUI_SUBMITTED, "界א 文 ");
  step(e, &f, CUI_KEY_A, CUI_MOD_PRIMARY, 0, "界א 文 ");
  step(e, &f, CUI_KEY_ESCAPE, 0, 0, "界א 文 ");
  step(e, &f, CUI_KEY_ESCAPE, 0, CUI_BLURRED, "界א 文 ");
  assert(!cui_wants_keyboard(ui));
  puts("edit cui_input cui_input_ex cui_input_opts.autofocus cui_input_text "
       "cui_wants_keyboard cui_make_id CUI_CHANGED CUI_FOCUSED CUI_BLURRED "
       "CUI_SUBMITTED CUI_KEY_A CUI_KEY_C CUI_KEY_X CUI_KEY_V CUI_KEY_Y CUI_KEY_Z "
       "CUI_KEY_DELETE CUI_KEY_BACKSPACE CUI_KEY_ESCAPE CUI_KEY_ENTER CUI_MOD_PRIMARY "
       "CUI_KEY_NONE "
       "cui_set_platform cui_platform_iface.user cui_platform_iface.set_clipboard "
       "cui_platform_iface.get_clipboard cui_platform_iface.set_text_input_rect "
       "cui_set_clipboard_text cui_get_clipboard_text");

  f = (Field){.id = "notes", .multiline = true};
  step(e, &f, 0, 0, CUI_FOCUSED, "");
  cui_rect box = cui_get_rect(ui, cui_make_id(ui, "notes"));
  assert(box.w == 260 && box.h == 92);
  step(e, &f, CUI_KEY_V, CUI_MOD_PRIMARY, CUI_CHANGED, "א\n文\tB");
  float y = host->caret.y;
  step(e, &f, CUI_KEY_ENTER, 0, CUI_CHANGED, "א\n文\tB\n");
  assert(host->caret.y > y);
  step(e, &f, CUI_KEY_ENTER, CUI_MOD_PRIMARY, CUI_SUBMITTED, "א\n文\tB\n");
  step(e, &f, CUI_KEY_A, CUI_MOD_PRIMARY, 0, "א\n文\tB\n");
  for (int i = 0; i < 4096; i++) {
    memcpy(host->clipboard + i * 12, "abé界🥥\n", 12);
  }
  host->clipboard[49152] = 0;
  step(e, &f, CUI_KEY_V, CUI_MOD_PRIMARY, CUI_CHANGED, host->clipboard);
  step(e, &f, CUI_KEY_A, CUI_MOD_PRIMARY, 0, host->clipboard);
  cui_input_text(ui, "完");
  step(e, &f, 0, 0, CUI_CHANGED, "完");
  puts("multiline cui_textarea cui_textarea_ex cui_input_opts.height "
       "cui_input_opts.width");

  f = (Field){.id = "query", .search = true, .capacity = 7};
  step(e, &f, 0, 0, CUI_FOCUSED, "");
  cui_input_text(ui, "é😀文");
  step(e, &f, 0, 0, CUI_CHANGED, "é😀");
  step(e, &f, CUI_KEY_BACKSPACE, 0, CUI_CHANGED, "é");
  cui_input_text(ui, "界é");
  step(e, &f, 0, 0, CUI_CHANGED, "é界");
  puts("search cui_search cui_search_ex");

  f = (Field){.id = "locked", .locked = true, .text = "書籍"};
  step(e, &f, 0, 0, CUI_FOCUSED, "書籍");
  step(e, &f, CUI_KEY_A, CUI_MOD_PRIMARY, 0, "書籍");
  step(e, &f, CUI_KEY_X, CUI_MOD_PRIMARY, 0, "書籍");
  assert(!strcmp(host->clipboard, "書籍"));
  cui_input_text(ui, "replace");
  step(e, &f, 0, 0, 0, "書籍");
  f = (Field){.id = "secret", .password = true, .text = "hidden"};
  step(e, &f, 0, 0, CUI_FOCUSED, "hidden");
  step(e, &f, CUI_KEY_A, CUI_MOD_PRIMARY, 0, "hidden");
  step(e, &f, CUI_KEY_C, CUI_MOD_PRIMARY, 0, "hidden");
  assert(!strcmp(host->clipboard, "書籍"));
  f.disabled = true;
  cui_input_text(ui, "overwrite");
  step(e, &f, 0, 0, CUI_BLURRED, "hidden");
  puts("guards cui_input_opts.password cui_input_opts.disabled "
       "cui_input_opts.read_only");
}

typedef struct {
  int presses, releases, focus, text;
} Trace;

static bool route(cui_ctx *ui, void *data, const cui_input_event *event) {
  Trace *trace = data;
  switch (event->kind) {
  case CUI_INPUT_KEY:
    assert(event->key == CUI_KEY_K && event->mods == (CUI_MOD_CTRL | CUI_MOD_ALT));
    assert(cui_key_down(ui, CUI_KEY_K) == event->down &&
           cui_key_mods(ui) == event->mods);
    if (event->down) {
      assert(cui_input_repeated(ui) == (trace->presses == 1));
      return ++trace->presses == 1;
    }
    trace->releases++;
    break;
  case CUI_INPUT_FOCUS:
    assert(event->focused == (trace->focus == 1));
    trace->focus++;
    break;
  case CUI_INPUT_TEXT:
    assert(!strcmp(event->text, trace->text ? "界" : "ignored"));
    return ++trace->text == 1;
  default:
    assert(false);
  }
  return false;
}

static void dispatch(CuiEngine *e) {
  cui_ctx *ui = e->ui;
  Field f = {.id = "route"};
  step(e, &f, 0, 0, CUI_FOCUSED, "");
  Trace t = {0};
  cui_input_event k = {.kind = CUI_INPUT_KEY,
                       .key = CUI_KEY_K,
                       .mods = CUI_MOD_CTRL | CUI_MOD_ALT,
                       .down = true};
  cui_input_event focus = {.kind = CUI_INPUT_FOCUS};
  cui_input_event text = {.kind = CUI_INPUT_TEXT, .text = "ignored"};
  zx_cui_engine_begin(e, 400, 200, 0.016f, false);
  cui_dispatch_input(ui, &k, route, &t);
  cui_dispatch_input(ui, &k, route, &t);
  assert(!cui_key_action_down(ui, CUI_KEY_K) && !cui_key_pressed(ui, CUI_KEY_K));
  k.down = false;
  cui_dispatch_input(ui, &k, route, &t);
  k.down = true;
  cui_dispatch_input(ui, &k, route, &t);
  assert(cui_shortcut(ui, CUI_MOD_CTRL | CUI_MOD_ALT, CUI_KEY_K));
  assert(!cui_shortcut(ui, CUI_MOD_CTRL, CUI_KEY_K));
  cui_dispatch_input(ui, &focus, route, &t);
  assert(!cui_key_down(ui, CUI_KEY_K) && !cui_key_mods(ui));
  cui_dispatch_input(ui, &text, route, &t);
  assert(t.text == 0);
  focus.focused = true;
  cui_dispatch_input(ui, &focus, route, &t);
  cui_dispatch_input(ui, &text, route, &t);
  text.text = "界";
  cui_dispatch_input(ui, &text, route, &t);
  assert(t.text == 2 && t.presses == 3 && t.releases == 1 && t.focus == 2);
  assert(cui_input_ex(ui, f.id, f.text, sizeof f.text, NULL) == CUI_CHANGED &&
         !strcmp(f.text, "界"));
  zx_cui_engine_end(e);
  puts("dispatch cui_input_route_fn cui_dispatch_input cui_input_repeated "
       "cui_input_focus cui_shortcut "
       "CUI_MOD_CTRL CUI_MOD_ALT CUI_KEY_K CUI_INPUT_FOCUS CUI_INPUT_TEXT "
       "CUI_INPUT_KEY cui_input_event.key cui_input_event.mods cui_input_event.focused "
       "cui_input_event.text");
}

static void number(CuiEngine *e, Host *host) {
  cui_ctx *ui = e->ui;
  double value = 2;
  const double expected[] = {2, 2, 2, 2, 2, 3.5, 3.75, 5, 5, 5, 5, 5, 5};
  const cui_key keys[] = {
      0,          CUI_KEY_A, 0, CUI_KEY_ENTER, CUI_KEY_A, 0,        CUI_KEY_UP,
      CUI_KEY_UP, CUI_KEY_A, 0, CUI_KEY_ENTER, CUI_KEY_A, CUI_KEY_C};
  for (size_t i = 0; i < sizeof keys / sizeof *keys; i++) {
    if (i == 1) {
      cui_focus_id(ui, cui_make_id(ui, "amount"));
    }
    cui_input_key(ui, CUI_KEY_NONE, false, 0);
    if (keys[i]) {
      key(ui, keys[i],
          keys[i] == CUI_KEY_A || keys[i] == CUI_KEY_C ? CUI_MOD_PRIMARY
          : i == 7                                     ? CUI_MOD_SHIFT
                                                       : 0);
    }
    if (i == 2) {
      cui_input_text(ui, "-");
    }
    if (i == 5) {
      cui_input_text(ui, "3.5");
    }
    if (i == 9) {
      cui_input_text(ui, "1e999");
    }
    zx_cui_engine_begin(e, 400, 200, 0.016f, false);
    double old = value;
    bool changed = cui_number(ui, "amount", &value, 0, 5, .step = 0.25, .decimals = 2);
    assert(value == expected[i] && changed == (value != old));
    zx_cui_engine_end(e);
  }
  assert(!strcmp(host->clipboard, "5.00"));
  puts("draft cui_number_opts cui_number cui_number_ex cui_number_opts.step "
       "cui_number_opts.decimals");
}

/* Force collisions and wraparound through multiple growths. The same surface
   then alternates inline and heap batches without reviving a previous edit. */
static void changes(void) {
  CuiChanges batch = {0};
  const int sizes[] = {1, 4, 5, 257, 2, 0, 65, 3};
  for (int pass = 0; pass < 8; pass++) {
    int n = sizes[pass];
    for (int i = 0; i < n; i++) {
      uint32_t id = i ? UINT32_MAX - 1024u * i : 0;
      assert(!zx_cui_change(&batch, id, false));
      CuiChange *c = zx_cui_change(&batch, id, true);
      assert(c && !c->activated && !c->text && c->anchor == -1 && c->caret == -1);
      c->text = malloc(32);
      snprintf(c->text, 32, "é-%d", i);
      c->anchor = i;
      c->activated = i % 2;
    }
    for (int i = n - 1; i >= 0; i--) {
      uint32_t id = i ? UINT32_MAX - 1024u * i : 0;
      CuiChange *c = zx_cui_change(&batch, id, true);
      c->caret = n - i;
      char expected[32];
      snprintf(expected, 32, "é-%d", i);
      assert(c->anchor == i && c->activated == i % 2 && !strcmp(c->text, expected));
      assert(zx_cui_change(&batch, id, false)->caret == n - i);
    }
    assert(batch.count == (size_t)n && !zx_cui_change(&batch, UINT32_MAX, false));
    zx_cui_changes_clear(&batch);
    assert(!batch.count && !batch.heap && !zx_cui_change(&batch, 0, false));
  }
}

static void source_editor(void);

void editing(void) {
  source_editor();
  changes();
  offsets();
  long_offsets();
  CuiEngine e = {0};
  assert(zx_cui_engine_init(&e));
  Host host = {0};
  cui_set_platform(e.ui, &(cui_platform_iface){.user = &host,
                                               .set_clipboard = copy,
                                               .get_clipboard = paste,
                                               .set_text_input_rect = position});
  fields(&e, &host);
  dispatch(&e);
  number(&e, &host);
  zx_cui_engine_close(&e);
}

static void source_editor(void) {
  CuiEngine e = {0};
  assert(zx_cui_engine_init(&e));
  cui_ctx *ui = e.ui;
  char text[24] = "run()\n\trun(x)";
  for (int f = 0; f <= 9; f++) {
    if (f == 4) {
      cui_input_text(ui, "blocked");
    }
    if (f == 5) {
      cui_input_text(ui, "abcdefghijklmnopqrstuvwxyz");
    }
    if (f == 6) {
      cui_input_text(ui, "go");
    }
    if (f == 8) {
      key(ui, CUI_KEY_TAB, 0);
    }
    zx_cui_engine_begin(&e, 520, 260, .016f, false);
    if (f == 1) {
      cui_code_editor_goto(ui, "src", 2, 8);
    }
    if (f == 2) {
      cui_code_editor_find(ui, "src", "run");
    }
    if (f == 3) {
      cui_code_editor_find(ui, "src", NULL);
      cui_code_editor_select(ui, "src", 3, 0);
    }
    if (f == 7) {
      cui_code_editor_goto(ui, "src", 1, 1);
    }
    if (f == 9) {
      cui_code_editor_find(ui, "src", "gone");
    }
    cui_code_editor_result r =
        cui_code_editor(ui, "src", text, sizeof text, .autofocus = true,
                        .read_only = f == 4, .use_tabs = true, .height = 200);
    assert(r.focused && r.length == (int)strlen(text) && r.line_count == 2);
    assert(r.changed == (f == 6 || f == 8) && r.refused == (f == 5));
    if (f == 0) {
      assert(r.cursor == 0 && r.line == 1 && r.column == 1);
    }
    if (f == 1) {
      assert(r.cursor == 10 && r.anchor == 10 && r.line == 2 && r.column == 8 &&
             r.bracket == 10 && r.bracket_match == 12);
    }
    if (f == 2) {
      assert(r.find_matches == 2 && r.find_index == 1 && r.anchor == 0 &&
             r.cursor == 3);
    }
    if (f >= 3 && f <= 5) {
      assert(r.anchor == 3 && !r.cursor && !strcmp(text, "run()\n\trun(x)"));
    }
    if (f == 6) {
      assert(!strcmp(text, "go()\n\trun(x)") && r.cursor == 2 && r.anchor == 2);
    }
    if (f == 8) {
      assert(!strcmp(text, "\tgo()\n\trun(x)") && r.column == 5 && r.cursor == 1);
    }
    if (f == 9) {
      assert(!r.find_matches && !r.find_index);
    }
    zx_cui_engine_end(&e);
  }
  zx_cui_engine_close(&e);
  puts("source-editor cui_code_editor_goto cui_code_editor_select cui_code_editor_find "
       "cui_code_editor_opts.autofocus cui_code_editor_opts.read_only "
       "cui_code_editor_opts.use_tabs cui_code_editor_result "
       "cui_code_editor_result.changed cui_code_editor_result.refused "
       "cui_code_editor_result.focused cui_code_editor_result.cursor "
       "cui_code_editor_result.anchor cui_code_editor_result.line "
       "cui_code_editor_result.column cui_code_editor_result.line_count "
       "cui_code_editor_result.length cui_code_editor_result.bracket "
       "cui_code_editor_result.bracket_match cui_code_editor_result.find_matches "
       "cui_code_editor_result.find_index");
}
