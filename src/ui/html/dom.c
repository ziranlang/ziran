#include "dom.h"
#include "internal.h"
#include "../../numeric_text.h"
#include <ctype.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

/* The HTML parser owns immutable strings and attributes. Each live DOM node
 * holds a traced reference to that storage, even after removal or adoption.
 * The first member also lets the HTML serializer follow the live tree. */
typedef struct Node Node;

struct Node {
  HtmlNode html;
  ZxValue policy, fullscreen, window_listeners;
  ZxValue mutations;
  int printing, print_pending;
  ZxValue cookies;
  double scroll_y;
  ZxValue canvas;
  ZxValue top_layer, previous_focus, return_value, toggle_event;
  int modal, popover_open, closing, opening;
  int selection_cleared, option_dirty;
  ZxValue self, storage, content, value, custom_error, collections;
  ZxValue dataset, handlers, checked, focus, stream, implementation;
  ZxValue window, frame, style, listeners;
  ZxValue address, inherited_base, history, navigation, entries;
  ZxValue media, image_url;
  ZxValue registry, definition, internals, states, form_value, node_classes;
  ZxValue shadow, shadow_host, associated_form, custom_validity;
  int shadow_closed, form_associated, custom_connected, custom_disabled, initializing;
  double image_density;
  int image_pending;
  double media_time;
  size_t index;
  int closed, isolated, plain_text, windows_1252;
  int writing_script;
  int script_started, separate_group, opaque_origin;
  int sheet_disabled, require_corp;
  ZxValue linked_css, sheet;
  HtmlDocument *attr_store;
  int clicking, resetting, submitting, design_mode;
  size_t selection_start, selection_end;
  int selection_direction;
  Node *last, *previous;
  char *name, *data;
  char *uri, *prefix, *mime;
  char *is; /* The name of a customized element that has no such attribute. */
  int xml, class_number;
};

static Node *first(Node *node) {
  return (Node *)node->html.first_child;
}

static Node *next(Node *node) {
  return (Node *)node->html.next_sibling;
}

static Node *parent(Node *node) {
  return (Node *)node->html.parent;
}

static ZxValue handle(Node *node) {
  return node ? node->self : zx_null();
}

static void trace_node(void *data, void (*mark)(ZxValue)) {
  Node *node = data;
  mark(node->policy);
  mark(node->fullscreen);
  mark(node->window_listeners);
  mark(node->mutations);
  mark(node->cookies);
  mark(node->top_layer);
  mark(node->previous_focus);
  mark(node->return_value);
  mark(node->toggle_event);
  mark(node->window);
  mark(node->address);
  mark(node->inherited_base);
  mark(node->history);
  mark(node->navigation);
  mark(node->entries);
  mark(node->linked_css);
  mark(node->sheet);
  mark(node->media);
  mark(node->registry);
  mark(node->definition);
  mark(node->node_classes);
  mark(node->internals);
  mark(node->states);
  mark(node->form_value);
  mark(node->shadow);
  mark(node->shadow_host);
  mark(node->associated_form);
  mark(node->custom_validity);
  mark(node->image_url);
  mark(node->frame);
  mark(node->style);
  mark(node->canvas);
  mark(node->listeners);
  mark(node->storage);
  mark(node->content);
  mark(node->value);
  mark(node->custom_error);
  mark(node->collections);
  mark(node->dataset);
  mark(node->handlers);
  mark(node->checked);
  mark(node->focus);
  mark(node->stream);
  mark(node->implementation);
  mark(handle(parent(node)));
  mark(handle(first(node)));
  mark(handle(next(node)));
}

static void free_node(void *data) {
  Node *node = data;
  html_document_free(node->attr_store);
  free(node->name);
  free(node->uri);
  free(node->prefix);
  free(node->mime);
  free(node->is);
  free(node->data);
  free(node);
}

static void free_storage(void *data) {
  html_document_free(data);
}

static const ZxClass storage_class = {"HTML source", free_storage, NULL};
static const ZxClass node_class = {"Node", free_node, trace_node};
static ZxValue access_node(ZxRuntime *, ZxValue, const ZxValue *, size_t);

static Node *unwrap(ZxValue value) {
  Node *node = zx_userdata_data(value, &node_class);
  if (!node) {
    zx_error("expected a DOM node");
  }
  return node;
}

static Node *allocate_node(ZxRuntime *r, HtmlNodeType type) {
  Node *node = calloc(1, sizeof *node);
  if (!node) {
    zx_error("out of memory");
  }
  node->html.type = type;
  node->self =
      zx_userdata(r, &node_class, node, zx_native_closure(r, access_node, NULL, 0));
  return node;
}

static void options_changed(Node *, Node *);
static void detach_overlays(Node *, Node *);
static void remove_overlay(Node *, Node *);
static void mutation_attribute(ZxRuntime *, Node *, const char *);
static void mutation_children(ZxRuntime *, Node *, Node *, int, Node *, Node *);

static void detach(ZxRuntime *r, Node *node) {
  Node *owner = parent(node), *after = next(node), *before = node->previous;
  if (!owner) {
    return;
  }
  Node *root = owner;
  while (parent(root)) {
    root = parent(root);
  }
  options_changed(owner, node);
  detach_overlays(root, node);
  for (Node *p = zx_userdata_data(root->focus, &node_class); p; p = parent(p)) {
    if (p == node) {
      root->focus = zx_void();
      break;
    }
  }
  if (node->previous) {
    node->previous->html.next_sibling = node->html.next_sibling;
  } else {
    owner->html.first_child = node->html.next_sibling;
  }
  if (after) {
    after->previous = node->previous;
  } else {
    owner->last = node->previous;
  }
  node->html.parent = node->html.next_sibling = NULL;
  node->previous = NULL;
  mutation_children(r, owner, node, 0, before, after);
}

static Node *parent_or_host(Node *node) {
  return node->shadow_host.type == ZX_USERDATA ? unwrap(node->shadow_host)
                                               : parent(node);
}

static void append(ZxRuntime *r, Node *owner, Node *node) {
  if (owner->html.type != HTML_ELEMENT && owner->html.type != HTML_DOCUMENT_FRAGMENT &&
      owner->html.type != HTML_DOCUMENT) {
    zx_error("this node cannot contain children");
  }
  for (Node *ancestor = owner; ancestor; ancestor = parent_or_host(ancestor)) {
    if (ancestor == node) {
      zx_error("cannot append an ancestor");
    }
  }
  if (node->html.type == HTML_DOCUMENT_FRAGMENT) {
    while (first(node)) {
      append(r, owner, first(node));
    }
    return;
  }
  detach(r, node);
  node->previous = owner->last;
  node->html.parent = &owner->html;
  if (owner->last) {
    owner->last->html.next_sibling = &node->html;
  } else {
    owner->html.first_child = &node->html;
  }
  owner->last = node;
  options_changed(owner, node);
  mutation_children(r, owner, node, 1, node->previous, next(node));
}

static Node *import_node(ZxRuntime *r, const HtmlNode *source, ZxValue storage,
                         unsigned depth) {
  if (depth > 1024) {
    zx_error("DOM tree nesting limit exceeded");
  }
  Node *node = allocate_node(r, source->type);
  node->storage = storage;
  node->html = *source;
  node->html.parent = node->html.next_sibling = node->html.first_child = NULL;
  for (const HtmlNode *child = source->first_child; child;
       child = child->next_sibling) {
    append(r, node, import_node(r, child, storage, depth + 1));
  }
  if (source->template_content) {
    Node *content = import_node(r, source->template_content, storage, depth + 1);
    node->content = content->self;
    node->html.template_content = &content->html;
  }
  return node;
}

static void details_parsed(ZxRuntime *, Node *);

static Node *import_tree(ZxRuntime *r, HtmlDocument *document) {
  if (!document) {
    zx_error("cannot allocate HTML document");
  }
  ZxValue storage = zx_userdata(r, &storage_class, document, zx_void());
  Node *root = import_node(r, html_document_root(document), storage, 0);
  details_parsed(r, root);
  return root;
}

