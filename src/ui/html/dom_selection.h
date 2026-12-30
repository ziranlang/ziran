/* Boundary offsets count children, or UTF-16 code units in CharacterData. The
 * accessor closure traces both containers. As for NodeIterator, the weak list
 * lets tree edits find live endpoints without keeping unused ranges alive. */
typedef struct {
  Node *node;
  size_t offset;
} Boundary;
typedef struct RangeLink RangeLink;

struct RangeLink {
  RangeLink *next, *previous;
  ZxValue *state;
};

static _Thread_local RangeLink *ranges;

static void free_range(void *data) {
  RangeLink *link = data;
  if (link->previous) {
    link->previous->next = link->next;
  } else {
    ranges = link->next;
  }
  if (link->next) {
    link->next->previous = link->previous;
  }
  free(link);
}

static Boundary endpoint(ZxValue *state, int end) {
  return (Boundary){unwrap(state[2 * end]), state[2 * end + 1].number};
}

static ZxValue selection_event(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                               size_t count) {
  (void)args;
  (void)count;
  Node *doc = unwrap(fn.heap->items[0]);
  doc->selection_pending = 0;
  fire_event(r, doc, "onselectionchange", 0, 0);
  return zx_void();
}

static void selection_changed(ZxRuntime *r, Node *doc) {
  if (!doc->selection_pending) {
    doc->selection_pending = 1;
    document_task(r, doc->self, zx_native_closure(r, selection_event, &doc->self, 1),
                  zx_array(r, NULL, 0), 0, 0, 0);
  }
}

/* Only a selected live range points back to the document to notify. */
enum { RANGE_DOCUMENT = 4, RANGE_FIELDS };

static void select_range(ZxRuntime *r, ZxValue *s, ZxValue range, int back) {
  if (zx_same_value(s[1], range)) {
    return;
  }
  if (s[1].type != ZX_NULL) {
    list_state(s[1])[RANGE_DOCUMENT] = zx_null();
  }
  s[1] = range;
  s[2] = zx_boolean(back);
  if (range.type != ZX_NULL) {
    list_state(range)[RANGE_DOCUMENT] = s[0];
  }
  selection_changed(r, unwrap(s[0]));
}

static void set_endpoint(ZxRuntime *r, ZxValue *state, int end, Boundary p) {
  if (state[RANGE_DOCUMENT].type == ZX_USERDATA) {
    Node *doc = unwrap(state[RANGE_DOCUMENT]);
    Boundary old = endpoint(state, end);
    if (old.node != p.node || old.offset != p.offset) {
      if (tree_root(p.node) != doc) {
        select_range(r, list_state(doc->selection), zx_null(), 0);
      } else {
        selection_changed(r, doc);
      }
    }
  }
  state[2 * end] = p.node->self;
  state[2 * end + 1] = zx_number(p.offset);
}

static size_t range_length(ZxRuntime *r, Node *node) {
  if (has_data(node)) {
    return text_content(r, node).heap->length;
  }
  size_t size = 0;
  for (Node *n = first(node); n; n = next(n)) {
    size++;
  }
  return size;
}

static size_t sibling_index(Node *node) {
  size_t index = 0;
  while ((node = node->previous)) {
    index++;
  }
  return index;
}

static void ranges_child(ZxRuntime *r, Node *child, int delta) {
  if (!ranges) {
    return;
  }
  size_t index = SIZE_MAX;
  for (RangeLink *link = ranges; link; link = link->next) {
    for (int i = 0; i < 2; i++) {
      Boundary p = endpoint(link->state, i);
      int removed = delta < 0 && mutation_within(p.node, child);
      if (!removed && p.node != parent(child)) {
        continue;
      }
      if (index == SIZE_MAX) {
        index = sibling_index(child);
      }
      if (removed) {
        p = (Boundary){parent(child), index};
      } else if (p.node == parent(child) && p.offset > index) {
        p.offset += delta;
      } else {
        continue;
      }
      set_endpoint(r, link->state, i, p);
    }
  }
}

