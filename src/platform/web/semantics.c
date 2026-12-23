#include "ui.h"
#include "../../accessibility.h"
#include "../../ui/dialog.h"
#include "../../ui/select.h"
#include "../../ui/text_input.h"
#include "../../ui/tree.h"
#include "../../zx/ui.h"
#include "../../zx/ui/internal.h"
#include <emscripten.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

enum { RECORD = 0x1e, FIELD = 0x1f, ITEM = 0x1d, PAIR = 0x1c };

static const char *const attributes[SEM_KEY_COUNT] = {
    [SEM_ID] = "id",
    [SEM_ROLE] = "role",
    [SEM_HREF] = "href",
    [SEM_FOR] = "for",
    [SEM_ALT] = "alt",
    [SEM_TITLE] = "aria-description",
    [SEM_ARIA_LABEL] = "aria-label",
    [SEM_ARIA_LABELLEDBY] = "aria-labelledby",
    [SEM_ARIA_DESCRIBEDBY] = "aria-describedby",
    [SEM_ARIA_DETAILS] = "aria-details",
    [SEM_ARIA_DISABLED] = "aria-disabled",
    [SEM_ARIA_CHECKED] = "aria-checked",
    [SEM_ARIA_EXPANDED] = "aria-expanded",
    [SEM_ARIA_SELECTED] = "aria-selected",
    [SEM_ARIA_REQUIRED] = "aria-required",
    [SEM_ARIA_HIDDEN] = "aria-hidden",
    [SEM_ARIA_CONTROLS] = "aria-controls",
    [SEM_ARIA_OWNS] = "aria-owns",
    [SEM_ARIA_ACTIVEDESCENDANT] = "aria-activedescendant",
    [SEM_VALUE] = "value",
    [SEM_PLACEHOLDER] = "placeholder",
    [SEM_NAME] = "name",
    [SEM_TYPE] = "type",
    [SEM_TARGET] = "target",
    [SEM_REL] = "rel",
    [SEM_LANG] = "lang",
    [SEM_LEVEL] = "aria-level",
    [SEM_VALUENOW] = "aria-valuenow",
    [SEM_VALUEMIN] = "aria-valuemin",
    [SEM_VALUEMAX] = "aria-valuemax",
    [SEM_VALUETEXT] = "aria-valuetext",
    [SEM_LIVE] = "aria-live",
    [SEM_CURRENT] = "aria-current",
    [SEM_PRESSED] = "aria-pressed",
    [SEM_ORIENTATION] = "aria-orientation",
    [SEM_READONLY] = "readonly",
    [SEM_DISABLED] = "disabled",
    [SEM_CHECKED] = "checked",
    [SEM_REQUIRED] = "required",
    [SEM_MAXLENGTH] = "maxlength",
    [SEM_MINLENGTH] = "minlength",
    [SEM_MIN] = "min",
    [SEM_MAX] = "max",
    [SEM_STEP] = "step",
    [SEM_PATTERN] = "pattern",
    [SEM_AUTOCOMPLETE] = "autocomplete",
    [SEM_INPUTMODE] = "inputmode",
    [SEM_MULTIPLE] = "multiple",
    [SEM_ACCEPT] = "accept",
    [SEM_SELECTED] = "selected",
    [SEM_LABEL] = "label",
    [SEM_TABINDEX] = "tabindex",
    [SEM_HASPOPUP] = "aria-haspopup",
    [SEM_LOW] = "low",
    [SEM_HIGH] = "high",
    [SEM_OPTIMUM] = "optimum",
    [SEM_AUTOCAPITALIZE] = "autocapitalize",
    [SEM_AUTOCORRECT] = "autocorrect",
    [SEM_ENTERKEYHINT] = "enterkeyhint",
    [SEM_ARIA_DESCRIPTION] = "aria-description",
    [SEM_ARIA_BUSY] = "aria-busy"};

static struct {
  char *data;
  size_t used, size;
} out;

static void reserve(size_t extra) {
  if (out.used + extra < out.size) {
    return;
  }
  size_t size = out.size ? out.size : 4096;
  while (size <= out.used + extra) {
    size *= 2;
  }
  char *data = realloc(out.data, size);
  if (!data) {
    zx_error("out of memory for the web semantics tree");
  }
  out.data = data;
  out.size = size;
}