/* A text or a comment. */
static Node *data_node(ZxRuntime *r, HtmlNodeType type, ZxValue value) {
  Node *node = allocate_node(r, type);
  node->data = zx_to_utf8_bytes(r, value, &node->html.data_length);
  node->html.data = node->data;
  return node;
}

static Node *text_node(ZxRuntime *r, ZxValue value) {
  return data_node(r, HTML_TEXT, value);
}

/* Walk only this subtree. Templates have a separate fragment and are absent
 * from the containing document's text and selector results. */
static Node *after_subtree(Node *root, Node *node) {
  while (node != root && !next(node)) {
    node = parent(node);
  }
  return node == root ? NULL : next(node);
}

static Node *following(Node *root, Node *node) {
  return first(node) ? first(node) : after_subtree(root, node);
}

static Node *next_text_node(Node *root, Node *node, int skip_scripts) {
  if (skip_scripts && node->html.type == HTML_ELEMENT &&
      (node->html.ns == HTML_NS_HTML || node->html.ns == HTML_NS_SVG) &&
      !strcmp(node->html.name, "script")) {
    return after_subtree(root, node);
  }
  return following(root, node);
}

static ZxValue descendant_text(ZxRuntime *r, Node *root, int skip_scripts) {
  if (root->html.type == HTML_TEXT || root->html.type == HTML_COMMENT) {
    return zx_utf8_bytes(r, root->html.data, root->html.data_length);
  }
  size_t length = 0;
  for (Node *node = first(root); node;
       node = next_text_node(root, node, skip_scripts)) {
    if (node->html.type == HTML_TEXT) {
      if (node->html.data_length > SIZE_MAX - length) {
        zx_error("text content too large");
      }
      length += node->html.data_length;
    }
  }
  if (!length) {
    return zx_utf8(r, "");
  }
  char *bytes = malloc(length);
  if (!bytes) {
    zx_error("out of memory");
  }
  size_t at = 0;
  for (Node *node = first(root); node;
       node = next_text_node(root, node, skip_scripts)) {
    if (node->html.type == HTML_TEXT) {
      memcpy(bytes + at, node->html.data, node->html.data_length);
      at += node->html.data_length;
    }
  }
  ZxValue result = zx_utf8_bytes(r, bytes, length);
  free(bytes);
  return result;
}

static ZxValue text_content(ZxRuntime *r, Node *root) {
  return descendant_text(r, root, 0);
}

static void push(ZxRuntime *, ZxValue, ZxValue);
static void custom_tree(ZxRuntime *, Node *, int);

static Node *xml_fragment(ZxRuntime *, Node *, ZxValue);

static void replace_content(ZxRuntime *r, Node *node, ZxValue value, int markup) {
  if (value.type == ZX_NULL) {
    value = zx_utf8(r, "");
  }
  Node *child = NULL;
  if (markup && node->xml) {
    child = xml_fragment(r, node, value);
  } else if (markup) {
    Node *context =
        node->shadow_host.type == ZX_USERDATA ? unwrap(node->shadow_host) : node;
    if (context->html.type != HTML_ELEMENT) {
      zx_error("innerHTML requires an element");
    }
    size_t length;
    char *bytes = zx_to_utf8_bytes(r, value, &length);
    HtmlDocument *parsed = html_parse_markup(&context->html, bytes, length, 1);
    free(bytes);
    child = import_tree(r, parsed);
    if (node->html.template_content) {
      node = unwrap(node->content);
    }
  } else if (node->html.type == HTML_TEXT || node->html.type == HTML_COMMENT) {
    free(node->data);
    node->data = zx_to_utf8_bytes(r, value, &node->html.data_length);
    node->html.data = node->data;
    return;
  } else if (value.type != ZX_STRING || value.heap->length) {
    child = text_node(r, value);
  }
  ZxValue removed = zx_array(r, NULL, 0);
  while (first(node)) {
    Node *old = first(node);
    if (old->html.type == HTML_ELEMENT) {
      push(r, removed, old->self);
    }
    detach(r, old);
  }
  if (child) {
    append(r, node, child);
  }
  ZxRoots roots = {r->roots, &removed, 1};
  r->roots = &roots;
  for (size_t i = 0; i < removed.heap->length; i++) {
    custom_tree(r, unwrap(removed.heap->items[i]), 0);
  }
  r->roots = roots.parent;
  if (markup) {
    custom_tree(r, node, 0);
  }
}

static int token_in(const char *list, const char *token) {
  const char *space = " \t\n\r\f";
  size_t length = strlen(token);
  while (list && *list) {
    list += strspn(list, space);
    size_t size = strcspn(list, space);
    if (size && size == length && !memcmp(list, token, size)) {
      return 1;
    }
    list += size;
  }
  return 0;
}

#include "dom_selectors.h"

static int matches_one(Node *node, const char *selector, int by_id) {
  if (node->html.type != HTML_ELEMENT) {
    return 0;
  }
  if (by_id || *selector == '#') {
    const char *id = html_element_attribute(&node->html, "id");
    return id && *id && !strcmp(id, selector + !by_id);
  }
  if (*selector == '.') {
    return token_in(html_element_attribute(&node->html, "class"), selector + 1);
  }
  size_t length =
      *selector == '*'
          ? 1
          : strspn(selector,
                   "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_");
  if (length && *selector != '*' &&
      (strlen(node->html.name) != length ||
       strncasecmp(node->html.name, selector, length))) {
    return 0;
  }
  selector += length;
  if (*selector == '[') {
    return attribute_matches(node, selector + 1);
  }
  if (*selector == ':') {
    return pseudo_matches(node, selector);
  }
  if (!length || *selector) {
    zx_error("unsupported DOM selector");
  }
  return 1;
}

/* Commas in quoted attribute values and functional selectors belong to
 * that selector, not to the outer selector list. */
static int matches(Node *node, const char *selector, int by_id) {
  if (by_id || !strchr(selector, ',')) {
    return matches_one(node, selector, by_id);
  }
  int quote = 0, depth = 0, found = 0;
  const char *start = selector;
  for (const char *p = start;; p++) {
    if (!*p || (*p == ',' && !quote && !depth)) {
      while (start < p && isspace((unsigned char)*start)) {
        start++;
      }
      const char *end = p;
      while (end > start && isspace((unsigned char)end[-1])) {
        end--;
      }
      if (end == start || end - start > 4096) {
        zx_error("invalid DOM selector");
      }
      char part[4097];
      memcpy(part, start, (size_t)(end - start));
      part[end - start] = 0;
      found |= matches_one(node, part, 0);
      if (!*p) {
        return found;
      }
      start = p + 1;
    } else if (*p == '\\' && p[1]) {
      p++;
    } else if (quote) {
      if (*p == quote) {
        quote = 0;
      }
    } else if (*p == '\'' || *p == '"') {
      quote = *p;
    } else if (*p == '(' || *p == '[') {
      depth++;
    } else if ((*p == ')' || *p == ']') && depth) {
      depth--;
    }
  }
}

static void push(ZxRuntime *r, ZxValue array, ZxValue value) {
  zx_set(r, array, zx_number((double)array.heap->length), value);
}

static ZxValue query(ZxRuntime *r, Node *root, const char *selector, int by_id,
                     int all) {
  ZxValue result = all ? zx_array(r, NULL, 0) : zx_null();
  for (Node *node = first(root); node; node = following(root, node)) {
    if (matches(node, selector, by_id)) {
      if (!all) {
        return node->self;
      }
      push(r, result, node->self);
    }
  }
  return result;
}

static ZxValue token_method(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                            size_t count) {
  (void)r;
  if (count != 1) {
    zx_error("token lookup needs one argument");
  }
  ZxValue list = fn.heap->items[0];
  if (zx_truth(fn.heap->items[1])) {
    for (size_t i = 0; i < list.heap->length; i++) {
      if (zx_same_value(list.heap->items[i], args[0])) {
        return zx_boolean(1);
      }
    }
    return zx_boolean(0);
  }
  if (args[0].type != ZX_NUMBER) {
    zx_error("item requires a numeric index");
  }
  double at = args[0].number;
  return at >= 0 && at < (double)list.heap->length ? list.heap->items[(size_t)at]
                                                   : zx_null();
}