static void ranges_text(ZxRuntime *r, Node *node, size_t from, size_t to, size_t added,
                        Node *split) {
  for (RangeLink *link = ranges; link; link = link->next) {
    for (int i = 0; i < 2; i++) {
      Boundary p = endpoint(link->state, i);
      if (p.node == node && p.offset > from) {
        if (split && parent(node)) {
          p = (Boundary){split, p.offset - from};
        } else {
          p.offset = p.offset <= to ? from : p.offset - (to - from) + added;
        }
      } else if (split && p.node == parent(node) &&
                 p.offset == sibling_index(node) + 1) {
        p.offset++;
      } else {
        continue;
      }
      set_endpoint(r, link->state, i, p);
    }
  }
}

static void ranges_join(ZxRuntime *r, Node *node, Node *side, size_t length) {
  for (RangeLink *link = ranges; link; link = link->next) {
    for (int i = 0; i < 2; i++) {
      Boundary p = endpoint(link->state, i);
      if (p.node == side ||
          (p.node == parent(side) && p.offset == sibling_index(side))) {
        set_endpoint(r, link->state, i,
                     (Boundary){node, length + (p.node == side ? p.offset : 0)});
      }
    }
  }
}

static Node *range_common(Node *a, Node *b) {
  while (a && !mutation_within(b, a)) {
    a = parent(a);
  }
  return a;
}

static Node *below_common(Node *node, Node *common) {
  while (parent(node) != common) {
    node = parent(node);
  }
  return node;
}

/* Compare points in one tree. An ancestor's offset denotes the gap immediately
 * before that child, which precedes even offset zero inside the child. */
static int compare_points(Boundary a, Boundary b) {
  if (a.node == b.node) {
    return (a.offset > b.offset) - (a.offset < b.offset);
  }
  Node *common = range_common(a.node, b.node);
  if (common == a.node) {
    return a.offset <= sibling_index(below_common(b.node, common)) ? -1 : 1;
  }
  if (common == b.node) {
    return -compare_points(b, a);
  }
  return node_position(a.node, b.node) & 4 ? -1 : 1;
}

static Boundary checked_point(ZxRuntime *r, Node *node, size_t offset) {
  if (node->html.type == HTML_DOCTYPE) {
    dom_exception(r, "InvalidNodeTypeError",
                  "A doctype cannot be a boundary container.");
  }
  if (offset > range_length(r, node)) {
    dom_exception(r, "IndexSizeError", "Offset exceeds the node length.");
  }
  return (Boundary){node, offset};
}

static ZxValue range_access(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                            size_t count) {
  (void)fn;
  if (count == 3) {
    if (range_access(r, fn, args, 2).type == ZX_VOID) {
      write_own(r, &args[0].heap->items[2], args[1], args[2]);
    }
    return zx_void();
  }
  char name[64];
  member_name(args[1], name);
  ZxValue *state = list_state(args[0]);
  if (list_class(args[0]) == CARET_POSITION) {
    return !strcmp(name, "offsetNode") ? state[0]
           : !strcmp(name, "offset")   ? state[1]
                                       : zx_void();
  }
  int selection = list_class(args[0]) == DOM_SELECTION;
  int empty = selection && state[1].type == ZX_NULL,
      back = selection && zx_truth(state[2]);
  if (selection) {
    state = empty ? NULL : list_state(state[1]);
  }
  int collapsed = empty || (zx_same_value(state[0], state[2]) &&
                            state[1].number == state[3].number);
  if (selection) {
    if (!strcmp(name, "rangeCount")) {
      return zx_number(!empty);
    }
    if (!strcmp(name, "type")) {
      return zx_utf8(r, empty ? "None" : collapsed ? "Caret" : "Range");
    }
    if (!strcmp(name, "direction")) {
      return zx_utf8(r, collapsed ? "none" : back ? "backward" : "forward");
    }
    if (!strcmp(name, "isCollapsed")) {
      return zx_boolean(collapsed);
    }
    if (token_in("anchorNode focusNode baseNode extentNode anchorOffset focusOffset "
                 "baseOffset extentOffset",
                 name)) {
      int end = back ^ (*name == 'f' || *name == 'e'),
          off = strstr(name, "Offset") != NULL;
      return empty ? (off ? zx_number(0) : zx_null()) : state[2 * end + off];
    }
  } else {
    if (!strcmp(name, "collapsed")) {
      return zx_boolean(collapsed);
    }
    if (list_class(args[0]) == DOM_RANGE && !strcmp(name, "commonAncestorContainer")) {
      return handle(range_common(endpoint(state, 0).node, endpoint(state, 1).node));
    }
    if (token_in("startContainer startOffset endContainer endOffset", name)) {
      return state[2 * (*name == 'e') + (strstr(name, "Offset") != NULL)];
    }
  }
  return zx_void();
}