static void put(const char *text, size_t length) {
  reserve(length);
  for (size_t i = 0; i < length; i++) {
    unsigned char c = (unsigned char)text[i];
    out.data[out.used++] = c >= PAIR && c <= FIELD ? ' ' : (char)c;
  }
}

static void string(const char *text) {
  if (text) {
    put(text, strlen(text));
  }
}

static void mark(char separator) {
  reserve(1);
  out.data[out.used++] = separator;
}

static void number(double value) {
  char text[32];
  snprintf(text, sizeof text, "%.17g", value);
  string(text);
  mark(FIELD);
}

static int textless(const Node *node) {
  return node->tag == UI_TAG_input || node->tag == UI_TAG_textarea ||
         node->tag == UI_TAG_select || node->tag == UI_TAG_img;
}

static int inert(const char *name) {
  static const char *const blocked[] = {"style",
                                        "src",
                                        "srcset",
                                        "sizes",
                                        "srcdoc",
                                        "poster",
                                        "contenteditable",
                                        "popover",
                                        "popovertarget",
                                        "command",
                                        "commandfor",
                                        "autofocus",
                                        "form",
                                        "formaction",
                                        "action",
                                        "method",
                                        "download",
                                        "ping",
                                        "sandbox",
                                        "allow",
                                        "accesskey",
                                        "hidden",
                                        "inert",
                                        "open",
                                        "is",
                                        "slot",
                                        "nonce",
                                        "integrity",
                                        "crossorigin",
                                        "loading",
                                        "decoding",
                                        "fetchpriority",
                                        "referrerpolicy",
                                        "http-equiv",
                                        "charset",
                                        "content",
                                        "value",
                                        "checked",
                                        "selected",
                                        "defaultvalue",
                                        "draggable",
                                        "popovertargetaction",
                                        "title"};
  if (!((*name >= 'a' && *name <= 'z') || (*name >= 'A' && *name <= 'Z') ||
        *name == '_')) {
    return 0;
  }
  for (const char *c = name; *c; c++) {
    if (!((*c >= 'a' && *c <= 'z') || (*c >= 'A' && *c <= 'Z') ||
          (*c >= '0' && *c <= '9') || *c == '-' || *c == '_' || *c == '.' ||
          *c == ':')) {
      return 0;
    }
  }
  for (size_t i = 0; i < sizeof blocked / sizeof *blocked; i++) {
    if (!strcasecmp(name, blocked[i])) {
      return 0;
    }
  }
  return 1;
}

static int semantic(const Node *node, const char *name) {
  for (int key = 0; key < SEM_KEY_COUNT; key++) {
    if (attributes[key] && !strcmp(attributes[key], name)) {
      return ui_node_attribute(node, key) != NULL;
    }
  }
  return 0;
}

static void attribute(const SemAttr *a) {
  const char *name = a->key < SEM_KEY_COUNT ? attributes[a->key] : NULL;
  if (!name) {
    return;
  }
  int aria = !strncmp(name, "aria-", 5) || !strcmp(name, "role");
  if (a->type == SEM_BOOL && !aria && !a->int_value) {
    return;
  }
  string(name);
  mark(PAIR);
  if (a->type == SEM_STRING) {
    string(a->str);
  } else if (a->type == SEM_BOOL) {
    string(aria ? (a->int_value ? "true" : "false") : "");
  } else {
    char text[16];
    snprintf(text, sizeof text, "%d", a->int_value);
    string(text);
  }
  mark(ITEM);
}

static void segments(const Bundle *b, const A11yNode *a, const Node *s) {
  const char *text = textless(s) ? NULL : s->text;
  size_t length = text ? strlen(text) : 0, cursor = 0;
  int next = 0;
  for (int i = 0; i < s->nkids; i++) {
    const Node *kid = &b->node[s->kids[i]];
    size_t start =
        kid->inline_offset ? kid->inline_offset - 1 : kid->parent_text_offset;
    if (start < cursor || start > length) {
      start = cursor;
    }
    put(text ? text + cursor : "", start - cursor);
    cursor = start;
    if (kid->inline_offset) {
      size_t run = kid->inline_object ? 3 : kid->text_length;
      cursor = start + run > length ? length : start + run;
    }
    if (next < a->nkids && a11y_node(a->kids[next])->source == s->kids[i]) {
      mark(ITEM);
      next++;
    }
  }
  put(text ? text + cursor : "", length - cursor);
  mark(FIELD);
}