static ZxValue token_supports(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                              size_t count) {
  if (!count) {
    zx_error("supports needs a token");
  }
  char *tokens = zx_to_utf8(r, fn.heap->items[0]);
  char *value = zx_to_utf8(r, zx_text(r, args[0]));
  for (char *p = value; *p; p++) {
    *p = (char)html_ascii_lower((unsigned char)*p);
  }
  int supported = *value && !strpbrk(value, " \t\n\r\f") && token_in(tokens, value);
  free(tokens);
  free(value);
  return zx_boolean(supported);
}

static ZxValue token_list(ZxRuntime *r, const char *text, const char *supported) {
  ZxValue list = zx_array(r, NULL, 0);
  const char *space = " \t\n\r\f";
  while (text && *text) {
    text += strspn(text, space);
    size_t size = strcspn(text, space);
    if (!size) {
      break;
    }
    ZxValue token = zx_utf8_bytes(r, text, size);
    int seen = 0;
    for (size_t i = 0; i < list.heap->length; i++) {
      if (zx_same_value(list.heap->items[i], token)) {
        seen = 1;
        break;
      }
    }
    if (!seen) {
      push(r, list, token);
    }
    text += size;
  }
  ZxValue item[] = {list, zx_boolean(0)}, contains[] = {list, zx_boolean(1)};
  ZxValue keys[] = {zx_utf8(r, "length"), zx_utf8(r, "item"), zx_utf8(r, "contains")};
  ZxValue values[] = {zx_number((double)list.heap->length),
                      zx_native_closure(r, token_method, item, 2),
                      zx_native_closure(r, token_method, contains, 2)};
  ZxValue result = zx_object(r, keys, values, 3);
  if (supported) {
    ZxValue tokens = zx_utf8(r, supported);
    zx_set(r, result, zx_utf8(r, "supports"),
           zx_native_closure(r, token_supports, &tokens, 1));
  }
  for (size_t i = 0; i < list.heap->length; i++) {
    zx_set(r, result, zx_text(r, zx_number(i)), list.heap->items[i]);
  }
  return result;
}

static Node *element_named(ZxRuntime *r, ZxValue value, int html) {
  Node *node = allocate_node(r, HTML_ELEMENT);
  node->name = zx_to_utf8(r, value);
  if (!*node->name || strpbrk(node->name, " \t\n\r\f/>") != NULL) {
    zx_error("invalid element name");
  }
  if (html) {
    for (char *c = node->name; *c; c++) {
      *c = (char)tolower((unsigned char)*c);
    }
  }
  node->html.name = node->name;
  if (html && !strcmp(node->name, "template")) {
    Node *fragment = allocate_node(r, HTML_DOCUMENT_FRAGMENT);
    node->content = fragment->self;
    node->html.template_content = &fragment->html;
  }
  return node;
}

static Node *create_element(ZxRuntime *r, ZxValue value) {
  return element_named(r, value, 1);
}

/* IDL members implemented here are ASCII. Keep the spelling on the stack,
 * including when a property getter or method raises an exception. */
static void member_name(ZxValue key, char name[64]) {
  if (zx_is_symbol(key)) {
    strcpy(name, "[symbol]"); /* No member of the host has one. */
    return;
  }
  if (key.type != ZX_STRING || key.heap->length >= 64) {
    zx_error("unsupported DOM member name");
  }
  for (size_t i = 0; i < key.heap->length; i++) {
    unsigned c = key.heap->text[i];
    if (!c || c > 127) {
      zx_error("unsupported DOM member name");
    }
    name[i] = (char)c;
  }
  name[key.heap->length] = 0;
}

static ZxValue field(ZxRuntime *r, ZxValue object, const char *name) {
  return zx_get(r, object, zx_utf8(r, name));
}

static void put(ZxRuntime *r, ZxValue object, const char *name, ZxValue value) {
  zx_set(r, object, zx_utf8(r, name), value);
}

static void link_parent(ZxRuntime *r, ZxValue value, ZxValue parent) {
  if (parent.type == ZX_OBJECT) {
    ZxValue args[] = {value, parent};
    zx_call(r, zx_builtin(r, ZX_BUILTIN_PARENT_SET), args, 2);
  }
}

/* The fields that a program gives to an object of the host; they inherit nothing. */
static ZxValue own_fields(ZxRuntime *r) {
  ZxValue pair[] = {zx_object(r, NULL, NULL, 0), zx_null()};
  zx_call(r, zx_builtin(r, ZX_BUILTIN_PARENT_SET), pair, 2);
  return pair[0];
}

/* The same in a SLOT that stays empty until the program sets one. */
static ZxValue read_own(ZxRuntime *r, ZxValue slot, ZxValue key) {
  return slot.type == ZX_VOID ? slot : zx_get(r, slot, key);
}

static void write_own(ZxRuntime *r, ZxValue *slot, ZxValue key, ZxValue value) {
  if (slot->type == ZX_VOID) {
    *slot = own_fields(r);
  }
  zx_set(r, *slot, key, value);
}

static void canvas_attribute_changed(ZxRuntime *, Node *);
static void image_attribute_changed(ZxRuntime *, Node *, const char *);
static void custom_attribute(ZxRuntime *, Node *, const char *, ZxValue);
static void custom_callback(ZxRuntime *, Node *, const char *, const ZxValue *, size_t);
static void select_attribute_changed(Node *, const char *);
#include "dom_attributes.h"
static _Noreturn void dom_exception(ZxRuntime *, const char *, const char *);
#include "dom_xml.h"
#include "dom_markup.h"
#include "dom_controls.h"

/* An error of the language, or with another name one like a DOMException. */
static ZxValue dom_error(ZxRuntime *r, const char *name, const char *message) {
  static const struct {
    const char *name;
    int constructor;
  } known[] = {{"TypeError", ZX_BUILTIN_TYPE_ERROR},
               {"RangeError", ZX_BUILTIN_RANGE_ERROR},
               {"SyntaxError", ZX_BUILTIN_SYNTAX_ERROR}};

  ZxValue text = zx_utf8(r, message);
  for (size_t i = 0; i < sizeof known / sizeof *known; i++) {
    if (!strcmp(name, known[i].name)) {
      return zx_call(r, zx_builtin(r, known[i].constructor), &text, 1);
    }
  }
  ZxValue error = zx_call(r, zx_builtin(r, ZX_BUILTIN_ERROR), &text, 1);
  put(r, error, "name", zx_utf8(r, name));
  return error;
}

static _Noreturn void dom_exception(ZxRuntime *r, const char *name,
                                    const char *message) {
  zx_throw(r, dom_error(r, name, message));
}

static void navigate_fragment(ZxRuntime *, Node *, ZxValue);
#include "dom_editing.h"
#include "dom_tasks.h"
#include "dom_mutations.h"
static void javascript_navigation(ZxRuntime *, Node *, ZxValue);
static void hyperlink_audit(ZxRuntime *, Node *);
#include "dom_url.h"
#include "dom_events.h"
#include "dom_overlays.h"
#include "dom_raster.h"
#include "dom_style.h"
#include "dom_inner_text.h"
#include "dom_canvas.h"
#include "dom_geometry.h"
#include "dom_cookies.h"
#include "dom_history.h"
#include "dom_messages.h"
#include "dom_stream.h"
#include "dom_blob.h"
#include "dom_form_data.h"
#include "dom_custom.h"
#include "dom_transfer.h"
#include "dom_navigator.h"
#include "dom_workers.h"
#include "dom_audio_worklet.h"
#include "dom_media.h"
#include "dom_image.h"
#include "dom_sanitize.h"
#include "dom_html_stream.h"
#include "dom_frames.h"
#include "dom_socket.h"
#include "dom_presentation.h"
#include "dom_node_classes.h"
#include "dom_window.h"

/* A clone copies the content attribute state, not live control state. Text
 * and name storage is duplicated so later edits cannot alias the original. */
