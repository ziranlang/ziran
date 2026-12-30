#include "dom.h"
#include "internal.h"
#include "../../numeric_text.h"
#include "../css/syntax.h"
#include "../css/tree_selectors.h"
#include <ctype.h>
#include <float.h>
#include <libxml/tree.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

/* The HTML parser owns immutable strings and attributes. Each live DOM node
 * holds a traced reference to that storage, even after removal or adoption.
 * The first member also lets the HTML serializer follow the live tree. */
typedef struct Node Node;

typedef struct FormNames FormNames;

struct FormNames {
  FormNames *previous, *next;
  Node *form;
  ZxValue entries;
};

static void forget_form_names(FormNames *);

struct Node {
  HtmlNode html;
  FormNames *past_names;
  ZxValue policy, fullscreen, fragment_directive, window_listeners;
  ZxValue mutations, selection;
  ZxValue timeline, animations, css_animation, view_transition, fonts;
  double animation_time;
  int animation_queued, style_observed;
  double xpath_version;
  int printing, print_pending, mutation_pending, scroll_pending, selection_pending;
  unsigned char transient_activation, sticky_activation, load_phase;
  ZxValue cookies;
  double scroll_x, scroll_y;
  size_t style_slot, box_slot; /* in the open page */
  ZxValue canvas; /* Creating document before lazy canvas surface allocation. */
  ZxValue top_layer, previous_focus, return_value, toggle_event;
  int modal, popover_open, closing, opening;
  int selection_cleared, option_dirty;
  ZxValue self, storage, content, value, custom_error, collections;
  ZxValue attributes, attribute_map; /* their objects */
  ZxValue current_script, nonce, command_target, popover_target, files;
  unsigned track_state, track_generation;
  int hide_focus_ring;
  ZxValue dataset, handlers, checked, focus, stream, implementation;
  ZxValue window, frame, style, listeners;
  ZxValue session; /* the documents of a popup */
  ZxValue pdf;     /* the file that the document shows */
  ZxValue address, inherited_base, history, navigation, entries;
  ZxValue media, image_url, svg_values;
  ZxValue registry, definition, internals, states, form_value, node_classes;
  ZxValue shadow, shadow_host, associated_form, custom_validity, validity_state;
  ZxValue manual_slot, manual_nodes, assigned_nodes, slot_changes;
  unsigned char indeterminate;
  unsigned char shadow_clonable, delegates_focus, serializable, manual_slots;
  int shadow_closed, form_associated, custom_connected, custom_disabled, initializing;
  double image_density;
  int image_pending;
  double media_time, marquee_started, marquee_elapsed;
  int marquee_stopped;
  size_t index;
  int closed, unloading, isolated, plain_text, windows_1252, initial_blank,
      inherited_standards;
  int writing_script;
  int script_started, force_async, separate_group, opaque_origin, is_popup;
  int sheet_disabled, require_corp;
  ZxValue linked_css, sheet, adopted;
  HtmlDocument *attr_store;
  int clicking, resetting, submitting, design_mode;
  size_t selection_start, selection_end;
  int selection_direction;
  Node *last, *previous;
  char *name, *data;
  char *uri, *prefix, *mime;
  char *is; /* The name of a customized element that has no such attribute. */
  int xml, cdata, class_number;
  ZxValue detached_document;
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
  if (node->past_names) {
    mark(node->past_names->entries);
  }
  mark(node->policy);
  mark(node->fragment_directive);
  mark(node->fullscreen);
  mark(node->window_listeners);
  mark(node->mutations);
  mark(node->selection);
  mark(node->timeline);
  mark(node->animations);
  mark(node->css_animation);
  mark(node->view_transition);
  mark(node->fonts);
  mark(node->cookies);
  mark(node->top_layer);
  mark(node->previous_focus);
  mark(node->return_value);
  mark(node->toggle_event);
  mark(node->window);
  mark(node->address);
  mark(node->session);
  mark(node->pdf);
  mark(node->inherited_base);
  mark(node->history);
  mark(node->navigation);
  mark(node->entries);
  mark(node->linked_css);
  mark(node->adopted);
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
  mark(node->manual_slot);
  mark(node->manual_nodes);
  mark(node->assigned_nodes);
  mark(node->slot_changes);
  mark(node->associated_form);
  mark(node->custom_validity);
  mark(node->validity_state);
  mark(node->image_url);
  mark(node->svg_values);
  mark(node->frame);
  mark(node->style);
  mark(node->canvas);
  mark(node->listeners);
  mark(node->storage);
  mark(node->content);
  mark(node->value);
  mark(node->custom_error);
  mark(node->collections);
  mark(node->attributes);
  mark(node->attribute_map);
  mark(node->current_script);
  mark(node->dataset);
  mark(node->handlers);
  mark(node->checked);
  mark(node->files);
  mark(node->nonce);
  mark(node->command_target);
  mark(node->popover_target);
  mark(node->focus);
  mark(node->stream);
  mark(node->implementation);
  mark(node->detached_document);
  mark(handle(parent(node)));
  mark(handle(first(node)));
  mark(handle(next(node)));
}