static void record(const Bundle *b, const A11yNode *a) {
  const Node *s = a->source >= 0 ? &b->node[a->source] : NULL;
  number(a->id);
  number(a->parent);
  number(a->source);
  string(s ? ui_elements[s->tag].name : "");
  mark(FIELD);
  AppClip box =
      s ? ui_node_window_box(b, a->source) : (AppClip){a->x, a->y, a->w, a->h};
  number(box.x);
  number(box.y);
  number(box.w > 0 && box.h > 0 ? box.w : 0);
  number(box.w > 0 && box.h > 0 ? box.h : 0);
  unsigned flags = a->flags;
  if (s && b->style[s->style_id].visibility == VISIBILITY_HIDDEN) {
    flags |= 1u << 20;
  }
  if (s && s->tag == UI_TAG_option) {
    flags &= ~(unsigned)A11Y_SELECTED;
    if (s->select_picked) {
      flags |= A11Y_SELECTED;
    }
  }
  if (s && (b->style[s->style_id].flags & STYLE_DISPLAY) &&
      b->style[s->style_id].display == STYLE_DISPLAY_NONE) {
    flags |= 1u << 21;
  }
  number(flags);
  string(a->value);
  mark(FIELD);
  if (a->flags & A11Y_RANGE) {
    char text[80];
    snprintf(text, sizeof text, "%.17g %.17g %.17g", a->range_min, a->range_max,
             a->range_value);
    string(text);
  }
  mark(FIELD);
  for (int i = 0; s && i < s->nsem; i++) {
    attribute(&s->sem[i]);
  }
  if (s && s->tag == UI_TAG_img && s->image_url) {
    string("src");
    mark(PAIR);
    string(s->image_url);
    mark(ITEM);
  }
  const CssNode *css = s ? zx_ui_css_node(a->source) : NULL;
  for (size_t i = 0; css && i < css->attribute_count; i++) {
    const CssAttribute *item = &css->attributes[i];
    if (inert(item->name) && !semantic(s, item->name)) {
      string(item->name);
      mark(PAIR);
      string(item->value);
      mark(ITEM);
    }
  }
  if (s && b->modal_root - 1 == a->source) {
    string("aria-modal");
    mark(PAIR);
    string("true");
    mark(ITEM);
  }
  mark(FIELD);
  if (s) {
    segments(b, a, s);
  } else {
    mark(FIELD);
  }
  mark(RECORD);
}

static ZxValue build(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t count) {
  (void)r;
  (void)self;
  (void)args;
  (void)count;
  Bundle *b = bundle_active();
  out.used = 0;
  if (b && a11y_build_document(b) >= 0) {
    for (int i = 0; i < a11y_count(); i++) {
      record(b, a11y_node(i));
    }
  }
  mark(0);
  return zx_void();
}

EMSCRIPTEN_KEEPALIVE const char *zx_web_ui_semantics(void) {
  return web_ui_call(build, NULL, 0, NULL) ? out.data : NULL;
}

static int editing_source(void) {
  Node *node = zx_ui_input_node();
  return node && zx_ui.editor.value ? (int)(node - zx_ui.bundle->node) : -1;
}

static int keyboard_source(void) {
  int input = editing_source();
  if (input >= 0) {
    return input;
  }
  int select = select_focused(&zx_ui.dropdown, zx_ui.bundle);
  if (select >= 0) {
    return select;
  }
  /* Also without a visible ring: a screen reader follows the focus of the page. */
  return ui_dialog_focused(&zx_ui.dialogs, zx_ui.bundle);
}

EMSCRIPTEN_KEEPALIVE const char *zx_web_ui_editing(int *state) {
  state[0] = editing_source();
  state[3] = zx_ui.bundle ? keyboard_source() : -1;
  if (state[0] < 0) {
    state[1] = state[2] = 0;
    return "";
  }
  state[1] = (int)text_input_utf16(zx_ui.editor.value, zx_ui.editor.anchor);
  state[2] = (int)text_input_utf16(zx_ui.editor.value, zx_ui.editor.cursor);
  return zx_ui.editor.value;
}