static Node *clone_tree(ZxRuntime *r, Node *source, int deep) {
  Node *copy = allocate_node(r, source->html.type);
  copy->storage = source->storage;
  copy->xml = source->xml;
  copy->uri = source->uri ? strdup(source->uri) : NULL;
  copy->html.is = copy->is = source->is ? strdup(source->is) : NULL;
  /* The texts of a parsed node belong to its storage, which the copy keeps too. */
  copy->html.name = source->html.name;
  copy->html.ns = source->html.ns;
  copy->html.public_id = source->html.public_id;
  copy->html.system_id = source->html.system_id;
  copy->html.data = source->html.data;
  copy->html.data_length = source->html.data_length;
  if (source->name) {
    copy->name = strdup(source->name);
    if (!copy->name) {
      zx_error("out of memory");
    }
    copy->html.name = copy->name;
  }
  if (source->data) {
    copy->data = strdup(source->data);
    if (!copy->data) {
      zx_error("out of memory");
    }
    copy->html.data = copy->data;
    copy->html.data_length = strlen(copy->data);
  }
  for (const HtmlAttribute *a = source->html.attributes; a; a = a->next) {
    write_attribute(r, copy, a->name, zx_utf8(r, a->value), 0);
  }
  if (deep) {
    for (Node *child = first(source); child; child = next(child)) {
      append(r, copy, clone_tree(r, child, 1));
    }
  }
  if (source->html.template_content) {
    Node *content = deep ? clone_tree(r, unwrap(source->content), 1)
                         : allocate_node(r, HTML_DOCUMENT_FRAGMENT);
    copy->content = content->self;
    copy->html.template_content = &content->html;
  }
  return copy;
}

static ZxValue node_method(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                           size_t count) {
  Node *node = unwrap(fn.heap->items[0]);
  char method[64];
  member_name(fn.heap->items[1], method);
  ZxValue result = zx_void();
  if (!strcmp(method, "evaluate")) {
    return xpath_evaluate(r, args, count);
  }
  if (!strcmp(method, "getElementsByTagName") && count) {
    char *tag = zx_to_utf8(r, zx_text(r, args[0]));
    ZxValue matches = zx_array(r, NULL, 0);
    for (Node *n = first(node); n; n = following(node, n)) {
      if (n->html.type == HTML_ELEMENT &&
          (!strcmp(tag, "*") ||
           !(n->xml ? strcmp(n->html.name, tag) : strcasecmp(n->html.name, tag)))) {
        push(r, matches, n->self);
      }
    }
    free(tag);
    return matches;
  }
  if (!strcmp(method, "createElementNS")) {
    if (count < 2) {
      dom_exception(r, "TypeError", "createElementNS needs a namespace and name");
    }
    Node *child = element_named(r, args[1], 0);
    child->uri = args[0].type == ZX_NULL ? NULL : zx_to_utf8(r, args[0]);
    if (child->uri && !strcmp(child->uri, "http://www.w3.org/2000/svg")) {
      child->html.ns = HTML_NS_SVG;
    } else if (child->uri &&
               !strcmp(child->uri, "http://www.w3.org/1998/Math/MathML")) {
      child->html.ns = HTML_NS_MATH;
    } else if (!child->uri || strcmp(child->uri, "http://www.w3.org/1999/xhtml")) {
      child->xml = 1;
    }
    return child->self;
  }
  if (token_in("attachInternals attachShadow moveBefore createElement", method)) {
    return custom_method(r, node, method, args, count);
  }
  if (token_in("streamHTML streamHTMLUnsafe", method)) {
    return html_stream(r, node, !strcmp(method, "streamHTML"),
                       count ? args[0] : zx_void());
  }
  if (token_in("setHTML setHTMLUnsafe", method)) {
    set_html(r, node, args, count, !strcmp(method, "setHTML"));
    return zx_void();
  }
  if (!strcmp(method, "createDocumentFragment")) {
    return allocate_node(r, HTML_DOCUMENT_FRAGMENT)->self;
  }
  if (!strcmp(method, "createRange")) {
    return create_range(r, node);
  }
  if (node->html.type == HTML_DOCUMENT &&
      token_in("open close write writeln", method)) {
    return document_stream(r, node, method, args, count);
  }
  if (!strcmp(method, "focus") || !strcmp(method, "blur")) {
    focus_node(r, node, !strcmp(method, "focus"));
  } else if (!strcmp(method, "click")) {
    activate(r, node);
  } else if (!strcmp(method, "insertAdjacentHTML")) {
    if (count != 2) {
      zx_error("insertAdjacentHTML requires a position and markup");
    }
    char position[64];
    member_name(args[0], position);
    insert_markup(r, node, position, args[1]);
  } else if (!strcmp(method, "setAttribute") || !strcmp(method, "removeAttribute")) {
    int remove = !strcmp(method, "removeAttribute");
    if (count != (size_t)(remove ? 1 : 2)) {
      zx_error("invalid attribute arguments");
    }
    char *key = zx_to_utf8(r, args[0]);
    if (!*key || strpbrk(key, " \t\n\r\f/=>\"'")) {
      free(key);
      zx_error("invalid attribute name");
    }
    write_attribute(r, node, key, remove ? zx_void() : args[1], remove);
    int reload = element_in(node, "iframe") && !strcasecmp(key, "srcdoc");
    free(key);
    if (reload) {
      frame_load(r, node, 1);
    }
  } else if (!strcmp(method, "append")) {
    for (size_t i = 0; i < count; i++) {
      Node *child =
          args[i].type == ZX_USERDATA ? unwrap(args[i]) : text_node(r, args[i]);
      custom_append(r, node, child);
      update_images(r, element_in(node, "picture") ? node : child);
      script_connected(r, child);
      if (element_in(child, "iframe")) {
        frame_load(r, child, 1);
      }
    }
  } else if (!strcmp(method, "remove") && count && element_in(node, "select")) {
    remove_option(r, node, args[0]);
  } else if (!strcmp(method, "remove")) {
    detach(r, node);
    custom_tree(r, node, 0);
    frame_removed(r, node);
  } else if (!strcmp(method, "cloneNode")) {
    Node *copy = clone_tree(r, node, count && zx_truth(args[0]));
    /* The parts of a template become custom elements where they are inserted. */
    copy->registry = custom_registry(node);
    custom_tree(r, copy, 0);
    return copy->self;
  } else if (!strcmp(method, "insertBefore")) {
    if (count != 2) {
      dom_exception(r, "TypeError", "insertBefore needs a node and reference");
    }
    Node *child = unwrap(args[0]);
    Node *before = args[1].type == ZX_NULL ? NULL : unwrap(args[1]);
    if (before && parent(before) != node) {
      dom_exception(r, "NotFoundError", "invalid insertion reference");
    }
    if (child->shadow_host.type == ZX_USERDATA) {
      dom_exception(r, "HierarchyRequestError", "cannot insert a shadow root");
    }
    for (Node *p = node; p; p = parent_or_host(p)) {
      if (p == child) {
        dom_exception(r, "HierarchyRequestError", "cyclic node insertion");
      }
    }
    if (child != before) {
      int moving = parent(child) && custom_is_connected(child);
      if (before) {
        Node *fragment = allocate_node(r, HTML_DOCUMENT_FRAGMENT);
        append(r, fragment, child);
        insert_fragment(r, node, before, fragment);
      } else {
        append(r, node, child);
      }
      custom_tree(r, child->html.type == HTML_DOCUMENT_FRAGMENT ? node : child,
                  moving ? CE_MOVE_RECONNECT : 0);
      update_images(r, element_in(node, "picture") ? node : child);
      script_connected(r, child);
      if (element_in(child, "iframe")) {
        frame_load(r, child, 1);
      }
    }
    return args[0];
  } else if (count != 1) {
    zx_error("DOM method requires one argument");
  } else if (!strcmp(method, "appendChild")) {
    Node *child = unwrap(args[0]);
    custom_append(r, node, child);
    update_images(r, element_in(node, "picture") ? node : child);
    script_connected(r, child);
    if (element_in(child, "iframe")) {
      frame_load(r, child, 1);
    }
    result = args[0];
  } else if (!strcmp(method, "removeChild")) {
    Node *child = unwrap(args[0]);
    if (parent(child) != node) {
      zx_error("node is not a child of this parent");
    }
    detach(r, child);
    custom_tree(r, child, 0);
    frame_removed(r, child);
    result = args[0];
  } else if (!strcmp(method, "contains")) {
    Node *other = zx_userdata_data(args[0], &node_class);
    while (other && other != node) {
      other = parent(other);
    }
    result = zx_boolean(other == node);
  } else if (!strcmp(method, "createEvent")) {
    return create_event(r, args[0]);
  } else if (!strcmp(method, "createTextNode")) {
    result = text_node(r, args[0])->self;
  } else if (!strcmp(method, "createComment")) {
    result = data_node(r, HTML_COMMENT, zx_text(r, args[0]))->self;
  } else {
    char *text = zx_to_utf8(r, args[0]);
    if (!strcmp(method, "getAttribute") || !strcmp(method, "hasAttribute")) {
      const char *value = attribute(node, text);
      result = !strcmp(method, "hasAttribute") ? zx_boolean(value != NULL)
               : value                         ? zx_utf8(r, value)
                                               : zx_null();
    } else if (!strcmp(method, "matches")) {
      result = zx_boolean(matches(node, text, 0));
    } else if (!strcmp(method, "closest")) {
      while (node && !matches(node, text, 0)) {
        node = parent(node);
      }
      result = handle(node);
    } else {
      result = query(r, node, text, !strcmp(method, "getElementById"),
                     !strcmp(method, "querySelectorAll"));
    }
    free(text);
  }
  return result;
}