/* The point P as a program sees it that knows only the shadow trees in OPTIONS: inside
 * of any other one it is the place of the host, or the one AFTER it. */
static Boundary composed_point(ZxRuntime *r, Boundary p, ZxValue options, int after) {
  ZxValue known = init_field(r, options, "shadowRoots", zx_void());
  for (Node *root = tree_root(p.node); root->shadow_host.type == ZX_USERDATA;
       root = tree_root(p.node)) {
    for (size_t i = 0; known.type == ZX_ARRAY && i < known.heap->length; i++) {
      if (zx_same_value(known.heap->items[i], root->self)) {
        return p;
      }
    }
    Node *host = unwrap(root->shadow_host);
    if (!parent(host)) {
      break;
    }
    p = (Boundary){parent(host), sibling_index(host) + after};
  }
  return p;
}

/* StaticRange records the supplied points verbatim, even across trees. */
static ZxValue static_range(ZxRuntime *r, ZxValue *points) {
  return zx_userdata(r, &list_classes[STATIC_RANGE], NULL,
                     zx_native_closure(r, range_access, points, 4));
}

static ZxValue new_static_range(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                size_t count) {
  (void)fn;
  if (!count || args[0].type != ZX_OBJECT) {
    dom_exception(r, "TypeError", "StaticRange requires boundary points.");
  }
  ZxValue points[4];
  for (int end = 1; end >= 0; end--) {
    ZxValue container = field(r, args[0], end ? "endContainer" : "startContainer");
    ZxValue offset = field(r, args[0], end ? "endOffset" : "startOffset");
    if (list_class(container) == ATTRIBUTE) {
      dom_exception(r, "InvalidNodeTypeError", "Invalid static range container.");
    }
    Node *node = zx_userdata_data(container, &node_class);
    if (!node || offset.type == ZX_VOID) {
      dom_exception(r, "TypeError", "Missing or invalid boundary point.");
    }
    if (node->html.type == HTML_DOCTYPE) {
      dom_exception(r, "InvalidNodeTypeError", "Invalid static range container.");
    }
    points[2 * end] = container;
    points[2 * end + 1] = zx_number(collection_index(r, offset));
  }
  return static_range(r, points);
}

static ZxValue make_range(ZxRuntime *r, Boundary a, Boundary b) {
  ZxValue state[] = {a.node->self, zx_number(a.offset), b.node->self,
                     zx_number(b.offset), zx_null()};
  ZxValue fn = zx_native_closure(r, range_access, state, RANGE_FIELDS);
  RangeLink *link = calloc(1, sizeof *link);
  if (!link) {
    zx_error("out of memory");
  }
  *link = (RangeLink){.next = ranges, .state = fn.heap->items};
  if (ranges) {
    ranges->previous = link;
  }
  ranges = link;
  return zx_userdata(r, &list_classes[DOM_RANGE], link, fn);
}

