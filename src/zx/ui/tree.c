#include "internal.h"
#include "../styles.h"
#include "../../ui/svg.h"
#include "../../ui/scene3d.h"
#include <stdlib.h>
#include <math.h>
#include <limits.h>
#include <string.h>

static void build(ZxValue value, Node *parent, int depth, const CssNode *css_parent);

static void sync_stylesheets(void) {
  ZxValue styles = zx_ui.runtime->styles;
  if (styles.type != ZX_ARRAY) {
    return;
  }
  for (; zx_ui.stylesheet_count < styles.heap->length; zx_ui.stylesheet_count++) {
    ZxValue style = styles.heap->items[zx_ui.stylesheet_count];
    if (style.type == ZX_OBJECT) {
      char *scope = zx_ui_text_value(zx_ui_get(style, "scope"));
      char *text = zx_ui_text_value(zx_ui_get(style, "css"));
      css_add_scoped_text(text, scope);
      free(text);
      free(scope);
    } else {
      char *text = zx_ui_text_value(style);
      css_add_text(text);
      free(text);
    }
  }
}

static void build_inner(ZxValue *root, Node *parent, int depth,
                        const CssNode *css_parent) {
  ZxValue value = *root;
  if (depth > 128) {
    zx_error("UI tree too deep");
  }
  value = zx_ui_evaluate(value);
  *root = value;
  if (value.type == ZX_VOID || value.type == ZX_NULL || value.type == ZX_BOOLEAN) {
    return;
  }
  if (value.type == ZX_ARRAY) {
    for (size_t i = 0; i < value.heap->length; i++) {
      build(value.heap->items[i], parent, depth + 1, css_parent);
    }
    return;
  }
  if (value.type != ZX_OBJECT) {
    char *s = zx_ui_text_value(value);
    size_t length = strlen(s);
    char *escaped = calloc(length * 2 + 1, 1);
    if (!escaped) {
      zx_error("out of memory");
    }
    size_t j = 0;
    for (size_t i = 0; i < length; i++) {
      escaped[j++] = s[i];
      if (s[i] == '%') {
        escaped[j++] = '%';
      }
    }
    zx_ui_append(&parent->text, escaped);
    parent->text_length += length;
    free(escaped);
    free(s);
    return;
  }
  ZxValue props = zx_ui_get(value, "props"), tag = zx_ui_get(value, "tag");
  if (props.type != ZX_OBJECT || tag.type != ZX_STRING) {
    zx_error("UI expression returned an ordinary object");
  }
  ZxValue when = zx_ui_evaluate(zx_ui_get(props, "when"));
  if (when.type != ZX_VOID && !zx_truth(when)) {
    return;
  }
  char *name = zx_ui_text_value(tag);
  if (!strcmp(name, "dialog") && !zx_truth(zx_ui_evaluate(zx_ui_get(props, "open")))) {
    free(name);
    return;
  }
  ZxValue popover = zx_ui_evaluate(zx_ui_get(props, "popover"));
  if (popover.type != ZX_VOID) {
    char *mode = zx_ui_text_value(popover);
    if (strcmp(mode, "manual")) {
      zx_error("controlled popovers require popover=manual");
    }
    free(mode);
    if (!zx_truth(zx_ui_evaluate(zx_ui_get(props, "popoverOpen")))) {
      free(name);
      return;
    }
  }
  if (!strcmp(name, "window")) {
    if (parent) {
      zx_error("nested windows are unsupported");
    }
    zx_ui.bundle->has_window = 1;
    zx_ui.bundle->scene.w = zx_ui_numeric(props, "w", 400);
    zx_ui.bundle->scene.h = zx_ui_numeric(props, "h", 300);
    zx_ui.bundle->scene.bg = zx_ui_color(zx_ui_get(props, "bg"), 0x202020);
    ZxValue title = zx_ui_evaluate(zx_ui_get(props, "title"));
    zx_ui.bundle->scene.title =
        title.type == ZX_VOID ? strdup("Ziran") : zx_ui_text_value(title);
    free(name);
    Node root = {.arg = -1};
    root.text = strdup("");
    CssNode body = {.tag = "body", .id = "", .classes = ""};
    build(zx_ui_get(value, "children"), &root, depth + 1, &body);
    if (*root.text) {
      zx_error("window text must be inside an element");
    }
    free(root.text);
    zx_ui.bundle->nrootkids = root.nkids;
    memcpy(zx_ui.bundle->rootkids, root.kids, (size_t)root.nkids * sizeof *root.kids);
    return;
  }
  if (!parent) {
    zx_error("root UI element must be window");
  }
  if (zx_ui.bundle->nnode >= BUNDLE_MAX_NODE ||
      zx_ui.bundle->nstyle >= BUNDLE_MAX_STYLE) {
    zx_error("UI scene too large");
  }
  int id = zx_ui.bundle->nnode++;
  Node *node = &zx_ui.bundle->node[id];
  memset(node, 0, sizeof *node);
  node->text = strdup("");
  node->event = node->drag_event = node->drop_event = node->input_event =
      node->change_event = node->selection_event = node->key_event =
          node->cancel_event = 0xffff;
  node->arg = id;
  node->parent = parent->arg;
  node->wheel_event = node->context_event = 0xffff;
  for (int i = 0; i < 6; i++) {
    node->pointer_event[i] = 0xffff;
  }
  node->value_slot = -1;
  node->tag = zx_ui_tag(name);
  zx_ui_svg_properties(node, name, props);
  zx_ui_scene3d_properties(node, name, props);
  free(name);
  node->style_id = zx_ui.bundle->nstyle++;
  ZxValue id_prop = zx_ui_evaluate(zx_ui_get(props, "id"));
  char *css_id = id_prop.type == ZX_VOID ? strdup("") : zx_ui_text_value(id_prop);
  ZxValue key = zx_ui_evaluate(zx_ui_get(props, "key"));
  node->key = key.type != ZX_VOID && key.type != ZX_NULL ? zx_ui_text_value(key)
                                                         : strdup(css_id);
  if (!node->key) {
    zx_error("cannot allocate element key");
  }
  ZxValue class_prop = zx_ui_evaluate(zx_ui_get(props, "className"));
  char *classes =
      class_prop.type == ZX_VOID ? strdup("") : zx_ui_text_value(class_prop);
  unsigned control_state = zx_ui.pointer.state[id];
  const char *tag_name = zx_ui_tags[node->tag - 1];
  zx_ui_semantics(node, props);
  if ((!strcmp(tag_name, "input") || !strcmp(tag_name, "textarea") ||
       !strcmp(tag_name, "select") || !strcmp(tag_name, "button") ||
       !strcmp(tag_name, "dialog")) &&
      id_prop.type == ZX_VOID) {
    char generated[48];
    snprintf(generated, sizeof generated, "ziran-control-%d", id);
    zx_ui_sem(node, SEM_ID, zx_utf8(zx_ui.runtime, generated));
  }
  if (range_kind(node)) {
    ZxValue initial = zx_ui_evaluate(zx_ui_get(props, "defaultValue"));
    char *initial_text =
        initial.type == ZX_VOID ? strdup("") : zx_ui_text_value(initial);
    range_prepare(&zx_ui.ranges, node, initial_text,
                  zx_ui_evaluate(zx_ui_get(props, "value")).type != ZX_VOID);
    free(initial_text);
  }
  if (!strcmp(tag_name, "button") || !strcmp(tag_name, "input") ||
      !strcmp(tag_name, "textarea") || !strcmp(tag_name, "select")) {
    control_state |= zx_truth(zx_ui_evaluate(zx_ui_get(props, "disabled")))
                         ? CSS_DISABLED
                         : CSS_ENABLED;
  }
  int choice = choice_kind(node);
  if (choice) {
    ZxValue checked = zx_ui_evaluate(zx_ui_get(props, "checked"));
    ZxValue group_prop = zx_ui_evaluate(zx_ui_get(props, "name"));
    char *group =
        group_prop.type == ZX_VOID ? strdup("") : zx_ui_text_value(group_prop);
    int value =
        choice_prepare(&zx_ui.choices, select_string(node, SEM_ID), group, choice == 2,
                       checked.type != ZX_VOID,
                       zx_truth(checked.type == ZX_VOID
                                    ? zx_ui_evaluate(zx_ui_get(props, "defaultChecked"))
                                    : checked));
    free(group);
    int found = 0;
    for (int i = 0; i < node->nsem; i++) {
      if (node->sem[i].key == SEM_CHECKED) {
        node->sem[i].type = SEM_BOOL;
        node->sem[i].int_value = value;
        found = 1;
      }
    }
    if (!found) {
      zx_ui_sem(node, SEM_CHECKED, zx_boolean(value));
    }
    if (value) {
      control_state |= CSS_CHECKED;
    }
    if (choice == 1 && zx_truth(zx_ui_evaluate(zx_ui_get(props, "indeterminate")))) {
      node->indeterminate = 1;
      control_state |= CSS_INDETERMINATE;
    }
  } else if (zx_truth(zx_ui_evaluate(zx_ui_get(props, "checked")))) {
    control_state |= CSS_CHECKED;
  }
  node->control_state = control_state;
  char *css_inline = zx_css_inline(zx_ui.runtime, props);
  CssNode css_node = {.tag = tag_name,
                      .id = css_id,
                      .classes = classes,
                      .parent = css_parent,
                      .state = control_state,
                      .inline_style = css_inline};
  css_node.attributes =
      zx_css_attributes(zx_ui.runtime, props, &css_node.attribute_count);
  if (zx_ui_get(props, "data-ziran-scope").type != ZX_VOID) {
    sync_stylesheets();
  }
  css_compute(&css_node, &zx_ui.bundle->style[node->style_id]);
  css_node.computed = &zx_ui.bundle->style[node->style_id];
  if (!strcmp(tag_name, "input") || !strcmp(tag_name, "textarea")) {
    node->editing = zx_ui.focused_input &&
                    !strcmp(zx_ui.focused_input, select_string(node, SEM_ID));
    CssNode selection = css_node;
    Style paint;
    selection.pseudo_element = "selection";
    css_compute(&selection, &paint);
    node->selection_style =
        ((paint.flags & STYLE_BG) ? 1 : 0) | ((paint.flags & STYLE_COLOR) ? 2 : 0);
    node->selection_bg = paint.bg;
    node->selection_color = paint.color;
    if (zx_ui.bundle->nstyle >= BUNDLE_MAX_STYLE) {
      zx_error("UI scene too large");
    }
    CssNode placeholder = css_node;
    placeholder.pseudo_element = "placeholder";
    int placeholder_id = zx_ui.bundle->nstyle++;
    css_compute(&placeholder, &zx_ui.bundle->style[placeholder_id]);
    node->placeholder_style = placeholder_id + 1;
  }
  if (!strcmp(zx_ui_tags[node->tag - 1], "img")) {
    zx_ui_image_properties(node, props);
  }
  node->dialog_open = !strcmp(zx_ui_tags[node->tag - 1], "dialog");
  if (node->dialog_open) {
    CssNode backdrop = css_node;
    Style paint;
    backdrop.pseudo_element = "backdrop";
    css_compute(&backdrop, &paint);
    node->dialog_backdrop = !(paint.flags & STYLE_BG) ? 82
                            : paint.bg == STYLE_TRANSPARENT
                                ? 0
                                : ((unsigned int)paint.bg << 8) | 255;
  }
  node->popover_open = zx_truth(zx_ui_evaluate(zx_ui_get(props, "popoverOpen")));
  if (node->popover_open) {
    if (popover.type == ZX_VOID) {
      zx_error("popoverOpen requires popover=manual");
    }
    node->popover_anchor = zx_ui_text_value(zx_ui_get(props, "popoverAnchor"));
    ZxValue x = zx_ui_evaluate(zx_ui_get(props, "popoverX")),
            y = zx_ui_evaluate(zx_ui_get(props, "popoverY"));
    if (x.type != ZX_VOID || y.type != ZX_VOID) {
      if (x.type != ZX_NUMBER || y.type != ZX_NUMBER || !isfinite(x.number) ||
          !isfinite(y.number) || x.number < INT_MIN || x.number > INT_MAX ||
          y.number < INT_MIN || y.number > INT_MAX) {
        zx_error("popover coordinates require two finite pixel values");
      }
      node->popover_point = 1;
      node->popover_x = (int)x.number;
      node->popover_y = (int)y.number;
    }
    char *placement = zx_ui_text_value(zx_ui_get(props, "popoverPlacement"));
    if (strcmp(placement, "bottom-start") && strcmp(placement, "bottom-end") &&
        strcmp(placement, "top-start") && strcmp(placement, "top-end")) {
      zx_error("invalid popover placement");
    }
    node->popover_end = strstr(placement, "end") != NULL;
    node->popover_above = !strncmp(placement, "top", 3);
    free(placement);
  }
  zx_ui_bind_events(node, props, id);
  if (!strcmp(zx_ui_tags[node->tag - 1], "select") &&
      zx_ui_numeric(props, "size", 1) > 1) {
    zx_error("select listboxes are not implemented");
  }
  ZxValue input_value = zx_ui_evaluate(zx_ui_get(props, "value"));
  if (!strcmp(zx_ui_tags[node->tag - 1], "input") && !range_kind(node) &&
      input_value.type != ZX_VOID) {
    build(input_value, node, depth + 1, &css_node);
  }
  if (parent->nkids >= BUNDLE_MAX_KIDS) {
    zx_error("too many child elements");
  }
  parent->kids[parent->nkids++] = id;
  build(zx_ui_get(value, "children"), node, depth + 1, &css_node);
  zx_css_attributes_free((CssAttribute *)css_node.attributes, css_node.attribute_count);
  free(css_id);
  free(classes);
  free(css_inline);
  /* Keep the flattened text for labels and record inline byte ranges for paint. */
  static const int kinds[] = {
#define X(n, k, m, p, s) k,
      ELEMENTS(X)
#undef X
  };
  Style *computed = &zx_ui.bundle->style[node->style_id];
  if (kinds[node->tag - 1] == ELEM_INLINE &&
      (!(computed->flags & STYLE_DISPLAY) ||
       computed->display == STYLE_DISPLAY_DEFAULT)) {
    node->inline_offset = parent->text_length + 1;
    parent->text_length += node->text_length;
    zx_ui_append(&parent->text, node->text);
  }
}