static ZxValue method(ZxRuntime *r, Node *node, ZxValue key) {
  ZxValue captures[] = {node->self, key};
  return zx_native_closure(r, node_method, captures, 2);
}

static ZxValue read_node(ZxRuntime *r, Node *node, const char *name, ZxValue key) {
  if (!strcmp(name, "customElementRegistry")) {
    return custom_registry(node);
  }
  if (!strcmp(name, "ownerDocument")) {
    if (node->html.type == HTML_DOCUMENT) {
      return zx_null();
    }
    Node *root = node;
    while (parent_or_host(root)) {
      root = parent_or_host(root);
    }
    return root->html.type == HTML_DOCUMENT ? root->self : host_state(r).heap->items[0];
  }
  if (!strcmp(name, "shadowRoot")) {
    return !node->shadow_closed && node->shadow.type == ZX_USERDATA ? node->shadow
                                                                    : zx_null();
  }
  if (node->shadow_host.type == ZX_USERDATA && !strcmp(name, "host")) {
    return node->shadow_host;
  }
  if (token_in("attachInternals attachShadow moveBefore", name)) {
    return method(r, node, key);
  }
  if (element_in(node, "canvas") &&
      token_in("getContext width height toDataURL", name)) {
    return canvas_node_read(r, node, name, key);
  }
  if (token_in("addEventListener removeEventListener dispatchEvent", name)) {
    if (node->listeners.type == ZX_VOID) {
      node->listeners = zx_object(r, NULL, NULL, 0);
    }
    return listener_method(r, node->self, node->listeners, name);
  }
  static const char *const methods[] = {
      "insertBefore",     "append",       "appendChild", "remove",  "removeChild",
      "cloneNode",        "contains",     "matches",     "closest", "querySelector",
      "querySelectorAll", "getAttribute", "hasAttribute"};
  for (size_t i = 0; i < sizeof methods / sizeof *methods; i++) {
    if (!strcmp(name, methods[i])) {
      return method(r, node, key);
    }
  }
  HtmlNode *html = &node->html;
  if (!strcmp(name, "baseURI")) {
    return document_base(r, tree_root(node));
  }
  if (html->type == HTML_DOCUMENT) {
    if (token_in("getElementsByTagName evaluate", name)) {
      return method(r, node, key);
    }
    if (!strcmp(name, "documentElement")) {
      Node *root = first(node);
      while (root && root->html.type != HTML_ELEMENT) {
        root = next(root);
      }
      return handle(root);
    }
    if (token_in("URL documentURI", name)) {
      return document_url(r, node);
    }
    if (!strcmp(name, "location")) {
      return node->window.type == ZX_VOID ? zx_null()
                                          : field(r, node->window, "location");
    }
    if (token_in("hidden visibilityState", name)) {
      int hidden = node->window.type == ZX_VOID || node->closed;
      return !strcmp(name, "hidden") ? zx_boolean(hidden)
                                     : zx_utf8(r, hidden ? "hidden" : "visible");
    }
    if (token_in(
            "createEvent createDocumentFragment createRange open close write writeln",
            name)) {
      return method(r, node, key);
    }
    if (!strcmp(name, "defaultView")) {
      return node->window.type == ZX_VOID ? zx_null() : node->window;
    }
    if (!strcmp(name, "implementation")) {
      if (node->implementation.type == ZX_VOID) {
        ZxValue factory = zx_native_closure(r, create_html_document, NULL, 0);
        ZxValue property = zx_utf8(r, "createHTMLDocument");
        node->implementation = zx_object(r, &property, &factory, 1);
      }
      return node->implementation;
    }
    if (!strcmp(name, "title")) {
      return collapsed_text(r, title_element(node));
    }
    if (!strcmp(name, "designMode")) {
      return zx_utf8(r, node->design_mode ? "on" : "off");
    }
    if (!strcmp(name, "featurePolicy")) {
      return feature_policy(r, node);
    }
    if (!strcmp(name, "fullscreenEnabled")) {
      return zx_boolean(fullscreen_enabled(r, node));
    }
    if (!strcmp(name, "fullscreenElement")) {
      return node->fullscreen.type == ZX_USERDATA ? node->fullscreen : zx_null();
    }
    if (!strcmp(name, "exitFullscreen")) {
      return zx_native_closure(r, fullscreen_action, &node->self, 1);
    }
    if (!strcmp(name, "cookie")) {
      return document_cookies(r, node, NULL);
    }
    if (!strcmp(name, "elementFromPoint")) {
      return zx_native_closure(r, geometry_method, &node->self, 1);
    }
    if (!strcmp(name, "all")) {
      return collection(r, node, ALL_ELEMENTS);
    }
    if (!strcmp(name, "activeElement")) {
      if (node->focus.type == ZX_USERDATA) {
        return node->focus;
      }
      ZxValue body = query(r, node, "body", 0, 0);
      return body.type == ZX_NULL ? query(r, node, "html", 0, 0) : body;
    }
    if (!strcmp(name, "readyState")) {
      return zx_utf8(r, node->stream.type == ZX_STRING ? "loading" : "complete");
    }
    if (!strcmp(name, "characterSet") || !strcmp(name, "charset") ||
        !strcmp(name, "inputEncoding")) {
      return zx_utf8(r, node->windows_1252 ? "windows-1252" : "UTF-8");
    }
    if (!strcmp(name, "compatMode")) {
      Node *doctype = first(node);
      while (doctype && doctype->html.type == HTML_COMMENT) {
        doctype = next(doctype);
      }
      int standard = doctype && doctype->html.type == HTML_DOCTYPE &&
                     doctype->html.name && !strcasecmp(doctype->html.name, "html");
      return zx_utf8(r, standard ? "CSS1Compat" : "BackCompat");
    }
    if (!strcmp(name, "contentType")) {
      return zx_utf8(r, node->mime         ? node->mime
                        : node->plain_text ? "text/plain"
                                           : "text/html");
    }
    if (!strcmp(name, "createElementNS") || !strcmp(name, "createElement") ||
        token_in("createTextNode createComment getElementById", name)) {
      return method(r, node, key);
    }
    if (!strcmp(name, "body") || !strcmp(name, "head")) {
      return query(r, node, name, 0, 0);
    }
  }
  if (!strcmp(name, "isConnected")) {
    return zx_boolean(custom_is_connected(node));
  }
  if (!strcmp(name, "parentNode") || !strcmp(name, "parentElement")) {
    Node *owner = parent(node);
    if (!strcmp(name, "parentElement") && owner && owner->html.type != HTML_ELEMENT) {
      return zx_null();
    }
    return handle(owner);
  }
  if (!strcmp(name, "firstChild") || !strcmp(name, "lastChild") ||
      !strcmp(name, "firstElementChild") || !strcmp(name, "lastElementChild") ||
      !strcmp(name, "nextSibling") || !strcmp(name, "previousSibling") ||
      !strcmp(name, "nextElementSibling") || !strcmp(name, "previousElementSibling")) {
    int back = name[0] == 'l' || name[0] == 'p';
    Node *child = name[0] == 'l'   ? node->last
                  : name[0] == 'p' ? node->previous
                  : name[0] == 'n' ? next(node)
                                   : first(node);
    if (strstr(name, "Element")) {
      while (child && child->html.type != HTML_ELEMENT) {
        child = back ? child->previous : next(child);
      }
    }
    return handle(child);
  }
  if (!strcmp(name, "childNodes") || !strcmp(name, "children") ||
      !strcmp(name, "childElementCount")) {
    if (!strcmp(name, "childElementCount")) {
      ZxValue children = zx_array(r, NULL, 0);
      for (Node *child = first(node); child; child = next(child)) {
        if (child->html.type == HTML_ELEMENT) {
          push(r, children, child->self);
        }
      }
      return zx_number((double)children.heap->length);
    }
    return collection(r, node,
                      !strcmp(name, "children") ? CHILD_ELEMENTS : CHILD_NODES);
  }
  if (!strcmp(name, "nodeType")) {
    static const int types[] = {9, 10, 1, 3, 8, 7, 11};
    return zx_number(types[html->type]);
  }
  int text = html->type == HTML_TEXT || html->type == HTML_COMMENT;
  if (!strcmp(name, "nodeValue") || (text && !strcmp(name, "data"))) {
    return text ? text_content(r, node) : zx_null();
  }
  if (text && !strcmp(name, "length")) {
    return zx_number((double)text_content(r, node).heap->length);
  }
  if (!strcmp(name, "nodeName") && html->type != HTML_ELEMENT) {
    return zx_utf8(r, html->type == HTML_TEXT                ? "#text"
                      : html->type == HTML_COMMENT           ? "#comment"
                      : html->type == HTML_DOCUMENT          ? "#document"
                      : html->type == HTML_DOCUMENT_FRAGMENT ? "#document-fragment"
                                                             : html->name);
  }
  if (!strcmp(name, "textContent") ||
      (element_in(node, "script") && !strcmp(name, "text"))) {
    return html->type == HTML_DOCUMENT || html->type == HTML_DOCTYPE
               ? zx_null()
               : text_content(r, node);
  }
  if (!strcmp(name, "innerHTML")) {
    if (node->xml) {
      return serialize_xml(r, node, 1);
    }
    size_t length;
    char *text = html_serialize_children(html, &length);
    if (!text) {
      zx_error("cannot serialize HTML");
    }
    ZxValue value = zx_utf8_bytes(r, text, length);
    free(text);
    return value;
  }
  if (html->type == HTML_ELEMENT) {
    if (element_in(node, "dialog")) {
      if (!strcmp(name, "returnValue")) {
        return node->return_value.type == ZX_STRING ? node->return_value
                                                    : zx_utf8(r, "");
      }
      if (!strcmp(name, "closedBy") && node->modal) {
        const char *mode = attribute(node, "closedby");
        if (!mode || (strcasecmp(mode, "any") && strcasecmp(mode, "none"))) {
          return zx_utf8(r, "closerequest");
        }
      }
    }
    if (!strcmp(name, "requestFullscreen")) {
      return zx_native_closure(r, fullscreen_action, &node->self, 1);
    }
    if (!strcmp(name, "getBoundingClientRect")) {
      return zx_native_closure(r, geometry_method, &node->self, 1);
    }
    if (!strcmp(name, "innerText")) {
      return inner_text(r, node);
    }
    ZxValue overlay = read_overlay(r, node, name);
    if (overlay.type != ZX_VOID) {
      return overlay;
    }
    if (token_in("setHTML setHTMLUnsafe streamHTML streamHTMLUnsafe", name)) {
      return method(r, node, key);
    }
    if (element_in(node, "form") && !strcmp(name, "requestSubmit")) {
      return zx_native_closure(r, request_submit, &node->self, 1);
    }
    if (element_in(node, "input textarea") &&
        token_in("selectionStart selectionEnd selectionDirection select "
                 "setSelectionRange setRangeText stepUp stepDown",
                 name)) {
      return read_editing(r, node, name, key);
    }
    if (element_in(node, "img") &&
        token_in("decode width height naturalWidth naturalHeight currentSrc complete",
                 name)) {
      return read_image(r, node, name);
    }
    if (element_in(node, "audio video") &&
        token_in("currentTime buffered seekable played audioTracks videoTracks "
                 "textTracks addTextTrack networkState readyState duration currentSrc "
                 "paused load canPlayType error",
                 name)) {
      return read_media(r, node, name);
    }
    if (element_in(node, "track") && !strcmp(name, "track")) {
      return element_track(r, node);
    }
    if (element_in(node, "iframe frame") &&
        token_in("contentWindow contentDocument", name)) {
      ZxValue window = frame_window(r, node);
      if (!strcmp(name, "contentWindow")) {
        return window;
      }
      return window.type == ZX_NULL || unwrap(node->content)->isolated ? zx_null()
                                                                       : node->content;
    }
    if ((element_in(node, "a area") &&
         token_in("href origin hash search pathname host hostname port protocol",
                  name)) ||
        (element_in(node, "base link") && !strcmp(name, "href"))) {
      return link_part(r, node, name);
    }
    if (token_in("insertAdjacentHTML setAttribute removeAttribute focus blur click",
                 name)) {
      return method(r, node, key);
    }
    if (!strcmp(name, "outerHTML")) {
      HtmlNode single = node->html;
      single.next_sibling = NULL;
      HtmlNode fragment = {.type = HTML_DOCUMENT_FRAGMENT, .first_child = &single};
      size_t length;
      char *text = html_serialize_children(&fragment, &length);
      if (!text) {
        zx_error("cannot serialize HTML");
      }
      ZxValue value = zx_utf8_bytes(r, text, length);
      free(text);
      return value;
    }
    if (!strcmp(name, "style")) {
      if (node->style.type == ZX_VOID) {
        node->style = style_object(r, node, 0, zx_void());
      }
      return node->style;
    }
    if (!strcmp(name, "ariaLabel")) {
      const char *label = attribute(node, "aria-label");
      return label ? zx_utf8(r, label) : zx_null();
    }
    if (!strcmp(name, "accessKeyLabel")) {
      /* The headless host assigns no keyboard shortcuts. */
      return zx_utf8(r, "");
    }
    if (!strcmp(name, "disabled") && element_in(node, "style")) {
      return zx_boolean(node->sheet_disabled);
    }
    if (!strcmp(name, "sheet") && element_in(node, "style link")) {
      const char *type = attribute(node, "type");
      if ((type && *type && strcasecmp(type, "text/css")) ||
          tree_root(node)->html.type != HTML_DOCUMENT ||
          (element_in(node, "link") && node->linked_css.type != ZX_STRING)) {
        return zx_null();
      }
      if (node->sheet.type == ZX_VOID) {
        node->sheet = zx_object(r, NULL, NULL, 0);
        put(r, node->sheet, "ownerNode", node->self);
        put(r, node->sheet, "type", zx_utf8(r, "text/css"));
        put(r, node->sheet, "href",
            element_in(node, "link") ? link_part(r, node, "href") : zx_null());
      }
      return node->sheet;
    }
    if (token_in("clientWidth clientHeight offsetWidth offsetHeight", name)) {
      if (tree_root(node)->html.type != HTML_DOCUMENT) {
        return zx_number(0);
      }
      for (Node *p = node; p && p->html.type == HTML_ELEMENT; p = parent(p)) {
        char display[512];
        author_style(r, p, NULL, "display", display);
        if (!strcmp(*display ? display : default_display(p), "none")) {
          return zx_number(0);
        }
      }
      return zx_number(round(element_size(r, node, strstr(name, "Width") != NULL, 0)));
    }
    if (!strcmp(name, "dataset")) {
      return dataset(r, node);
    }
    if (supports_handler(node, name)) {
      ZxValue store =
          window_handler(node, name) ? window_handler_store(node) : node->handlers;
      ZxValue handler = store.type == ZX_OBJECT ? zx_get(r, store, key) : zx_void();
      return handler.type == ZX_FUNCTION ? handler : zx_null();
    }
    if (!strcmp(name, "namespaceURI")) {
      const char *uri = dom_namespace(node);
      return uri ? zx_utf8(r, uri) : zx_null();
    }
    if (!strcmp(name, "isContentEditable")) {
      return zx_boolean(editable(node));
    }
    if (!strcmp(name, "localName")) {
      return zx_utf8(r, html->name);
    }
    if (!strcmp(name, "tagName") || !strcmp(name, "nodeName")) {
      ZxValue tag = zx_utf8(r, html->name);
      return !node->xml && html->ns == HTML_NS_HTML ? zx_text_case(r, tag, 1) : tag;
    }
    if (!strcmp(name, "content") && html->template_content) {
      return node->content;
    }

    static const struct {
      const char *property, *tags, *attribute;
    } lists[] = {
        {"classList", NULL, "class"}, {"relList", "a area link form", "rel"},
        {"htmlFor", "output", "for"}, {"sandbox", "iframe", "sandbox"},
        {"sizes", "link", "sizes"},   {"blocking", "link style script", "blocking"}};

    for (size_t i = 0; i < sizeof lists / sizeof *lists; i++) {
      if (!strcmp(name, lists[i].property) &&
          (!lists[i].tags || element_in(node, lists[i].tags))) {
        const char *supported = !strcmp(name, "blocking") ? "render" : NULL;
        return token_list(r, attribute(node, lists[i].attribute), supported);
      }
    }
    ZxValue control = read_control(r, node, name);
    if (control.type != ZX_VOID) {
      return control;
    }
    HtmlProperty value = html_reflected_property(html, name);
    switch (value.type) {
    case HTML_PROPERTY_STRING:
      return zx_utf8(r, value.text);
    case HTML_PROPERTY_INTEGER:
      return zx_number((double)value.number);
    case HTML_PROPERTY_BOOLEAN:
      return zx_boolean(value.number != 0);
    case HTML_PROPERTY_NULL:
      return zx_null();
    default:
      break;
    }
  }
  /* Probing an absent property on a DOM node yields undefined. */
  return zx_void();
}