/* An InputEvent keeps live boundaries until dispatch ends. Its public getter
 * takes a new static snapshot of those boundaries on each call. */
static ZxValue input_range(ZxRuntime *r, ZxValue span) {
  ZxValue *points = list_state(span);
  Boundary a = endpoint(points, 0), b = endpoint(points, 1);
  checked_point(r, a.node, a.offset);
  checked_point(r, b.node, b.offset);
  if (tree_root(a.node) != tree_root(b.node) || compare_points(a, b) > 0) {
    a = b;
  }
  return make_range(r, a, b);
}

static ZxValue create_range(ZxRuntime *r, Node *doc) {
  Boundary p = {doc, 0};
  return make_range(r, p, p);
}

static ZxValue new_range(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t count) {
  (void)args;
  (void)count;
  return create_range(r, unwrap(fn.heap->items[0]));
}

/* A selection retains the actual range, so getRangeAt and subsequent edits
 * observe the same object. Direction belongs to the selection alone. */
static ZxValue document_selection(ZxRuntime *r, Node *doc) {
  if (doc->window.type != ZX_USERDATA) {
    return zx_null();
  }
  if (doc->selection.type == ZX_VOID) {
    ZxValue state[] = {doc->self, zx_null(), zx_boolean(0)};
    doc->selection = zx_userdata(r, &list_classes[DOM_SELECTION], NULL,
                                 zx_native_closure(r, range_access, state, 3));
  }
  return doc->selection;
}

static ZxValue window_selection(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                size_t count) {
  (void)args;
  (void)count;
  return document_selection(r, unwrap(fn.heap->items[0]));
}

static Node *range_child(Node *node, size_t index) {
  Node *child = first(node);
  while (child && index--) {
    child = next(child);
  }
  return child;
}

static Node *range_limit(Node *root, Boundary point, int end) {
  Node *child = has_data(point.node) ? (end ? NULL : point.node)
                                     : range_child(point.node, point.offset);
  return child ? child : after_subtree(root, point.node);
}

static ZxValue range_string(ZxRuntime *r, Boundary a, Boundary b) {
  Node *root = range_common(a.node, b.node);
  Node *start = range_limit(root, a, 0), *stop = range_limit(root, b, 1);
  ZxValue result = zx_utf8(r, "");
  for (Node *n = start; n && n != stop; n = following(root, n)) {
    if (n->html.type != HTML_TEXT) {
      continue;
    }
    ZxValue text = text_content(r, n);
    result = zx_join_strings(r, result,
                             text_slice(r, text, n == a.node ? a.offset : 0,
                                        n == b.node ? b.offset : text.heap->length));
  }
  return result;
}

/* Only the paths down to the two endpoints can be partially contained.
 * Copy those shells, but move fully contained children on extraction. */
static void range_piece(ZxRuntime *r, Node *node, Boundary a, Boundary b, Node *output,
                        int deleting) {
  if (has_data(node)) {
    ZxValue text = text_content(r, node);
    if (output) {
      Node *copy = clone_tree(r, node, 0);
      replace_content(r, copy, text_slice(r, text, a.offset, b.offset), 0);
      append(r, output, copy);
    }
    if (deleting) {
      ZxValue args[] = {zx_number(a.offset), zx_number(b.offset - a.offset)};
      edit_text(r, node, "deleteData", args, 2);
    }
    return;
  }
  Node *left = node == a.node ? NULL : below_common(a.node, node),
       *right = node == b.node ? NULL : below_common(b.node, node);
  Node *stop = right ? next(right) : range_child(node, b.offset);
  for (Node *n = left ? left : range_child(node, a.offset); n && n != stop;) {
    Node *after = next(n);
    if (n == left || n == right) {
      Node *shell = output && !has_data(n) ? clone_tree(r, n, 0) : output;
      range_piece(r, n, n == left ? a : (Boundary){n, 0},
                  n == right ? b : (Boundary){n, range_length(r, n)}, shell, deleting);
      if (shell != output) {
        append(r, output, shell);
      }
    } else {
      if (deleting) {
        remove_node(r, n);
      }
      if (output) {
        append(r, output, deleting ? n : clone_tree(r, n, 1));
      }
    }
    n = after;
  }
}