static void free_node(void *data) {
  Node *node = data;
  if (node->past_names) {
    forget_form_names(node->past_names);
  }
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
static int element_in(Node *, const char *);
static void detach_overlays(Node *, Node *);
static void remove_overlay(Node *, Node *);
static void mutation_attribute(ZxRuntime *, Node *, const char *, ZxValue, ZxValue);
static void mutation_children(ZxRuntime *, Node *, Node *, int, Node *, Node *);
static void changes_begin(ZxRuntime *, Node *);
static void ranges_child(ZxRuntime *r, Node *, int);
static void ranges_text(ZxRuntime *r, Node *, size_t, size_t, size_t, Node *);
static void ranges_join(ZxRuntime *r, Node *, Node *, size_t);
static void iterators_leave(Node *);
static void changes_end(ZxRuntime *);

/* Counts the changes of all trees, so that a list knows when to read its own again. */
static _Thread_local double tree_version;

/* Only detached roots need to remember their document. */
static ZxValue tree_document(Node *node) {
  while (parent(node) || node->shadow_host.type == ZX_USERDATA) {
    node = parent(node) ? parent(node) : unwrap(node->shadow_host);
  }
  return node->html.type == HTML_DOCUMENT ? node->self : node->detached_document;
}

/* Keep each tree's focused element retargeted to its own shadow host. */
static Node *tree_root(Node *);

static Node *focus_leaf(Node *root) {
  Node *node = zx_userdata_data(root->focus, &node_class);
  while (node && node->shadow.type == ZX_USERDATA &&
         unwrap(node->shadow)->focus.type == ZX_USERDATA) {
    node = unwrap(unwrap(node->shadow)->focus);
  }
  return node;
}

static void clear_tree_focus(Node *root) {
  while (root->shadow_host.type == ZX_USERDATA) {
    root = tree_root(unwrap(root->shadow_host));
  }
  while (root && root->focus.type == ZX_USERDATA) {
    Node *node = unwrap(root->focus);
    root->focus = zx_void();
    root = zx_userdata_data(node->shadow, &node_class);
  }
}

static void detach(ZxRuntime *r, Node *node) {
  Node *owner = parent(node), *after = next(node), *before = node->previous;
  if (!owner) {
    return;
  }
  Node *root = owner;
  while (parent(root)) {
    root = parent(root);
  }
  node->detached_document = tree_document(root);
  ranges_child(r, node, -1);
  iterators_leave(node);
  options_changed(owner, node);
  detach_overlays(root, node);
  for (Node *p = zx_userdata_data(root->focus, &node_class); p; p = parent(p)) {
    if (p == node) {
      clear_tree_focus(root);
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

/* Whether NODE is in the tree of ROOT, also through shadow roots. */
static int shadow_includes(Node *root, Node *node) {
  while (node && node != root) {
    node = parent_or_host(node);
  }
  return node != NULL;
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
  node->detached_document = zx_void();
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

typedef enum { DESCENDANT_TEXT, OPTION_TEXT, CHILD_TEXT } TextScope;

static Node *next_text_node(Node *root, Node *node, TextScope scope) {
  if (scope == CHILD_TEXT) {
    return next(node);
  }
  if (scope == OPTION_TEXT && node->html.type == HTML_ELEMENT &&
      (node->html.ns == HTML_NS_HTML || node->html.ns == HTML_NS_SVG) &&
      !strcmp(node->html.name, "script")) {
    return after_subtree(root, node);
  }
  return following(root, node);
}

/* Whether a node is one of the classes under CharacterData. */
static int has_data(Node *node) {
  return node->html.type == HTML_TEXT || node->html.type == HTML_COMMENT ||
         node->html.type == HTML_PROCESSING_INSTRUCTION;
}

static ZxValue descendant_text(ZxRuntime *r, Node *root, TextScope scope) {
  if (has_data(root)) {
    return zx_utf8_bytes(r, root->html.data, root->html.data_length);
  }
  size_t length = 0;
  for (Node *node = first(root); node; node = next_text_node(root, node, scope)) {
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
  for (Node *node = first(root); node; node = next_text_node(root, node, scope)) {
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
  return descendant_text(r, root, DESCENDANT_TEXT);
}

static void push(ZxRuntime *, ZxValue, ZxValue);
static void custom_tree(ZxRuntime *, Node *, int);

static Node *xml_fragment(ZxRuntime *, Node *, ZxValue);

/* Scripts that come from innerHTML and its like never run. */
static Node *idle_scripts(Node *root) {
  for (Node *n = root; n; n = following(root, n)) {
    n->script_started |= element_in(n, "script");
  }
  return root;
}

/* Puts CHILD, or everything in a fragment, in place of what NODE has. */
static void replace_children(ZxRuntime *r, Node *node, Node *child) {
  ZxValue removed = zx_array(r, NULL, 0);
  changes_begin(r, node);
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
  changes_end(r);
  ZxRoots roots = {r->roots, &removed, 1};
  r->roots = &roots;
  for (size_t i = 0; i < removed.heap->length; i++) {
    custom_tree(r, unwrap(removed.heap->items[i]), 0);
  }
  r->roots = roots.parent;
}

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
    child = idle_scripts(import_tree(r, parsed));
    if (node->html.template_content) {
      node = unwrap(node->content);
    }
  } else if (has_data(node)) {
    free(node->data);
    node->data = zx_to_utf8_bytes(r, value, &node->html.data_length);
    node->html.data = node->data;
    return;
  } else if (value.type != ZX_STRING || value.heap->length) {
    child = text_node(r, value);
  }
  replace_children(r, node, child);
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

static void push(ZxRuntime *r, ZxValue array, ZxValue value) {
  zx_set(r, array, zx_number((double)array.heap->length), value);
}

static _Noreturn void dom_exception(ZxRuntime *, const char *, const char *);
static _Noreturn void throw_dom_exception(ZxRuntime *, const char *, const char *);
#include "dom_query.h"

static Node *element_named(ZxRuntime *r, ZxValue value, int html) {
  Node *node = allocate_node(r, HTML_ELEMENT);
  node->name = zx_to_utf8(r, value);
  if (!html && xmlValidateName(BAD_CAST node->name, 0)) {
    dom_exception(r, "InvalidCharacterError", "invalid qualified element name");
  }
  if (!*node->name || strpbrk(node->name, " \t\n\r\f/>") != NULL) {
    zx_error("invalid element name");
  }
  if (html) {
    for (char *c = node->name; *c; c++) {
      *c = (char)tolower((unsigned char)*c);
    }
  }
  node->html.name = node->name;
  /* Parser-created scripts start with force async unset. */
  node->force_async = html && !strcmp(node->name, "script");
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

/* An element NAME of the namespace SPACE, or of none. */
static Node *element_in_space(ZxRuntime *r, ZxValue space, ZxValue name) {
  Node *node = element_named(r, name, 0);
  if (space.type != ZX_NULL && space.type != ZX_VOID) {
    node->uri = zx_to_utf8(r, space);
    if (!*node->uri) {
      free(node->uri);
      node->uri = NULL;
    }
  }
  if (xmlValidateQName(BAD_CAST node->name, 0)) {
    dom_exception(r, "NamespaceError", "invalid namespace prefix");
  }
  char *colon = strchr(node->name, ':');
  if (colon) {
    node->prefix = strndup(node->name, (size_t)(colon - node->name));
    if (!node->prefix) {
      zx_error("out of memory");
    }
    memmove(node->name, colon + 1, strlen(colon + 1) + 1);
  }
  int xmlns = !strcmp(node->prefix ? node->prefix : node->name, "xmlns");
  if ((node->prefix && !node->uri) ||
      (node->prefix && !strcmp(node->prefix, "xml") &&
       strcmp(node->uri, "http://www.w3.org/XML/1998/namespace")) ||
      xmlns != (node->uri && !strcmp(node->uri, "http://www.w3.org/2000/xmlns/"))) {
    dom_exception(r, "NamespaceError", "invalid element namespace");
  }
  if (node->uri && !strcmp(node->uri, "http://www.w3.org/2000/svg")) {
    node->html.ns = HTML_NS_SVG;
  } else if (node->uri && !strcmp(node->uri, "http://www.w3.org/1998/Math/MathML")) {
    node->html.ns = HTML_NS_MATH;
  } else if (!node->uri || strcmp(node->uri, "http://www.w3.org/1999/xhtml")) {
    node->xml = 1;
  } else {
    node->force_async = !strcmp(node->name, "script");
  }
  return node;
}

/* The members of the host are ASCII. Keep the spelling on the stack, including when a
 * property getter or method raises an exception. */
static void member_name(ZxValue key, char name[64]) {
  if (zx_is_symbol(key)) {
    strcpy(name, "[symbol]"); /* No member of the host has one. */
    return;
  }
  if (key.type != ZX_STRING) {
    zx_error("a member name must be a string");
  }
  for (size_t i = 0; i < key.heap->length; i++) {
    unsigned c = key.heap->text[i];
    if (!c || c > 127 || i == 63) {
      strcpy(name, "[other]"); /* nor one like this */
      return;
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
static void handler_attribute(ZxRuntime *, Node *, const char *);
#include "dom_attributes.h"
#include "dom_xml.h"
#include "dom_markup.h"
#include "dom_controls.h"

static ZxValue make_exception(ZxRuntime *, ZxValue, ZxValue);

/* A DOM syntax exception differs from an ECMAScript SyntaxError. */
static _Noreturn void throw_dom_exception(ZxRuntime *r, const char *name,
                                          const char *message) {
  zx_throw(r, make_exception(r, zx_utf8(r, message), zx_utf8(r, name)));
}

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
  return make_exception(r, text, zx_utf8(r, name));
}

static _Noreturn void dom_exception(ZxRuntime *r, const char *name,
                                    const char *message) {
  zx_throw(r, dom_error(r, name, message));
}

static void navigate_fragment(ZxRuntime *, Node *, ZxValue, int);

static Node *document_type(Node *document) {
  Node *node = first(document);
  while (node && node->html.type != HTML_DOCTYPE) {
    node = node->html.type == HTML_ELEMENT ? NULL : next(node);
  }
  return node;
}

/* Whether a page is laid out by the standard and not as old pages were. */
static int standard_document(Node *document) {
  if (document->inherited_standards) {
    return 1;
  }
  Node *type = document_type(document);
  return type && type->html.name && !strcasecmp(type->html.name, "html");
}

static Node *clone_tree(ZxRuntime *, Node *, int);
#include "dom_editing.h"
#include "dom_tasks.h"
#include "dom_mutations.h"
static void javascript_navigation(ZxRuntime *, Node *, ZxValue);
static void hyperlink_audit(ZxRuntime *, Node *);
#include "dom_url.h"
#include "dom_events.h"
#include "dom_overlays.h"

static void queue_select_event(ZxRuntime *r, Node *node) {
  ZxValue event = new_event(r, "Event", "select");
  set_part(r, event, "bubbles", zx_boolean(1));
  queue_event(r, node->self, event);
}

#include "dom_raster.h"
#include "dom_style.h"
static ZxValue new_event(ZxRuntime *, const char *, const char *);
#include "dom_marquee.h"
#include "dom_layout.h"
#include "dom_webidl.h"
#include "dom_style_objects.h"
#include "dom_exception.h"
#include "dom_geometry.h"
#include "dom_inner_text.h"
#include "dom_css_text.h"
#include "dom_style_sheets.h"
#include "dom_canvas.h"
#include "dom_pdf.h"
#include "dom_cookies.h"
#include "dom_history.h"
#include "dom_messages.h"
#include "dom_stream.h"
#include "dom_blob.h"
#include "dom_form_data.h"
#include "dom_custom.h"
#include "dom_transfer.h"
#include "dom_locks.h"
#include "dom_navigator.h"
#include "dom_network.h"
#include "dom_workers.h"
#include "dom_audio_worklet.h"
#include "dom_media.h"
#include "dom_capture.h"
#include "dom_image.h"
#include "dom_sanitize.h"
#include "dom_html_stream.h"
#include "dom_frames.h"
#include "dom_track_load.h"
#include "dom_player.h"
#include "dom_wave.h"
#include "dom_live_audio.h"
#include "dom_socket.h"
#include "dom_presentation.h"
#include "dom_node_classes.h"
#include "dom_tree.h"
#include "dom_text.h"
#include "dom_attribute_nodes.h"
#include "dom_xpath.h"
#include "dom_walker.h"
#include "dom_selection.h"
#include "dom_document.h"
#include "dom_window_members.h"
#include "dom_highlight.h"
#include "dom_codec.h"
#include "dom_media_codecs.h"
#include "dom_gpu_errors.h"
#include "dom_gpu.h"
#include "dom_window.h"
#include "dom_microdata.h"
#include "dom_user_input.h"

/* A clone copies the content attribute state, not live control state. Text
 * and name storage is duplicated so later edits cannot alias the original. */
static Node *clone_tree(ZxRuntime *r, Node *source, int deep) {
  Node *copy = allocate_node(r, source->html.type);
  copy->storage = source->storage;
  copy->xml = source->xml;
  copy->cdata = source->cdata;
  copy->detached_document = tree_document(source);
  copy->uri = source->uri ? strdup(source->uri) : NULL;
  copy->prefix = source->prefix ? strdup(source->prefix) : NULL;
  if ((source->prefix && !copy->prefix) || (source->uri && !copy->uri)) {
    zx_error("out of memory");
  }
  copy->html.is = copy->is = source->is ? strdup(source->is) : NULL;
  copy->script_started = source->script_started;
  /* The texts of a parsed node belong to its storage, which the copy keeps too. */
  copy->html.name = source->html.name;
  copy->html.ns = source->html.ns;
  if (element_in(source, "canvas")) {
    copy->canvas = canvas_document(r, source);
  }
  copy->force_async = !copy->xml && element_in(copy, "script");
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
    if (source->attributes.type != ZX_VOID) {
      list_state(attr_of(r, copy, a->name))[ATTR_SPACE] =
          list_state(attr_of(r, source, a->name))[ATTR_SPACE];
    }
  }
  copy->nonce = source->nonce;
  if (deep) {
    for (Node *child = first(source); child; child = next(child)) {
      append(r, copy, clone_tree(r, child, 1));
    }
  }
  if (source->shadow.type == ZX_USERDATA && unwrap(source->shadow)->shadow_clonable) {
    Node *original = unwrap(source->shadow);
    Node *root = clone_tree(r, original, 0);
    for (Node *child = first(original); child; child = next(child)) {
      append(r, root, clone_tree(r, child, deep));
    }
    root->shadow_host = copy->self;
    root->shadow_clonable = 1;
    root->delegates_focus = original->delegates_focus;
    root->serializable = original->serializable;
    root->manual_slots = original->manual_slots;
    root->registry = original->registry;
    copy->shadow_closed = source->shadow_closed;
    copy->shadow = root->self;
    distribute_tree(r, root);
  }
  if (source->html.template_content) {
    Node *content = deep ? clone_tree(r, unwrap(source->content), 1)
                         : allocate_node(r, HTML_DOCUMENT_FRAGMENT);
    copy->content = content->self;
    copy->html.template_content = &content->html;
  }
  if (copy->registry.type == ZX_VOID && source->html.type == HTML_ELEMENT &&
      custom_registry(source).type == ZX_USERDATA) {
    copy->registry = custom_registry(source);
  }
  return copy;
}

static ZxValue node_method(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                           size_t count) {
  Node *node = unwrap(fn.heap->items[0]);
  char method[64];
  member_name(fn.heap->items[1], method);
  ZxValue result = zx_void();
  if (!strcmp(method, "getSVGDocument")) {
    ZxValue window = element_in(node, "iframe") ? frame_window(r, node) : node->content;
    Node *doc = window.type == ZX_USERDATA ? unwrap(node->content) : NULL;
    return doc && !doc->isolated && doc->mime && !strcmp(doc->mime, "image/svg+xml")
               ? doc->self
               : zx_null();
  }
  if (token_in("evaluate createExpression createNSResolver", method)) {
    return xpath_method(r, method, args, count);
  }
  if (!strcmp(method, "createElementNS")) {
    if (count < 2) {
      dom_exception(r, "TypeError", "createElementNS needs a namespace and name");
    }
    Node *child = element_in_space(r, args[0], args[1]);
    child->detached_document = node->self;
    canvas_origin(child, node);
    return child->self;
  }
  if (token_in("attachInternals attachShadow moveBefore createElement", method)) {
    return custom_method(r, node, method, args, count);
  }
  if (token_in(HTML_CONTENT_METHODS " " HTML_SIBLING_METHODS, method)) {
    enum HtmlPlacement where = html_placement(method);
    int safe = !strstr(method, "Unsafe");
    if (!strncmp(method, "stream", 6)) {
      return html_stream(r, node, safe, count ? args[0] : zx_void(), where);
    }
    set_html(r, node, args, count, safe, where);
    return zx_void();
  }
  if (!strcmp(method, "createDocumentFragment")) {
    Node *fragment = allocate_node(r, HTML_DOCUMENT_FRAGMENT);
    fragment->detached_document = node->self;
    return fragment->self;
  }
  if (!strcmp(method, "getSelection")) {
    return document_selection(r, node);
  }
  if (!strcmp(method, "createRange")) {
    return create_range(r, node);
  }
  if (node->html.type == HTML_DOCUMENT &&
      token_in("open close write writeln", method)) {
    return document_stream(r, node, method, args, count);
  }
  if (!strcmp(method, "focus") || !strcmp(method, "blur")) {
    int focus = !strcmp(method, "focus");
    int prevent = focus && count && args[0].type == ZX_OBJECT &&
                  zx_truth(field(r, args[0], "preventScroll"));
    Node *root = tree_root(node);
    int already = zx_same_value(root->focus, node->self);
    ZxValue visible = focus && count && args[0].type == ZX_OBJECT
                          ? field(r, args[0], "focusVisible")
                          : zx_void();
    focus_with_ring(r, node, focus, visible.type == ZX_VOID || zx_truth(visible));
    if (focus && !prevent && !already && zx_same_value(root->focus, node->self)) {
      ZxValue options = zx_object(r, NULL, NULL, 0);
      put(r, options, "block", zx_utf8(r, "center"));
      put(r, options, "inline", zx_utf8(r, "center"));
      scroll_into_view(r, node, &options, 1);
    }
  } else if (!strcmp(method, "click")) {
    activate(r, node);
  } else if (!strcmp(method, "insertAdjacentHTML")) {
    if (count != 2) {
      zx_error("insertAdjacentHTML requires a position and markup");
    }
    char position[64];
    member_name(args[0], position);
    insert_markup(r, node, position, args[1]);
  } else if (!strcmp(method, "cloneNode")) {
    if (node->shadow_host.type == ZX_USERDATA) {
      dom_exception(r, "NotSupportedError", "Cannot clone a shadow root directly");
    }
    Node *copy = clone_tree(r, node, count && zx_truth(args[0]));
    /* The parts of a template become custom elements where they are inserted. */
    copy->registry = custom_registry(node);
    custom_tree(r, copy, 0);
    return copy->self;
  } else if (count != 1) {
    zx_error("DOM method requires one argument");
  } else if (!strcmp(method, "createEvent")) {
    return create_event(r, args[0]);
  } else if (!strcmp(method, "createTextNode")) {
    result = text_node(r, args[0])->self;
    unwrap(result)->detached_document = node->self;
  } else if (!strcmp(method, "createComment")) {
    result = data_node(r, HTML_COMMENT, zx_text(r, args[0]))->self;
    unwrap(result)->detached_document = node->self;
  } else {
    char *text = zx_to_utf8(r, args[0]);
    if (!strcmp(method, "matches")) {
      result = zx_boolean(closest(r, node, text, 0) != NULL);
    } else if (!strcmp(method, "closest")) {
      result = handle(closest(r, node, text, 1));
    } else {
      result = query(r, node, text, !strcmp(method, "querySelectorAll"));
    }
    free(text);
  }
  return result;
}

static ZxValue method(ZxRuntime *r, Node *node, ZxValue key) {
  ZxValue captures[] = {node->self, key};
  return zx_native_closure(r, node_method, captures, 2);
}

static ZxValue read_document(ZxRuntime *, Node *, const char *);
static ZxValue attributes_of(ZxRuntime *, Node *);
static int aria_attribute(const char *, char[64]);
static ZxValue text_or_null(ZxRuntime *, const char *);
static ZxValue whole_text(ZxRuntime *, Node *);

#include "dom_input_date.h"

static ZxValue read_node(ZxRuntime *r, Node *node, const char *name, ZxValue key) {
  if (node->html.type == HTML_ELEMENT && node->html.ns == HTML_NS_SVG) {
    ZxValue value = svg_attribute_value(r, node, name);
    if (value.type != ZX_VOID) {
      return value;
    }
  }
  if (node->html.type == HTML_DOCUMENT || node->shadow_host.type == ZX_USERDATA) {
    if (!strcmp(name, "styleSheets")) {
      return list_of(r, node, SHEET_LIST, CHILD_NODES, zx_utf8(r, name), zx_void());
    }
    if (!strcmp(name, "adoptedStyleSheets")) {
      return adopted_sheets(r, node);
    }
  }
  if (!strcmp(name, "customElementRegistry")) {
    return custom_registry(node);
  }
  if ((node->html.type == HTML_DOCUMENT || node->shadow_host.type == ZX_USERDATA) &&
      token_in("elementFromPoint elementsFromPoint", name)) {
    ZxValue pair[] = {node->self, zx_boolean(!strcmp(name, "elementsFromPoint"))};
    return zx_native_closure(r, geometry_method, pair, 2);
  }
  if (!strcmp(name, "ownerDocument")) {
    if (node->html.type == HTML_DOCUMENT) {
      return zx_null();
    }
    ZxValue doc = tree_document(node);
    return doc.type == ZX_USERDATA ? doc : host_state(r).heap->items[0];
  }
  if (!strcmp(name, "shadowRoot")) {
    return !node->shadow_closed && node->shadow.type == ZX_USERDATA ? node->shadow
                                                                    : zx_null();
  }
  if ((node->shadow_host.type == ZX_USERDATA && token_in(HTML_CONTENT_METHODS, name)) ||
      (has_data(node) && token_in(HTML_SIBLING_METHODS, name))) {
    return method(r, node, key);
  }
  if (slottable(node) && !strcmp(name, "assignedSlot")) {
    Node *host = parent(node);
    return handle(host && !host->shadow_closed ? assigned_slot(node) : NULL);
  }
  if (node->shadow_host.type == ZX_USERDATA) {
    if (!strcmp(name, "host")) {
      return node->shadow_host;
    }
    if (!strcmp(name, "mode")) {
      return zx_utf8(r, unwrap(node->shadow_host)->shadow_closed ? "closed" : "open");
    }
    if (!strcmp(name, "clonable")) {
      return zx_boolean(node->shadow_clonable);
    }
    if (!strcmp(name, "delegatesFocus")) {
      return zx_boolean(node->delegates_focus);
    }
    if (!strcmp(name, "serializable")) {
      return zx_boolean(node->serializable);
    }
    if (!strcmp(name, "slotAssignment")) {
      return zx_utf8(r, node->manual_slots ? "manual" : "named");
    }
    if (!strcmp(name, "activeElement")) {
      return node->focus.type == ZX_USERDATA ? node->focus : zx_null();
    }
    if (!strcmp(name, "onslotchange")) {
      return node_handler(r, node, name);
    }
  }
  if (token_in("attachInternals attachShadow moveBefore", name)) {
    return method(r, node, key);
  }
  if (element_in(node, "canvas") && token_in("getContext width height toDataURL toBlob "
                                             "transferControlToOffscreen captureStream",
                                             name)) {
    return canvas_node_read(r, node, name, key);
  }
  if (token_in("addEventListener removeEventListener dispatchEvent", name)) {
    return listener_method(r, node->self, name);
  }
  if (token_in("cloneNode closest matches querySelector querySelectorAll", name)) {
    return method(r, node, key);
  }
  HtmlNode *html = &node->html;
  if (!strcmp(name, "baseURI")) {
    return document_base(r, tree_root(node));
  }
  if (html->type == HTML_DOCUMENT) {
    if (token_in("evaluate createExpression createNSResolver", name)) {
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
    if (supports_handler(node, name)) {
      return node_handler(r, node, name);
    }
    if (token_in("hidden visibilityState", name)) {
      int hidden = node->window.type == ZX_VOID || node->closed ||
                   zx_truth(host_state(r).heap->items[HOST_HIDDEN]);
      return !strcmp(name, "hidden") ? zx_boolean(hidden)
                                     : zx_utf8(r, hidden ? "hidden" : "visible");
    }
    if (token_in("createEvent createDocumentFragment createRange getSelection open "
                 "close write writeln",
                 name)) {
      return method(r, node, key);
    }
    if (!strcmp(name, "defaultView")) {
      return node->window.type == ZX_VOID ? zx_null() : node->window;
    }
    ZxValue own = read_document(r, node, name);
    if (own.type != ZX_VOID) {
      return own;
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
    if (!strcmp(name, "exitPictureInPicture")) {
      return zx_native_closure(r, picture_in_picture_action, &node->self, 1);
    }
    if (!strcmp(name, "exitFullscreen")) {
      return zx_native_closure(r, fullscreen_action, &node->self, 1);
    }
    if (!strcmp(name, "cookie")) {
      return document_cookies(r, node, NULL);
    }
    if (token_in("caretPositionFromPoint caretRangeFromPoint", name)) {
      ZxValue pair[] = {node->self, zx_boolean(!strcmp(name, "caretRangeFromPoint"))};
      return zx_native_closure(r, caret_from_point, pair, 2);
    }

    static const struct {
      const char *name;
      CollectionKind kind;
    } collections[] = {
        {"all", ALL_ELEMENTS}, {"embeds", EMBEDS},   {"plugins", EMBEDS},
        {"forms", FORMS},      {"images", IMAGES},   {"links", LINKS},
        {"scripts", SCRIPTS},  {"anchors", ANCHORS}, {"applets", APPLETS}};

    for (size_t i = 0; i < sizeof collections / sizeof *collections; i++) {
      if (!strcmp(name, collections[i].name)) {
        return collection(r, node, collections[i].kind);
      }
    }
    if (!strcmp(name, "activeElement")) {
      if (node->focus.type == ZX_USERDATA) {
        return node->focus;
      }
      ZxValue body = find_element(node, "body", 0);
      return body.type == ZX_NULL ? find_element(node, "html", 0) : body;
    }
    if (!strcmp(name, "readyState")) {
      return zx_utf8(r, node->stream.type == ZX_STRING || node->load_phase == 1
                            ? "loading"
                        : node->load_phase == 2 ? "interactive"
                                                : "complete");
    }
    if (!strcmp(name, "characterSet") || !strcmp(name, "charset") ||
        !strcmp(name, "inputEncoding")) {
      return zx_utf8(r, node->windows_1252 ? "windows-1252" : "UTF-8");
    }
    if (!strcmp(name, "doctype")) {
      return handle(document_type(node));
    }
    if (!strcmp(name, "compatMode")) {
      return zx_utf8(r, standard_document(node) ? "CSS1Compat" : "BackCompat");
    }
    if (!strcmp(name, "contentType")) {
      return zx_utf8(r, node->pdf.type == ZX_USERDATA ? "application/pdf"
                        : node->mime                  ? node->mime
                        : node->plain_text            ? "text/plain"
                                                      : "text/html");
    }
    if (!strcmp(name, "createElementNS") || !strcmp(name, "createElement") ||
        token_in("createTextNode createComment", name)) {
      return method(r, node, key);
    }
    if (!strcmp(name, "body") || !strcmp(name, "head")) {
      return find_element(node, name, 0);
    }
  }
  if (html->type == HTML_DOCTYPE && token_in("name publicId systemId", name)) {
    const char *text = !strcmp(name, "name")       ? html->name
                       : !strcmp(name, "publicId") ? html->public_id
                                                   : html->system_id;
    return zx_utf8(r, text ? text : "");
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
  if (!strcmp(name, "childElementCount")) {
    return zx_number(
        (double)list_items(r, collection(r, node, CHILD_ELEMENTS)).heap->length);
  }
  if (token_in("childNodes children", name)) {
    return collection(r, node,
                      !strcmp(name, "children") ? CHILD_ELEMENTS : CHILD_NODES);
  }
  if (!strcmp(name, "nodeType")) {
    return zx_number(node_number(node));
  }
  int text = has_data(node);
  if (!strcmp(name, "nodeValue") || (text && !strcmp(name, "data"))) {
    return text ? text_content(r, node) : zx_null();
  }
  if (html->type == HTML_PROCESSING_INSTRUCTION && !strcmp(name, "target")) {
    return zx_utf8(r, html->name ? html->name : "");
  }
  if (html->type == HTML_TEXT && !strcmp(name, "wholeText")) {
    return whole_text(r, node);
  }
  if (text && !strcmp(name, "length")) {
    return zx_number((double)text_content(r, node).heap->length);
  }
  if (!strcmp(name, "nodeName") && html->type != HTML_ELEMENT) {
    return zx_utf8(r, node->cdata                            ? "#cdata-section"
                      : html->type == HTML_TEXT              ? "#text"
                      : html->type == HTML_COMMENT           ? "#comment"
                      : html->type == HTML_DOCUMENT          ? "#document"
                      : html->type == HTML_DOCUMENT_FRAGMENT ? "#document-fragment"
                                                             : html->name);
  }
  if (html->type == HTML_ELEMENT && !strcmp(name, "nonce")) {
    if (node->nonce.type == ZX_STRING) {
      return node->nonce;
    }
    const char *nonce = attribute(node, "nonce");
    return zx_utf8(r, nonce ? nonce : "");
  }
  if (!strcmp(name, "async") && element_in(node, "script")) {
    return zx_boolean(node->force_async || attribute(node, "async") != NULL);
  }
  if (!strcmp(name, "text") && element_in(node, "script title")) {
    return descendant_text(r, node, CHILD_TEXT);
  }
  if (!strcmp(name, "textContent") ||
      (!strcmp(name, "text") && element_in(node, "a"))) {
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
    if (element_in(node, "video") && !strcmp(name, "requestPictureInPicture")) {
      return zx_native_closure(r, picture_in_picture_action, &node->self, 1);
    }
    if (!strcmp(name, "requestFullscreen")) {
      return zx_native_closure(r, fullscreen_action, &node->self, 1);
    }
    if (!strcmp(name, "getBoundingClientRect")) {
      return zx_native_closure(r, geometry_method, &node->self, 1);
    }
    if (token_in("innerText outerText", name)) {
      return inner_text(r, node);
    }
    if (!strcmp(name, "prefix")) {
      return text_or_null(r, node->prefix);
    }
    if (!strcmp(name, "currentCSSZoom")) {
      double zoom = 1;
      for (Node *p = node; p && p->html.type == HTML_ELEMENT; p = parent(p)) {
        char value[CSS_VALUE];
        page_open(); /* The styles may have changed. */
        computed_text(r, p, NULL, "zoom", value);
        page_close();
        double own = strtod(value, NULL);
        zoom *= own > 0 ? own / (strchr(value, '%') ? 100 : 1) : 1;
      }
      return zx_number(zoom);
    }
    ZxValue overlay = read_overlay(r, node, name);
    if (overlay.type != ZX_VOID) {
      return overlay;
    }
    if (token_in(HTML_CONTENT_METHODS " " HTML_SIBLING_METHODS, name)) {
      return method(r, node, key);
    }
    if (element_in(node, "form") && token_in("requestSubmit submit", name)) {
      ZxValue pair[] = {node->self, zx_boolean(!strcmp(name, "submit"))};
      return zx_native_closure(r, request_submit, pair, 2);
    }
    if (element_in(node, "marquee") && token_in("start stop", name)) {
      ZxValue pair[] = {node->self, zx_boolean(!strcmp(name, "start"))};
      return zx_native_closure(r, marquee_switch, pair, 2);
    }
    if (element_in(node, "input select") && !strcmp(name, "showPicker")) {
      return zx_native_closure(r, show_picker, &node->self, 1);
    }
    if (element_in(node, "input") && !strcmp(name, "valueAsDate")) {
      return input_date(r, node);
    }
    if (element_in(node, "input textarea") &&
        token_in("selectionStart selectionEnd selectionDirection select "
                 "setSelectionRange setRangeText stepUp stepDown",
                 name)) {
      return read_editing(r, node, name, key);
    }
    if (!strcmp(name, "loading") && element_in(node, "iframe img")) {
      const char *mode = attribute(node, "loading");
      if (!mode || (strcasecmp(mode, "lazy") && strcasecmp(mode, "eager"))) {
        return zx_utf8(r, "auto");
      }
    }
    if (element_in(node, "img") &&
        token_in(
            "decode x y width height naturalWidth naturalHeight currentSrc complete",
            name)) {
      return read_image(r, node, name);
    }
    if ((element_in(node, "audio video") && token_in("srcObject play pause", name)) ||
        (element_in(node, "video") &&
         token_in("videoWidth videoHeight requestVideoFrameCallback "
                  "cancelVideoFrameCallback getVideoPlaybackQuality",
                  name))) {
      return video_read(r, node, name);
    }
    if (element_in(node, "audio video") &&
        token_in(
            "currentTime buffered seekable played audioTracks videoTracks "
            "textTracks addTextTrack networkState readyState duration currentSrc "
            "paused load canPlayType fastSeek getStartDate error seeking ended volume "
            "muted preservesPitch "
            "playbackRate defaultPlaybackRate remote disableRemotePlayback",
            name)) {
      return read_media(r, node, name);
    }
    if (element_in(node, "track") && !strcmp(name, "readyState")) {
      return zx_number(node->track_state);
    }
    if (element_in(node, "track") && !strcmp(name, "track")) {
      return element_track(r, node);
    }
    if (element_in(node, "form") && !strcmp(name, "encoding")) {
      return zx_utf8(r, html_reflected_property(html, "enctype").text);
    }
    if (element_in(node, "input") && !strcmp(name, "files")) {
      if (strcmp(input_type(node), "file")) {
        return zx_null();
      }
      if (node->files.type == ZX_VOID) {
        ZxValue fields = active_document(r)->window.heap->items[0].heap->items[1];
        ZxValue captures[] = {zx_array(r, NULL, 0), fields, own_fields(r)};
        ZxValue access = zx_native_closure(r, transfer_access, captures, 3);
        node->files = zx_userdata(r, &file_list_class, NULL, access);
        link_parent(r, node->files, class_prototype(r, fields, "FileList"));
      }
      return node->files;
    }
    if (element_in(node, "object") && token_in("contentDocument contentWindow", name)) {
      Node *doc = zx_userdata_data(node->content, &node_class);
      if (!doc || doc->html.type != HTML_DOCUMENT) {
        return zx_null();
      }
      return !strcmp(name, "contentWindow") ? doc->window
             : doc->isolated                ? zx_null()
                                            : doc->self;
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
         token_in("href origin hash search pathname host hostname port protocol "
                  "username password",
                  name)) ||
        (element_in(node, "base link") && !strcmp(name, "href"))) {
      return link_part(r, node, name);
    }
    const char *resource = legacy_resource_attribute(node, name);
    if (resource) {
      const char *raw = attribute(node, resource);
      return raw && !element_in(node, "body") ? element_url(r, node, raw)
                                              : zx_utf8(r, raw ? raw : "");
    }
    if (token_in("insertAdjacentHTML focus blur click", name)) {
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
        node->style = style_object(r, node->self, 0, zx_void());
      }
      return node->style;
    }
    if (!strcmp(name, "attributes")) {
      return attributes_of(r, node);
    }
    char aria[64];
    if (aria_attribute(name, aria)) {
      return text_or_null(r, attribute(node, aria));
    }
    if (!strcmp(name, "accessKeyLabel")) {
      /* The headless host assigns no keyboard shortcuts. */
      return zx_utf8(r, "");
    }
    if (!strcmp(name, "disabled") && style_element(node)) {
      return zx_boolean(node->sheet_disabled);
    }
    if (!strcmp(name, "sheet") && (style_element(node) || element_in(node, "link"))) {
      return sheet_of(r, node);
    }
    ZxValue place = read_place(r, node, name);
    if (place.type != ZX_VOID) {
      return place;
    }
    if (!strcmp(name, "dataset")) {
      return dataset(r, node);
    }
    if (supports_handler(node, name)) {
      return node_handler(r, node, name);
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
      char *qualified = node->prefix
                            ? xml_qualified(BAD_CAST node->prefix, BAD_CAST html->name)
                            : NULL;
      ZxValue tag = zx_utf8(r, qualified ? qualified : html->name);
      free(qualified);
      return !node->xml && html->ns == HTML_NS_HTML ? zx_text_case(r, tag, 1) : tag;
    }
    if (!strcmp(name, "content") && html->template_content) {
      return node->content;
    }

    int words = token_list_named(node, name);
    if (words >= 0) {
      return token_list(r, node, words);
    }
    if (element_in(node, "table")) {
      if (token_in("caption tHead tFoot", name)) {
        return handle(table_child(node, table_part(name)));
      }
      if (!strcmp(name, "tBodies")) {
        return collection(r, node, TABLE_BODIES);
      }
    }
    if ((element_in(node, "tr") && token_in("rowIndex sectionRowIndex", name)) ||
        (element_in(node, "td th") && !strcmp(name, "cellIndex"))) {
      return table_position(r, node, name);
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
  HtmlProperty current = html_reflected_property(&node->html, name);
  if (current.type == HTML_PROPERTY_UNKNOWN) {
    return 0;
  }
  if (!strcmp(name, "loop") && element_in(node, "marquee")) {
    int32_t count = (int32_t)webidl_uint32(r, value);
    if (!count || count < -1) {
      char why[96];
      snprintf(why, sizeof why, "The value provided (%d) is neither positive nor -1.",
               count);
      throw_dom_exception(r, "IndexSizeError", why);
    }
    if (count != current.number) {
      write_attribute(r, node, name, zx_text(r, zx_number(count)), 0);
    }
    return 1;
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
  } else if (!strcmp(name, "contentEditable")) {
    value = zx_text_case(r, zx_text(r, value), 0);
    none = zx_same_value(value, zx_utf8(r, "inherit"));
    if (!none && !zx_same_value(value, zx_utf8(r, "true")) &&
        !zx_same_value(value, zx_utf8(r, "false")) &&
        !zx_same_value(value, zx_utf8(r, "plaintext-only"))) {
      throw_dom_exception(r, "SyntaxError", "Invalid contentEditable value");
    }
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

static int write_document(ZxRuntime *, Node *, const char *, ZxValue);

static ZxValue access_node(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                           size_t count) {
  (void)fn;
  /* HTMLFormElement overrides inherited members with named controls. */
  if (count == 2 && !zx_is_symbol(args[1]) && element_in(unwrap(args[0]), "form")) {
    ZxValue key = zx_text(r, args[1]);
    ZxValue item = form_item(r, unwrap(args[0]), key, 1);
    if (item.type != ZX_VOID || args[1].type == ZX_NUMBER) {
      return item;
    }
  }
  if (count == 2 && args[1].type == ZX_NUMBER &&
      element_in(unwrap(args[0]), "select")) {
    return zx_get(r, collect(r, unwrap(args[0]), OPTIONS, NULL), args[1]);
  }
  if ((count != 2 && count != 3) ||
      (args[1].type != ZX_STRING && !zx_is_symbol(args[1]))) {
    zx_error("invalid DOM access");
  }
  Node *node = unwrap(args[0]);
  char name[64], aria[64];
  member_name(args[1], name);
  ZxValue result = zx_void();
  if (class_member(r, node, args, count) ||
      (count == 2 && prototype_member(r, node, args[1]))) {
    return zx_void();
  }
  if (count == 2) {
    result = read_node(r, node, name, args[1]);
  } else if (svg_tag(node, "svg") && !strcmp(name, "currentScale")) {
    svg_set_scale(r, node, args[2]);
  } else if (svg_tag(node, "image feImage script") && !strcmp(name, "crossOrigin")) {
    write_attribute(r, node, "crossorigin", args[2],
                    args[2].type == ZX_NULL || args[2].type == ZX_VOID);
  } else if (element_in(node, "form") && !strcmp(name, "encoding")) {
    write_attribute(r, node, "enctype", args[2], 0);
  } else if (element_in(node, "input") && !strcmp(name, "files")) {
    if (args[2].type != ZX_NULL && args[2].type != ZX_VOID) {
      if (args[2].type != ZX_USERDATA ||
          args[2].heap->userdata_class != &file_list_class) {
        dom_exception(r, "TypeError", "Expected a FileList");
      }
      if (!strcmp(input_type(node), "file")) {
        node->files = args[2];
        node->value = zx_void();
      }
    }
  } else if (element_in(node, "table") && token_in("caption tHead tFoot", name)) {
    set_table_part(r, node, name, args[2]);
  } else if (element_in(node, "a area") &&
             (token_in("username password", name) || token_in(url_members, name))) {
    ZxValue value = zx_text(r, args[2]);
    const char *href = attribute(node, "href");
    if (href) {
      ZxValue url = try_url(r, zx_utf8(r, href), document_base(r, tree_root(node)));
      if (url.type == ZX_STRING) {
        ZxValue changed = token_in(url_members, name)
                              ? url_change(r, url, name, value)
                              : url_userinfo(r, url, name, value);
        if (changed.type == ZX_STRING) {
          write_attribute(r, node, "href", changed, 0);
        }
      }
    }
  } else if ((!strcmp(name, "popoverTargetElement") &&
              element_in(node, "input button")) ||
             (!strcmp(name, "commandForElement") && element_in(node, "button"))) {
    int clear = args[2].type == ZX_NULL || args[2].type == ZX_VOID;
    Node *target = zx_userdata_data(args[2], &node_class);
    if (!clear && (!target || target->html.type != HTML_ELEMENT)) {
      dom_exception(r, "TypeError", "Expected an Element");
    }
    int command = !strcmp(name, "commandForElement");
    write_attribute(r, node, command ? "commandfor" : "popovertarget", zx_utf8(r, ""),
                    clear);
    ZxValue *slot = command ? &node->command_target : &node->popover_target;
    *slot = clear ? zx_void() : args[2];
  } else if (!strcmp(name, "command") && element_in(node, "button")) {
    write_attribute(r, node, "command", args[2], 0);
  } else if (node->html.type == HTML_ELEMENT && !strcmp(name, "nonce")) {
    node->nonce = zx_text(r, args[2]);
  } else if (element_in(node, "canvas") && token_in("width height", name)) {
    Canvas *surface = zx_userdata_data(node->canvas, &canvas_class);
    if (surface && surface->offscreen.type == ZX_USERDATA) {
      dom_exception(r, "InvalidStateError", "Canvas has transferred control");
    }
    write_attribute(r, node, name, args[2], 0);
  } else if (node->html.type == HTML_DOCUMENT &&
             write_document(r, node, name, args[2])) {
    return zx_void();
  } else if (!strcmp(name, "cookie") && node->html.type == HTML_DOCUMENT) {
    document_cookies(r, node, &args[2]);
  } else if (!strcmp(name, "body") && node->html.type == HTML_DOCUMENT) {
    set_document_body(r, node, args[2]);
  } else if (!strcmp(name, "title") && node->html.type == HTML_DOCUMENT) {
    set_title(r, node, args[2]);
  } else if (!strcmp(name, "designMode") && node->html.type == HTML_DOCUMENT) {
    char *mode = zx_to_utf8(r, args[2]);
    if (!strcasecmp(mode, "on") || !strcasecmp(mode, "off")) {
      node->design_mode = !strcasecmp(mode, "on");
    }
    free(mode);
  } else if (!strcmp(name, "adoptedStyleSheets") &&
             (node->html.type == HTML_DOCUMENT || node->shadow_host.type != ZX_VOID)) {
    adopt_sheets(r, node, args[2]);
  } else if (!strcmp(name, "disabled") && style_element(node)) {
    node->sheet_disabled = zx_truth(args[2]);
  } else if (element_in(node, "iframe") && token_in("sandbox srcdoc", name)) {
    write_attribute(r, node, name, args[2], 0);
    if (!strcmp(name, "srcdoc")) {
      frame_load(r, node, 1);
    }
  } else if (element_in(node, "audio video") &&
             token_in("volume muted preservesPitch playbackRate defaultPlaybackRate "
                      "disableRemotePlayback",
                      name)) {
    media_settings(r, node, name, args[2]);
  } else if (!strcmp(name, "srcObject") && element_in(node, "audio video")) {
    video_source(r, node, args[2]);
  } else if (!strcmp(name, "currentTime") && element_in(node, "audio video")) {
    if (args[2].type != ZX_NUMBER || !isfinite(args[2].number)) {
      dom_exception(r, "TypeError", "invalid playback position");
    }
    media_seek(r, node, args[2].number);
  } else if (node->html.type == HTML_ELEMENT && aria_attribute(name, aria)) {
    int none = args[2].type == ZX_NULL || args[2].type == ZX_VOID;
    write_attribute(r, node, aria, none ? zx_void() : zx_text(r, args[2]), none);
  } else if (!strcmp(name, "innerText") && node->html.type == HTML_ELEMENT) {
    set_inner_text(r, node, args[2]);
  } else if (!strcmp(name, "outerText") && node->html.type == HTML_ELEMENT) {
    set_outer_text(r, node, args[2]);
  } else if (!strcmp(name, "style") && node->html.type == HTML_ELEMENT) {
    zx_set(r, read_node(r, node, name, args[1]), zx_utf8(r, "cssText"), args[2]);
  } else if (!strcmp(name, "scrollTop") && node->html.type == HTML_ELEMENT) {
    scroll_element(r, node, NAN, finite_number(r, args[2]));
  } else if (!strcmp(name, "scrollLeft") && node->html.type == HTML_ELEMENT) {
    scroll_element(r, node, finite_number(r, args[2]), NAN);
  } else if (!strcmp(name, "outerHTML")) {
    insert_markup(r, node, NULL, args[2]);
  } else if (node->html.type == HTML_ELEMENT && token_list_named(node, name) >= 0) {
    write_attribute(r, node, token_lists[token_list_named(node, name)].attribute,
                    zx_text(r, args[2]), 0);
  } else if (supports_handler(node, name)) {
    set_handler(r, node, name, args[2]);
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
  } else if (!strcmp(name, "async") && element_in(node, "script")) {
    node->force_async = 0;
    write_attribute(r, node, "async", zx_utf8(r, ""), !zx_truth(args[2]));
  } else if (!strcmp(name, "text") && element_in(node, "option a title script")) {
    replace_content(r, node, zx_text(r, args[2]), 0);
  } else if (!strcmp(name, "defaultValue") && element_in(node, "textarea")) {
    replace_content(r, node, zx_text(r, args[2]), 0);
  } else if (!strcmp(name, "indeterminate") && element_in(node, "input")) {
    node->indeterminate = zx_truth(args[2]);
  } else if (!strcmp(name, "valueAsDate") && element_in(node, "input")) {
    set_input_date(r, node, args[2]);
  } else if (!strcmp(name, "valueAsNumber") && element_in(node, "input") &&
             token_in("number range", input_type(node))) {
    double value = webidl_number(r, args[2]).number;
    if (isinf(value)) {
      dom_exception(r, "TypeError", "Infinite input value");
    }
    set_control_value(r, node,
                      isnan(value) ? zx_utf8(r, "") : zx_text(r, zx_number(value)));
  } else if (!strcmp(name, "checked") && element_in(node, "input")) {
    set_checked(node, zx_truth(args[2]));
  } else if (has_data(node) && token_in("data nodeValue textContent", name)) {
    ZxValue data = args[2].type == ZX_NULL ? zx_utf8(r, "") : zx_text(r, args[2]);
    ranges_text(r, node, 0, text_content(r, node).heap->length, data.heap->length,
                NULL);
    set_data(r, node, data);
  } else if (!strcmp(name, "nodeValue") ||
             (!strcmp(name, "textContent") &&
              (node->html.type == HTML_DOCUMENT || node->html.type == HTML_DOCTYPE))) {
    return zx_void(); /* Nodes without a value take none. */
  } else if (!strcmp(name, "innerHTML") || !strcmp(name, "textContent")) {
    replace_content(r, node, args[2], !strcmp(name, "innerHTML"));
    if (!strcmp(name, "innerHTML")) {
      update_images(r, node);
    }
  } else if (gauge_property(node, name)) {
    double value = webidl_number(r, args[2]).number;
    if (!isfinite(value)) {
      dom_exception(r, "TypeError", "Expected a finite value");
    }
    if (element_in(node, "progress")) {
      if (!strcmp(name, "max") && value <= 0) {
        return zx_void();
      }
      value = fmax(value, 0);
    }
    write_attribute(r, node, name, zx_text(r, zx_number(value)), 0);
  } else if (element_in(node, "output") && token_in("value defaultValue", name)) {
    set_output(r, node, name, args[2]);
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
    if (!attr) {
      attr = legacy_resource_attribute(node, name);
    }
    if (!attr && reflect_value(r, node, name, args[2])) {
      return zx_void();
    }
    if (!attr && !strcmp(name, "type") && element_in(node, "input button")) {
      write_attribute(r, node, name, args[2], 0);
      return zx_void();
    }
    if (!attr && library_reference(name)) {
      char setter[64];
      ZxValue given[] = {node->self, args[2]};
      snprintf(setter, sizeof setter, "set %s", name);
      ZxValue members = library_value(r, active_document(r), "_members");
      zx_call(r, field(r, members, setter), given, 2);
      return zx_void();
    }
    if (!attr) {
      if (node->definition.type != ZX_FUNCTION &&
          read_node(r, node, name, args[1]).type != ZX_VOID) {
        char message[192];
        snprintf(message, sizeof message,
                 "Cannot set property %s of #<%s> which has only a getter", name,
                 class_name_of(node));
        dom_exception(r, "TypeError", message);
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
    worker_event_classes(r);
    language_members(r, *scope);
  }
  if (document.type == ZX_VOID) {
    DocumentLoad load = begin_document_load();
    document = new_html_document(r)->self;
    state.heap->items[0] = document;
    if (host_address()) {
      unwrap(document)->address = zx_utf8(r, host_address());
    }
    create_window(r, unwrap(document), zx_void(), &load);
    finish_document_load(r, unwrap(document), &load);
  }
  if (fn.heap->items[1].type == ZX_VOID) {
    return document;
  }
  if (count != 1) {
    zx_error("document lookup requires a string");
  }
  char *selector = zx_to_utf8(r, args[0]);
  ZxValue result = zx_truth(fn.heap->items[1])
                       ? find_element(unwrap(document), selector, 1)
                       : query(r, unwrap(document), selector, 0);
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
  ZxValue event = new_event(r, "PromiseRejectionEvent",
                            handled ? "rejectionhandled" : "unhandledrejection");
  set_part(r, event, "promise", args[0]);
  set_part(r, event, "reason", zx_promise_value(args[0]));
  set_part(r, event, "cancelable", zx_boolean(!handled));
  if (dispatch_event(r, doc->window, event) && !handled) {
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
                                          request_constructor,
                                          response_constructor,
                                          headers_constructor,
                                          worker_constructor,
                                          event_constructor,
                                          event_target,
                                          new_sheet,
                                          new_range,
                                          new_rect,
                                          new_static_range,
                                          close_watcher,
                                          custom_construct,
                                          new_registry,
                                          canvas_constructor,
                                          illegal_constructor,
                                          new_node,
                                          element_constructor,
                                          make_origin,
                                          url_constructor,
                                          reader_constructor,
                                          xhr_constructor,
                                          blob_constructor,
                                          file_constructor,
                                          mark_constructor,
                                          exception_constructor,
                                          gpu_error_constructor,
                                          gpu_realm_error,
                                          rtc_value_ctor,
                                          typed_style_ctor,
                                          animation_ctor,
                                          capture_ctor,
                                          codec_ctor,
                                          font_ctor,
                                          highlight_ctor,
                                          timing_observer_ctor,
                                          event_source,
                                          xml_serializer,
                                          xpath_evaluator,
                                          wasm_constructor,
                                          broadcast_channel,
                                          new_audio_buffer,
                                          offline_context};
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

void html_dom_visibility(ZxRuntime *r, int hidden) {
  ZxValue *state = host_state(r).heap->items;
  if (zx_truth(state[HOST_HIDDEN]) == hidden) {
    return;
  }
  state[HOST_HIDDEN] = zx_boolean(hidden);
  if (state[0].type != ZX_USERDATA) {
    return;
  }
  ZxValue documents = live_documents(r);
  ZxRoots roots = {r->roots, &documents, 1};
  r->roots = &roots;
  for (size_t i = 0; i < documents.heap->length; i++) {
    Node *doc = unwrap(documents.heap->items[i]);
    if (!doc->closed && doc->window.type != ZX_VOID) {
      fire_event(r, doc, "onvisibilitychange", 1, 0);
    }
  }
  r->roots = roots.parent;
}

void html_dom_install(ZxRuntime *r) {
  zx_register_native(r, "html.document", html_document);
  r->host_constructor = html_constructor;
  r->host_method = host_object_method;
  r->function_constructor = function_constructor;
  r->promise_rejection = queue_rejection;
  r->builtins[ZX_BUILTIN_DOM_PARSER] = zx_native_closure(r, dom_parser, NULL, 0);
  /* A parser can be created before a Window initializes its classes. */
  give_prototype(r, r->builtins[ZX_BUILTIN_DOM_PARSER], zx_utf8(r, "DOMParser"));
  r->builtins[ZX_BUILTIN_PARSE_HTML_UNSAFE] =
      zx_native_closure(r, parse_html_unsafe, NULL, 0);
  ZxValue initial[] = {zx_void(),
                       zx_array(r, NULL, 0),
                       zx_number(0),
                       zx_number(monotonic_ms()),
                       zx_array(r, NULL, 0),
                       zx_array(r, NULL, 0),
                       zx_void(),
                       zx_array(r, NULL, 0),
                       zx_void(),
                       zx_void(),
                       zx_boolean(0),
                       [HOST_RECT_KEY] = zx_object(r, NULL, NULL, 0),
                       [HOST_GEOMETRY_KEY] = zx_object(r, NULL, NULL, 0),
                       [HOST_ANIMATION_KEY] = zx_object(r, NULL, NULL, 0),
                       [HOST_TRANSITION_KEY] = zx_object(r, NULL, NULL, 0),
                       [HOST_TRANSITION_TYPES_KEY] = zx_object(r, NULL, NULL, 0),
                       [HOST_FONT_FACE_KEY] = zx_object(r, NULL, NULL, 0),
                       [HOST_FONT_SET_KEY] = zx_object(r, NULL, NULL, 0),
                       [HOST_HIGHLIGHT_KEY] = zx_object(r, NULL, NULL, 0),
                       [HOST_HIGHLIGHT_REGISTRY_KEY] = zx_object(r, NULL, NULL, 0),
                       [HOST_CRYPTO_KEY] = zx_object(r, NULL, NULL, 0),
                       [HOST_LOCKS] = zx_void(),
                       [HOST_LOCKS_KEY] = zx_object(r, NULL, NULL, 0),
                       [HOST_LOCK_KEY] = zx_object(r, NULL, NULL, 0),
                       [HOST_SUBTLE_KEY] = zx_object(r, NULL, NULL, 0),
                       [HOST_CRYPTO_KEY_KEY] = zx_object(r, NULL, NULL, 0),
                       [HOST_SANITIZER_KEY] = zx_object(r, NULL, NULL, 0),
                       [HOST_TYPED_STYLE_KEY] = zx_object(r, NULL, NULL, 0),
                       [HOST_SVG_KEY] = zx_object(r, NULL, NULL, 0),
                       [HOST_QUERY_KEY] = zx_object(r, NULL, NULL, 0),
                       [HOST_DISPLAY_KEY] = zx_object(r, NULL, NULL, 0),
                       [HOST_EXTERNAL_KEY] = zx_object(r, NULL, NULL, 0),
                       [HOST_XPATH_KEY] = zx_object(r, NULL, NULL, 0),
                       [HOST_EXCEPTION_KEY] = zx_object(r, NULL, NULL, 0),
                       [HOST_EXCEPTION_CTOR] = zx_void(),
                       [HOST_ICE_KEY] = zx_object(r, NULL, NULL, 0),
                       [HOST_SDP_KEY] = zx_object(r, NULL, NULL, 0),
                       [HOST_TIMING_KEY] = zx_object(r, NULL, NULL, 0),
                       [HOST_WEBGL_PRECISION_KEY] = zx_object(r, NULL, NULL, 0),
                       [HOST_GPU_KEY] = zx_object(r, NULL, NULL, 0),
                       [HOST_WEBGL_KEY] = zx_object(r, NULL, NULL, 0),
                       [HOST_WEBGL2_KEY] = zx_object(r, NULL, NULL, 0),
                       [HOST_PERFORMANCE_KEY] = zx_object(r, NULL, NULL, 0),
                       [HOST_LEGACY_TIMING_KEY] = zx_object(r, NULL, NULL, 0),
                       [HOST_LEGACY_NAVIGATION_KEY] = zx_object(r, NULL, NULL, 0),
                       [HOST_NAVIGATION_ENTRY_KEY] = zx_object(r, NULL, NULL, 0),
                       [HOST_RESTORE_KEY] = zx_object(r, NULL, NULL, 0),
                       [HOST_RESTORE_DETAIL_KEY] = zx_object(r, NULL, NULL, 0),
                       [HOST_HISTORY_ENTRY_KEY] = zx_object(r, NULL, NULL, 0),
                       [HOST_DESTINATION_KEY] = zx_object(r, NULL, NULL, 0),
                       [HOST_NAVIGATION_KEY] = zx_object(r, NULL, NULL, 0),
                       [HOST_NAV_ACTIVATION_KEY] = zx_object(r, NULL, NULL, 0),
                       [HOST_NAV_TRANSITION_KEY] = zx_object(r, NULL, NULL, 0),
                       [HOST_PRECOMMIT_KEY] = zx_object(r, NULL, NULL, 0),
                       [HOST_SERVER_TIMING_KEY] = zx_object(r, NULL, NULL, 0),
                       [HOST_TIMING_LIST_KEY] = zx_object(r, NULL, NULL, 0),
                       [HOST_READER_KEY] = zx_object(r, NULL, NULL, 0),
                       [HOST_XHR_KEY] = zx_object(r, NULL, NULL, 0),
                       [HOST_NAVIGATOR_KEY] = zx_object(r, NULL, NULL, 0),
                       [HOST_ACTIVATION_KEY] = zx_object(r, NULL, NULL, 0),
                       [HOST_PLUGINS_KEY] = zx_object(r, NULL, NULL, 0),
                       [HOST_MIME_TYPES_KEY] = zx_object(r, NULL, NULL, 0),
                       [HOST_PLUGIN_KEY] = zx_object(r, NULL, NULL, 0),
                       [HOST_MIME_TYPE_KEY] = zx_object(r, NULL, NULL, 0),
                       [HOST_POPUPS] = zx_array(r, NULL, 0),
                       [HOST_LANGUAGES] = zx_number(user_input.generation),
                       [HOST_WASM_KEY] = zx_object(r, NULL, NULL, 0),
                       [HOST_VALIDITY_KEY] = zx_object(r, NULL, NULL, 0),
                       [HOST_ENCODED_AUDIO_KEY] = zx_object(r, NULL, NULL, 0),
                       [HOST_ENCODED_VIDEO_KEY] = zx_object(r, NULL, NULL, 0),
                       [HOST_VIDEO_FRAME_KEY] = zx_object(r, NULL, NULL, 0),
                       [HOST_MEDIA_TRACK_KEY] = zx_object(r, NULL, NULL, 0),
                       [HOST_MEDIA_STREAM_KEY] = zx_object(r, NULL, NULL, 0),
                       [HOST_VIDEO_QUALITY_KEY] = zx_object(r, NULL, NULL, 0),
                       [HOST_TIME_RANGES_KEY] = zx_object(r, NULL, NULL, 0),
                       [HOST_TEXT_TRACK_KEY] = zx_object(r, NULL, NULL, 0),
                       [HOST_VTT_CUE_KEY] = zx_object(r, NULL, NULL, 0),
                       [HOST_REMOTE_PLAYBACK_KEY] = zx_object(r, NULL, NULL, 0),
                       [HOST_VIDEO_COLOR_KEY] = zx_object(r, NULL, NULL, 0),
                       [HOST_AUDIO_DATA_KEY] = zx_object(r, NULL, NULL, 0),
                       [HOST_AUDIO_BUFFER_KEY] = zx_object(r, NULL, NULL, 0),
                       [HOST_AUDIO_CONTEXT_KEY] = zx_object(r, NULL, NULL, 0),
                       [HOST_VIEWPORTS] = zx_void(),
                       [HOST_HIDDEN] = zx_boolean(0)};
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