/* A member that the class of a custom element has goes before the element's own: the
 * program then reads it from the class, and only a setter runs here. */
static int class_member(ZxRuntime *r, Node *node, const ZxValue *args, size_t count) {
  if (node->definition.type != ZX_FUNCTION ||
      node->self.heap->items[1].type == ZX_VOID) {
    return 0;
  }
  ZxValue end = node_prototype(r, active_document(r), node_class_of(node));
  ZxValue member = class_descriptor(r, node->self.heap->items[1], end, args[1]);
  if (member.type == ZX_VOID || count == 2) {
    return member.type != ZX_VOID;
  }
  ZxValue set = field(r, member, "set");
  if (set.type == ZX_FUNCTION) {
    zx_call_this(r, set, node->self, &args[2], 1);
  } else if (field(r, member, "get").type == ZX_FUNCTION) {
    dom_exception(r, "TypeError", "this member of the class has only a getter");
  }
  return set.type == ZX_FUNCTION;
}

/* Sets the attribute behind a property that is a number, one of a few words or true and
 * false in words of its own. */
static int reflect_value(ZxRuntime *r, Node *node, const char *name, ZxValue value) {
  if (html_reflected_property(&node->html, name).type == HTML_PROPERTY_UNKNOWN) {
    return 0;
  }
  char attr[64];
  size_t length = strlen(name);
  for (size_t i = 0; i <= length; i++) {
    attr[i] = (char)(name[i] >= 'A' && name[i] <= 'Z' ? name[i] + 32 : name[i]);
  }
  int on = zx_truth(value),
      none = value.type == ZX_NULL && token_in("crossOrigin popover", name);
  if (!strcmp(name, "hidden") && !zx_same_value(value, zx_utf8(r, "until-found"))) {
    none = !on;
    value = zx_utf8(r, "");
  } else if (token_in("draggable spellcheck", name)) {
    value = zx_utf8(r, on ? "true" : "false");
  } else if (!strcmp(name, "translate")) {
    value = zx_utf8(r, on ? "yes" : "no");
  } else if (!strcmp(name, "autocorrect")) {
    value = zx_utf8(r, on ? "on" : "off");
  }
  write_attribute(r, node, attr, zx_text(r, value), none);
  return 1;
}