static ZxValue range_contents(ZxRuntime *r, ZxValue *state, int copy, int deleting) {
  Boundary a = endpoint(state, 0), b = endpoint(state, 1);
  Node *common = range_common(a.node, b.node),
       *fragment = copy ? allocate_node(r, HTML_DOCUMENT_FRAGMENT) : NULL;
  if (compare_points(a, b)) {
    if (copy && common->html.type == HTML_DOCUMENT) {
      for (Node *n = first(common); n; n = next(n)) {
        if (n->html.type == HTML_DOCTYPE && compare_points(a, (Boundary){n, 0}) < 0 &&
            compare_points(b, (Boundary){n, 0}) > 0) {
          dom_exception(r, "HierarchyRequestError",
                        "Cannot copy a doctype into a fragment.");
        }
      }
    }
    Boundary collapse =
        a.node == common
            ? a
            : (Boundary){common, sibling_index(below_common(a.node, common)) + 1};
    range_piece(r, common, a, b, fragment, deleting);
    if (deleting) {
      set_endpoint(r, state, 0, collapse);
      set_endpoint(r, state, 1, collapse);
    }
  }
  return copy ? fragment->self : zx_void();
}

static void range_insert(ZxRuntime *r, ZxValue *state, Node *child) {
  Boundary a = endpoint(state, 0);
  int collapsed = !compare_points(a, endpoint(state, 1));
  int split = a.node->html.type == HTML_TEXT;
  Node *owner = split ? parent(a.node) : a.node,
       *before = split ? a.node : range_child(owner, a.offset);
  if (!owner || child == a.node) {
    dom_exception(r, "HierarchyRequestError", "Invalid insertion point.");
  }
  check_insertion(r, owner, child, before, NULL, "Range", "insertNode");
  if (split) {
    ZxValue offset = zx_number(a.offset);
    before = unwrap(edit_text(r, a.node, "splitText", &offset, 1));
  }
  if (child == before) {
    before = next(child);
  }
  size_t length =
      child->html.type == HTML_DOCUMENT_FRAGMENT ? range_length(r, child) : 1;
  size_t offset = before ? sibling_index(before) : range_length(r, owner);
  if (parent(child) == owner && sibling_index(child) < offset) {
    offset--;
  }
  insert_node(r, owner, child, before, NULL);
  if (collapsed) {
    set_endpoint(r, state, 1, (Boundary){owner, offset + length});
  }
}

static ZxValue range_argument(ZxRuntime *r, const ZxValue *args, size_t count,
                              size_t index, const char *type, const char *name) {
  need_arguments(r, type, name, count, index + 1);
  if (list_class(args[index]) != DOM_RANGE) {
    failed(r, "TypeError", type, name, "Expected a Range.");
  }
  return args[index];
}

#include "dom_range_geometry.h"