static void build(ZxValue value, Node *parent, int depth, const CssNode *css_parent) {
  ZxRoots roots = {zx_ui.runtime->roots, &value, 1};
  zx_ui.runtime->roots = &roots;
  size_t scope = zx_ui_evaluations_enter();
  build_inner(&value, parent, depth, css_parent);
  zx_ui_evaluations_leave(scope);
  zx_ui.runtime->roots = roots.parent;
}

void zx_ui_tree_clear(void) {
  for (int i = 0; i < zx_ui.bundle->nlines; i++) {
    free(zx_ui.bundle->linepool[i]);
  }
  for (int i = 0; i < zx_ui.bundle->nnode; i++) {
    svg_dispose(zx_ui.bundle->node[i].svg);
    scene3d_dispose(zx_ui.bundle->node[i].scene3d);
    free(zx_ui.bundle->node[i].text);
    free(zx_ui.bundle->node[i].key);
    free(zx_ui.bundle->node[i].option_label);
    free(zx_ui.bundle->node[i].option_value);
    free(zx_ui.bundle->node[i].range);
    free(zx_ui.bundle->node[i].popover_anchor);
    for (int j = 0; j < zx_ui.bundle->node[i].nsem; j++) {
      if (zx_ui.bundle->node[i].sem[j].type == SEM_STRING) {
        free((void *)zx_ui.bundle->node[i].sem[j].str);
      }
    }
  }
  free(zx_ui.bundle->scene.title);
  /* Font IDs in cached computed styles remain valid for the UI lifetime. */
  size_t after_fonts = offsetof(Bundle, fontstacks) + sizeof zx_ui.bundle->fontstacks;
  memset(zx_ui.bundle, 0, offsetof(Bundle, nfontstacks));
  memset((char *)zx_ui.bundle + after_fonts, 0, sizeof *zx_ui.bundle - after_fonts);
  if (!zx_ui.bundle->nfontstacks) {
    zx_ui.bundle->nfontstacks = 1;
  }
  zx_ui.bundle->iter = -1;
  zx_ui.bundle->focus_node = zx_ui.bundle->focus_slot = -1;
}

void zx_ui_tree_refresh(void) {
  zx_ui_tree_clear();
  zx_ui.frames.count = 0;
  choice_begin(&zx_ui.choices);
  range_begin(&zx_ui.ranges);
  sync_stylesheets();
  zx_ui.events = zx_array(zx_ui.runtime, NULL, 0);
  zx_ui.runtime->retained = zx_ui.events;
  zx_ui_evaluations_open();
  build(zx_ui.runtime->root, NULL, 0, NULL);
  zx_ui_evaluations_close();
  ui_scroll_sync(&zx_ui.scrolling, zx_ui.bundle);
  choice_end(&zx_ui.choices);
  range_end(&zx_ui.ranges);
  select_prepare(&zx_ui.dropdown, zx_ui.bundle);
  zx_ui.runtime->retained = zx_ui.events;
  zx_collect(zx_ui.runtime);
}