static ZxValue access_node(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                           size_t count) {
  (void)fn;
  if (count == 2 && args[1].type == ZX_NUMBER &&
      element_in(unwrap(args[0]), "select")) {
    return zx_get(r, collect(r, unwrap(args[0]), OPTIONS, NULL), args[1]);
  }
  if ((count != 2 && count != 3) ||
      (args[1].type != ZX_STRING && !zx_is_symbol(args[1]))) {
    zx_error("invalid DOM access");
  }
  Node *node = unwrap(args[0]);
  char name[64];
  member_name(args[1], name);
  ZxValue result = zx_void();
  if (class_member(r, node, args, count)) {
    return zx_void();
  }
  if (count == 2) {
    result = read_node(r, node, name, args[1]);
  } else if (element_in(node, "canvas") && token_in("width height", name)) {
    write_attribute(r, node, name, args[2], 0);
  } else if (!strcmp(name, "cookie") && node->html.type == HTML_DOCUMENT) {
    document_cookies(r, node, &args[2]);
  } else if (!strcmp(name, "title") && node->html.type == HTML_DOCUMENT) {
    set_title(r, node, args[2]);
  } else if (!strcmp(name, "designMode") && node->html.type == HTML_DOCUMENT) {
    char *mode = zx_to_utf8(r, args[2]);
    if (!strcasecmp(mode, "on") || !strcasecmp(mode, "off")) {
      node->design_mode = !strcasecmp(mode, "on");
    }
    free(mode);
  } else if (!strcmp(name, "disabled") && element_in(node, "style")) {
    node->sheet_disabled = zx_truth(args[2]);
  } else if (element_in(node, "iframe") && token_in("sandbox srcdoc", name)) {
    write_attribute(r, node, name, args[2], 0);
    if (!strcmp(name, "srcdoc")) {
      frame_load(r, node, 1);
    }
  } else if (!strcmp(name, "currentTime") && element_in(node, "audio video")) {
    if (args[2].type != ZX_NUMBER || !isfinite(args[2].number)) {
      dom_exception(r, "TypeError", "invalid playback position");
    }
    node->media_time = fmax(0, args[2].number);
    ZxValue tracks = read_media(r, node, "textTracks");
    for (size_t i = 0; i < tracks.heap->length; i++) {
      update_active_cues(r, tracks.heap->items[i], node->media_time);
    }
  } else if (!strcmp(name, "ariaLabel")) {
    write_attribute(r, node, "aria-label", args[2], args[2].type == ZX_NULL);
  } else if (!strcmp(name, "innerText") && node->html.type == HTML_ELEMENT) {
    set_inner_text(r, node, args[2]);
  } else if (!strcmp(name, "outerHTML")) {
    insert_markup(r, node, NULL, args[2]);
  } else if (supports_handler(node, name)) {
    ZxValue callback = args[2].type == ZX_FUNCTION ? args[2] : zx_null();
    ZxValue store = window_handler(node, name) ? window_handler_store(node) : zx_void();
    if (store.type != ZX_OBJECT) {
      if (node->handlers.type == ZX_VOID) {
        node->handlers = zx_object(r, NULL, NULL, 0);
      }
      store = node->handlers;
      place_handler(r, node, zx_utf8(r, name + 2), callback.type == ZX_FUNCTION);
    }
    zx_set(r, store, args[1], callback);
  } else if (!strcmp(name, "returnValue") && element_in(node, "dialog")) {
    node->return_value = zx_text(r, args[2]);
  } else if (!strcmp(name, "selected") && element_in(node, "option")) {
    node->option_dirty = 1;
    set_option_state(node, zx_truth(args[2]));
  } else if (element_in(node, "select") &&
             token_in("value selectedIndex length", name)) {
    set_select(r, node, name, args[2]);
  } else if (element_in(node, "option") && token_in("label value", name)) {
    write_attribute(r, node, name, args[2], 0);
  } else if (element_in(node, "option") && !strcmp(name, "text")) {
    replace_content(r, node, zx_text(r, args[2]), 0);
  } else if (!strcmp(name, "checked") && element_in(node, "input")) {
    node->checked = zx_boolean(zx_truth(args[2]));
  } else if (!strcmp(name, "innerHTML") || !strcmp(name, "textContent") ||
             (token_in("data nodeValue", name) &&
              (node->html.type == HTML_TEXT || node->html.type == HTML_COMMENT)) ||
             (element_in(node, "script") && !strcmp(name, "text"))) {
    replace_content(r, node, args[2], !strcmp(name, "innerHTML"));
    if (!strcmp(name, "innerHTML")) {
      update_images(r, node);
    }
  } else if (!strcmp(name, "value") && element_in(node, "input textarea")) {
    ZxValue previous = control_value(r, node);
    set_control_value(r, node, args[2]);
    if (selectable_text(node) && !zx_same_value(previous, node->value)) {
      set_selection(r, node, SIZE_MAX, SIZE_MAX, zx_void());
    }
  } else if (element_in(node, "input textarea") &&
             token_in("selectionStart selectionEnd selectionDirection", name)) {
    write_selection(r, node, name, args[2]);
  } else {
    int boolean = 0;
    const char *attr = html_reflection_attribute(&node->html, name, &boolean);
    if (!attr && reflect_value(r, node, name, args[2])) {
      return zx_void();
    }
    if (!attr) {
      if (node->definition.type != ZX_FUNCTION &&
          read_node(r, node, name, args[1]).type != ZX_VOID) {
        zx_error("unsupported DOM assignment %s", name);
      }
      write_own(r, &node->self.heap->items[2], args[1], args[2]);
      return zx_void();
    }
    write_attribute(r, node, attr, boolean ? zx_utf8(r, "") : args[2],
                    boolean && !zx_truth(args[2]));
  }
  return result;
}