static ZxValue range_method(ZxRuntime *r, ZxValue *state, const char *name,
                            const ZxValue *args, size_t count) {
  Boundary a = endpoint(state, 0), b = endpoint(state, 1);
  if (token_in("getClientRects getBoundingClientRect", name)) {
    return range_rects(
        r, a, b, !strcmp(name, "getBoundingClientRect") ? RANGE_BOUNDS : RANGE_RECTS);
  }
  if (!strcmp(name, "detach")) {
    return zx_void();
  }
  if (!strcmp(name, "toString")) {
    return range_string(r, a, b);
  }
  if (!strcmp(name, "cloneRange")) {
    return make_range(r, a, b);
  }
  if (!strcmp(name, "collapse")) {
    int start = count && zx_truth(args[0]);
    set_endpoint(r, state, start, start ? a : b);
    return zx_void();
  }
  if (token_in("cloneContents extractContents deleteContents", name)) {
    return range_contents(r, state, *name != 'd', *name != 'c');
  }
  if (!strcmp(name, "compareBoundaryPoints")) {
    ZxValue *other = list_state(range_argument(r, args, count, 1, "Range", name));
    unsigned how = (uint16_t)(uint32_t)collection_index(r, args[0]);
    if (how > 3) {
      dom_exception(r, "NotSupportedError", "Unknown boundary comparison.");
    }
    Boundary p = endpoint(other, how >= 2);
    if (tree_root(a.node) != tree_root(p.node)) {
      dom_exception(r, "WrongDocumentError", "Ranges have different roots.");
    }
    return zx_number(compare_points(how == 1 || how == 2 ? b : a, p));
  }
  int offset = token_in("setStart setEnd comparePoint isPointInRange", name);
  need_arguments(r, "Range", name, count, offset ? 2 : 1);
  if (!strcmp(name, "createContextualFragment")) {
    return parse_fragment(r, has_data(a.node) ? parent(a.node) : a.node, args[0])->self;
  }
  Node *n = node_argument(r, args, 1, "Range", name);
  if (!strcmp(name, "insertNode")) {
    range_insert(r, state, n);
    return zx_void();
  }
  if (!strcmp(name, "surroundContents")) {
    Node *left = a.node->html.type == HTML_TEXT ? parent(a.node) : a.node,
         *right = b.node->html.type == HTML_TEXT ? parent(b.node) : b.node;
    if (left != right) {
      dom_exception(r, "InvalidStateError", "A non-text node is partially selected.");
    }
    if (n->html.type != HTML_ELEMENT) {
      dom_exception(r, "InvalidNodeTypeError", "Invalid wrapper.");
    }
    Node *fragment = unwrap(range_contents(r, state, 1, 1));
    while (first(n)) {
      remove_node(r, first(n));
    }
    range_insert(r, state, n);
    insert_node(r, n, fragment, NULL, NULL);
    name = "selectNode";
  }
  int apart = tree_root(n) != tree_root(a.node);
  if (!strcmp(name, "intersectsNode")) {
    if (apart || !parent(n)) {
      return zx_boolean(!apart);
    }
    Boundary p = {parent(n), sibling_index(n)};
    int before = compare_points(p, b) < 0;
    p.offset++;
    return zx_boolean(before && compare_points(p, a) > 0);
  }
  if (!strcmp(name, "selectNodeContents")) {
    set_endpoint(r, state, 0, checked_point(r, n, 0));
    set_endpoint(r, state, 1, (Boundary){n, range_length(r, n)});
    return zx_void();
  }
  Boundary p;
  if (offset) {
    size_t index = collection_index(r, args[1]);
    if (apart && !strcmp(name, "isPointInRange")) {
      return zx_boolean(0);
    }
    if (apart && !strcmp(name, "comparePoint")) {
      dom_exception(r, "WrongDocumentError", "Point has a different root.");
    }
    p = checked_point(r, n, index);
    if (token_in("isPointInRange comparePoint", name)) {
      int cmp = compare_points(p, a) < 0 ? -1 : compare_points(p, b) > 0 ? 1 : 0;
      return *name == 'i' ? zx_boolean(!cmp) : zx_number(cmp);
    }
  } else {
    if (!parent(n)) {
      dom_exception(r, "InvalidNodeTypeError", "Node has no parent.");
    }
    p = (Boundary){parent(n), sibling_index(n)};
    if (!strcmp(name, "selectNode")) {
      set_endpoint(r, state, 0, p);
      p.offset++;
      set_endpoint(r, state, 1, p);
      return zx_void();
    }
    if (strstr(name, "After")) {
      p.offset++;
    }
  }
  int end = !strncmp(name, "setEnd", 6);
  if (apart || (end ? compare_points(p, a) < 0 : compare_points(p, b) > 0)) {
    set_endpoint(r, state, !end, p);
  }
  set_endpoint(r, state, end, p);
  return zx_void();
}