static ZxValue text(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t count) {
  (void)r;
  (void)self;
  (void)count;
  if (editing_source() != (int)args[0].number) {
    return zx_void();
  }
  if (zx_ui_input_node()->input_event != EVENT_ENTRY) {
    /* The browser field already shows this edit; the native editor must
     * carry it before any handler reads it through a ref. */
    char *value = zx_to_utf8(r, args[1]);
    if (!value) {
      zx_error("out of memory");
    }
    text_input_sync(&zx_ui.editor, value);
    zx_ui.editor_upstream = 0;
    zx_ui.editor_preferred_x = -1;
    free(value);
    zx_ui_refs_refresh(editing_source());
    zx_ui_text_selection(args[1], (int)args[2].number, (int)args[3].number);
    return zx_void();
  }
  char *value = zx_to_utf8(r, args[1]);
  if (!value) {
    zx_error("out of memory");
  }
  text_input_place(&zx_ui.editor,
                   text_input_utf16(zx_ui.editor.value, strlen(zx_ui.editor.value)), 0);
  zx_ui_input_insert(value);
  free(value);
  zx_ui_selection((int)args[2].number, (int)args[3].number);
  zx_ui_update();
  return zx_void();
}

EMSCRIPTEN_KEEPALIVE int zx_web_ui_text(int source, const char *value, int anchor,
                                        int caret) {
  ZxValue args[] = {zx_number(source), zx_utf8(zx_web_runtime(), value),
                    zx_number(anchor), zx_number(caret)};
  return web_ui_call(text, args, 4, NULL);
}

static ZxValue selection(ZxRuntime *r, ZxValue self, const ZxValue *args,
                         size_t count) {
  (void)r;
  (void)self;
  (void)count;
  if (editing_source() == (int)args[0].number) {
    zx_ui_selection((int)args[1].number, (int)args[2].number);
  }
  return zx_void();
}

EMSCRIPTEN_KEEPALIVE int zx_web_ui_select(int source, int anchor, int caret) {
  ZxValue args[] = {zx_number(source), zx_number(anchor), zx_number(caret)};
  return web_ui_call(selection, args, 3, NULL);
}

static int valid(int source) {
  return zx_ui.bundle && source >= 0 && source < zx_ui.bundle->nnode;
}

static ZxValue focus(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t count) {
  (void)r;
  (void)self;
  (void)count;
  int source = (int)args[0].number;
  if (!valid(source) || keyboard_source() == source) {
    return zx_void();
  }
  const Node *node = &zx_ui.bundle->node[source];
  ui_dialog_focus(&zx_ui.dialogs, zx_ui.bundle, source, 1);
  if (node->tag == UI_TAG_textarea ||
      (node->tag == UI_TAG_input && !choice_kind(node) && !range_kind(node))) {
    zx_ui_input_focus(source);
  } else if (node->tag == UI_TAG_select) {
    zx_ui_input_focus(-1);
    select_focus(&zx_ui.dropdown, zx_ui.bundle, source, 0);
  } else {
    zx_ui_input_focus(-1);
  }
  zx_ui_update();
  return zx_void();
}

EMSCRIPTEN_KEEPALIVE int zx_web_ui_focus(int source) {
  ZxValue args[] = {zx_number(source)};
  return web_ui_call(focus, args, 1, NULL);
}

ZxValue web_semantic_activate(ZxRuntime *r, ZxValue self, const ZxValue *args,
                              size_t count) {
  (void)r;
  (void)self;
  (void)count;
  int source = (int)args[0].number;
  if (!valid(source)) {
    return zx_void();
  }
  const Node *node = &zx_ui.bundle->node[source];
  if (node->event != 0xffff || choice_kind(node) || zx_ui_form_button(source) ||
      ui_node_web_link(node)) {
    zx_ui_activate(node->arg);
    return zx_void();
  }
  AppClip box = ui_node_window_box(zx_ui.bundle, source);
  zx_ui_click(box.x + box.w / 2, box.y + box.h / 2);
  return zx_void();
}

EMSCRIPTEN_KEEPALIVE int zx_web_ui_activate(int source) {
  ZxValue args[] = {zx_number(source)};
  return web_ui_call(web_semantic_activate, args, 1, NULL);
}

static ZxValue range(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t count) {
  (void)r;
  (void)self;
  (void)count;
  int source = (int)args[0].number;
  if (valid(source)) {
    zx_ui_range(source, args[1].number, 0);
  }
  return zx_void();
}

EMSCRIPTEN_KEEPALIVE int zx_web_ui_range(int source, double value) {
  ZxValue args[] = {zx_number(source), zx_number(value)};
  return web_ui_call(range, args, 2, NULL);
}