/* Share the same live document between property reads and the two existing
 * query builtins. Only programs touching document allocate a parser tree. */
static ZxValue document_call(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                             size_t count) {
  ZxValue state = fn.heap->items[0], document = state.heap->items[0];
  ZxValue *scope = &state.heap->items[HOST_SCOPE];
  if (document.type == ZX_OBJECT && scope->type == ZX_VOID) {
    /* The first script of a worker: before it, the program has not started. */
    *scope = field(r, document, "defaultView");
    init_classes(r, *scope);
  }
  if (document.type == ZX_VOID) {
    document = new_html_document(r)->self;
    state.heap->items[0] = document;
    create_window(r, unwrap(document), zx_void());
  }
  if (fn.heap->items[1].type == ZX_VOID) {
    return document;
  }
  if (count != 1) {
    zx_error("document lookup requires a string");
  }
  char *selector = zx_to_utf8(r, args[0]);
  ZxValue result = query(r, unwrap(document), selector, zx_truth(fn.heap->items[1]), 0);
  free(selector);
  return result;
}

static ZxValue rejection_event(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                               size_t count) {
  (void)fn;
  (void)count;
  int handled = zx_truth(args[1]);
  if (!handled && !zx_promise_notify_unhandled(args[0])) {
    return zx_void();
  }
  Node *doc = unwrap(host_state(r).heap->items[0]);
  ZxValue event = new_event(
      r, "PromiseRejectionEvent",
      zx_utf8(r, handled ? "rejectionhandled" : "unhandledrejection"), zx_void());
  put(r, event, "promise", args[0]);
  put(r, event, "reason", zx_promise_value(args[0]));
  put(r, event, "cancelable", zx_boolean(!handled));
  put(r, event, "isTrusted", zx_boolean(1));
  if (dispatch_event(r, doc->window, doc->window_listeners, event) && !handled) {
    zx_report_lost(r, zx_promise_value(args[0]), NULL, r->program.view < 0);
  }
  return zx_void();
}

static void queue_rejection(ZxRuntime *r, ZxValue promise, int handled) {
  ZxValue document = host_state(r).heap->items[0];
  if (document.type == ZX_VOID) {
    if (!handled) {
      zx_promise_rejection_default(r, promise);
    }
    return;
  }
  ZxValue pair[] = {promise, zx_boolean(handled)};
  document_task(r, document, zx_native_closure(r, rejection_event, NULL, 0),
                zx_array(r, pair, 2), 0, 0, 0);
}

/* Classify host constructors by entry point without looking up mutable
 * properties on a window or exposing HTML dependencies to the ZX core. */
static int html_constructor(ZxNative entry) {
  static const ZxNative constructors[] = {dom_parser,
                                          realm_array,
                                          mutation_constructor,
                                          abort_controller,
                                          websocket_constructor,
                                          vtt_cue,
                                          sanitizer,
                                          data_transfer,
                                          image_constructor,
                                          message_channel,
                                          form_data,
                                          search_params,
                                          option_constructor,
                                          response_constructor,
                                          worker_constructor,
                                          event_constructor,
                                          event_target,
                                          close_watcher,
                                          custom_construct,
                                          new_registry,
                                          canvas_constructor,
                                          illegal_constructor,
                                          new_node,
                                          element_constructor,
                                          url_constructor,
                                          blob_constructor,
                                          event_source,
                                          xml_serializer,
                                          new_memory,
                                          broadcast_channel,
                                          offline_context,
                                          audio_node};
  for (size_t i = 0; i < sizeof constructors / sizeof *constructors; i++) {
    if (entry == constructors[i]) {
      return 1;
    }
  }
  return 0;
}

/* Programs reach the document through the html.document import. With true they ask for
 * it only if the program shows a page: a command has a document, but no window. */
static ZxValue html_document(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                             size_t count) {
  (void)fn;
  if (count && zx_truth(args[0]) && r->program.view < 0) {
    return zx_void();
  }
  return zx_call(r, r->builtins[ZX_BUILTIN_DOCUMENT], NULL, 0);
}

void html_dom_install(ZxRuntime *r) {
  zx_register_native(r, "html.document", html_document);
  r->host_constructor = html_constructor;
  r->host_method = host_object_method;
  r->function_constructor = function_constructor;
  r->promise_rejection = queue_rejection;
  r->builtins[ZX_BUILTIN_DOM_PARSER] = zx_native_closure(r, dom_parser, NULL, 0);
  r->builtins[ZX_BUILTIN_PARSE_HTML_UNSAFE] =
      zx_native_closure(r, parse_html_unsafe, NULL, 0);
  ZxValue initial[] = {zx_void(),
                       zx_array(r, NULL, 0),
                       zx_number(0),
                       zx_number(monotonic_ms()),
                       zx_array(r, NULL, 0),
                       zx_array(r, NULL, 0),
                       zx_void(),
                       zx_array(r, NULL, 0)};
  ZxValue captured[] = {zx_array(r, initial, sizeof initial / sizeof *initial),
                        zx_void()};
  r->builtins[ZX_BUILTIN_DOCUMENT] = zx_native_closure(r, document_call, captured, 2);
  captured[1] = zx_boolean(0);
  r->builtins[ZX_BUILTIN_QUERY_SELECTOR] =
      zx_native_closure(r, document_call, captured, 2);
  captured[1] = zx_boolean(1);
  r->builtins[ZX_BUILTIN_ELEMENT_BY_ID] =
      zx_native_closure(r, document_call, captured, 2);
}