/* Move between rendered caret stops, skipping hidden nodes and the duplicate
 * position at the join of adjacent text runs. Offsets stay in UTF-16 units. */
static Boundary selection_destination(Boundary focus, int back, const char *unit) {
  Boundary result = focus;
  int word = !strcmp(unit, "word"), found_word = 0;
  int line = !strcmp(unit, "lineboundary");
  double y = 0;
  int started = 0;
  for (size_t i = 0; i < page.box_count; i++) {
    const LayoutBox *box = &page.boxes[back ? page.box_count - 1 - i : i];
    if (!box->stop_end || box->node->html.type != HTML_TEXT) {
      continue;
    }
    for (size_t j = 1; j < box->stop_end - box->stop_start; j++) {
      size_t k = back ? box->stop_end - 1 - j : box->stop_start + j;
      Boundary candidate = {box->node, page.stops[k].offset};
      if ((back ? -1 : 1) * compare_points(candidate, focus) <= 0) {
        continue;
      }
      if (line && started && box->y != y) {
        return result;
      }
      if (word) {
        unsigned c = page.stops[back ? k : k - 1].scalar;
        int blank = c < 128 && css_blank(c);
        if (found_word && blank) {
          return result;
        }
        found_word |= !blank;
      }
      result = candidate;
      started = 1;
      y = box->y;
      if (!strcmp(unit, "character")) {
        return result;
      }
    }
  }
  return result;
}

static void modify_selection(ZxRuntime *r, ZxValue *s, const ZxValue *args,
                             size_t count) {
  char action[64] = "move", direction[64] = "forward", unit[64] = "character";
  char *options[] = {action, direction, unit};
  for (size_t i = 0; i < count && i < 3; i++) {
    if (args[i].type != ZX_VOID) {
      member_name(zx_text(r, args[i]), options[i]);
      for (char *c = options[i]; *c; c++) {
        *c = (char)tolower((unsigned char)*c);
      }
    }
  }
  if (s[1].type == ZX_NULL || !token_in("move extend", action) ||
      !token_in("forward backward left right", direction) ||
      !token_in("character word lineboundary documentboundary", unit)) {
    return;
  }
  ZxValue *state = list_state(s[1]);
  Boundary anchor = endpoint(state, zx_truth(s[2])),
           focus = endpoint(state, !zx_truth(s[2]));
  int back = token_in("backward left", direction), move = !strcmp(action, "move");
  page_open();
  layout(r, unwrap(s[0]));
  if (token_in("left right", direction) && parent(focus.node) &&
      text_rtl(r, parent(focus.node))) {
    back = !back;
  }
  if (move && !strcmp(unit, "character") && compare_points(anchor, focus)) {
    focus = endpoint(state, !back);
  } else {
    focus = selection_destination(focus, back, unit);
  }
  page_close();
  if (move) {
    anchor = focus;
  }
  int reversed = compare_points(anchor, focus) > 0;
  select_range(r, s,
               make_range(r, reversed ? focus : anchor, reversed ? anchor : focus),
               reversed);
}

static ZxValue selection_method(ZxRuntime *r, ZxValue object, const char *name,
                                const ZxValue *args, size_t count) {
  ZxValue *s = list_state(object);
  if (list_class(object) == CARET_POSITION) {
    Boundary p = endpoint(s, 0);
    return range_rects(r, p, p, CARET_RECT);
  }
  if (list_class(object) == DOM_RANGE) {
    return range_method(r, s, name, args, count);
  }
  Node *doc = unwrap(s[0]);
  ZxValue *state = s[1].type == ZX_NULL ? NULL : list_state(s[1]);
  if (!strcmp(name, "modify")) {
    modify_selection(r, s, args, count);
    return zx_void();
  }
  if (!strcmp(name, "getComposedRanges")) {
    if (!state) {
      return zx_array(r, NULL, 0);
    }
    ZxValue options = count ? args[0] : zx_void();
    Boundary from = composed_point(r, endpoint(state, 0), options, 0),
             to = composed_point(r, endpoint(state, 1), options, 1);
    ZxValue points[] = {from.node->self, zx_number(from.offset), to.node->self,
                        zx_number(to.offset)};
    ZxValue snapshot = static_range(r, points);
    return zx_array(r, &snapshot, 1);
  }
  if (!strcmp(name, "getRangeAt")) {
    need_arguments(r, "Selection", name, count, 1);
    if (collection_index(r, args[0]) || !state) {
      dom_exception(r, "IndexSizeError", "No range at this index.");
    }
    return s[1];
  }
  if (token_in("empty removeAllRanges", name)) {
    select_range(r, s, zx_null(), 0);
    return zx_void();
  }
  if (!strcmp(name, "toString")) {
    return state ? range_string(r, endpoint(state, 0), endpoint(state, 1))
                 : zx_utf8(r, "");
  }
  if (!strcmp(name, "deleteFromDocument")) {
    return state ? range_contents(r, state, 0, 1) : zx_void();
  }
  if (token_in("addRange removeRange", name)) {
    ZxValue value = range_argument(r, args, count, 0, "Selection", name);
    if (*name == 'r') {
      if (!zx_same_value(value, s[1])) {
        dom_exception(r, "NotFoundError", "Range is not selected.");
      }
      select_range(r, s, zx_null(), 0);
    } else if (!state && tree_root(endpoint(list_state(value), 0).node) == doc) {
      select_range(r, s, value, 0);
    }
    return zx_void();
  }
  if (token_in("collapseToStart collapseToEnd", name)) {
    if (!state) {
      dom_exception(r, "InvalidStateError", "Selection is empty.");
    }
    Boundary p = endpoint(state, !strcmp(name, "collapseToEnd"));
    select_range(r, s, make_range(r, p, p), 0);
    return zx_void();
  }
  int both = !strcmp(name, "setBaseAndExtent"), extend = !strcmp(name, "extend");
  need_arguments(r, "Selection", name, count, both ? 4 : 1);
  if (args[0].type == ZX_NULL && token_in("collapse setPosition", name)) {
    select_range(r, s, zx_null(), 0);
    return zx_void();
  }
  Node *node = node_argument(r, args, 1, "Selection", name);
  if (!strcmp(name, "containsNode")) {
    if (!state || !parent(node) || tree_root(node) != doc) {
      return zx_boolean(0);
    }
    Boundary a = endpoint(state, 0), b = endpoint(state, 1);
    Boundary before = {parent(node), sibling_index(node)},
             after = {before.node, before.offset + 1};
    int partial = (count > 1 && zx_truth(args[1])) || node->html.type == HTML_TEXT;
    return zx_boolean(
        partial ? compare_points(a, after) < 0 && compare_points(b, before) > 0
                : compare_points(a, before) <= 0 && compare_points(b, after) >= 0);
  }
  if (tree_root(node) != doc && !(both && in_page(node))) {
    return zx_void();
  }
  int all = !strcmp(name, "selectAllChildren");
  Boundary a = checked_point(r, node,
                             !all && count > 1 ? collection_index(r, args[1]) : 0),
           b = a;
  if (all) {
    b.offset = has_data(node) ? 0 : range_length(r, node);
  }
  if (both) {
    Node *other = node_argument(r, args, 3, "Selection", name);
    if (tree_root(other) != tree_root(node)) {
      return zx_void();
    }
    b = checked_point(r, other, collection_index(r, args[3]));
  }
  if (extend) {
    if (!state) {
      dom_exception(r, "InvalidStateError", "Selection is empty.");
    }
    a = endpoint(state, zx_truth(s[2]));
  }
  int back = compare_points(a, b) > 0;
  select_range(r, s, make_range(r, back ? b : a, back ? a : b), back);
  return zx_void();
}
