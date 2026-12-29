/* HTML text selection offsets count UTF-16 code units, as do ZX strings. */
static int selectable_text(Node *node) {
  return element_in(node, "textarea") ||
         (element_in(node, "input") &&
          token_in("text search tel url password", input_type(node)));
}

static size_t selection_index(ZxValue value) {
  double n = value.type == ZX_NUMBER ? trunc(value.number) : 0;
  if (!isfinite(n)) {
    return 0;
  }
  n = fmod(n, 4294967296.0);
  return (size_t)(n < 0 ? n + 4294967296.0 : n);
}

static void set_selection(ZxRuntime *r, Node *node, size_t start, size_t end,
                          ZxValue direction) {
  if (!selectable_text(node)) {
    dom_exception(r, "InvalidStateError", "control does not support text selection");
  }
  size_t length = control_value(r, node).heap->length;
  end = end > length ? length : end;
  node->selection_start = start > end ? end : start;
  node->selection_end = end;
  node->selection_direction = 0;
  if (direction.type == ZX_STRING) {
    if (zx_same_value(direction, zx_utf8(r, "forward"))) {
      node->selection_direction = 1;
    } else if (zx_same_value(direction, zx_utf8(r, "backward"))) {
      node->selection_direction = -1;
    }
  }
}

static ZxValue selection_direction(ZxRuntime *r, Node *node) {
  return zx_utf8(r, node->selection_direction < 0 ? "backward"
                    : node->selection_direction   ? "forward"
                                                  : "none");
}

static void write_selection(ZxRuntime *r, Node *node, const char *key, ZxValue value) {
  size_t start = node->selection_start, end = node->selection_end;
  ZxValue direction = selection_direction(r, node);
  if (!strcmp(key, "selectionStart")) {
    start = selection_index(value);
    if (start > end) {
      end = start;
    }
  } else if (!strcmp(key, "selectionEnd")) {
    end = selection_index(value);
  } else {
    direction = value;
  }
  set_selection(r, node, start, end, direction);
}

static void queue_select_event(ZxRuntime *, Node *);

static ZxValue edit_range(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t count) {
  Node *node = unwrap(fn.heap->items[0]);
  char name[64];
  member_name(fn.heap->items[1], name);
  if (!selectable_text(node)) {
    dom_exception(r, "InvalidStateError", "not a text control");
  }
  if (!strcmp(name, "select")) {
    size_t start = node->selection_start, end = node->selection_end;
    set_selection(r, node, 0, SIZE_MAX, zx_void());
    if (start || end != node->selection_end) {
      queue_select_event(r, node);
    }
    return zx_void();
  }
  if (!strcmp(name, "setSelectionRange")) {
    if (count < 2) {
      dom_exception(r, "TypeError", "selection range requires both endpoints");
    }
    set_selection(r, node, selection_index(args[0]), selection_index(args[1]),
                  count > 2 ? args[2] : zx_void());
    return zx_void();
  }
  if (!count || count == 2) {
    dom_exception(r, "TypeError", "invalid replacement arguments");
  }
  size_t left = node->selection_start, right = node->selection_end;
  size_t start = count >= 3 ? selection_index(args[1]) : left;
  size_t end = count >= 3 ? selection_index(args[2]) : right;
  if (start > end) {
    dom_exception(r, "IndexSizeError", "range start exceeds end");
  }
  char mode[64] = "preserve";
  if (count > 3 && args[3].type != ZX_VOID) {
    member_name(args[3], mode);
    if (!token_in("start end select preserve", mode)) {
      dom_exception(r, "TypeError", "unknown selection mode");
    }
  }
  ZxValue old = control_value(r, node), text = zx_text(r, args[0]);
  size_t length = old.heap->length;
  start = start > length ? length : start;
  end = end > length ? length : end;
  ZxValue prefix = zx_string(r, old.heap->text, start);
  ZxValue suffix = zx_string(r, old.heap->text + end, length - end);
  set_control_value(r, node,
                    zx_join_strings(r, zx_join_strings(r, prefix, text), suffix));
  size_t after = start + text.heap->length;
  if (!strcmp(mode, "preserve")) {
    left = left > end ? left - end + after : left > start ? start : left;
    right = right > end ? right - end + after : right > start ? after : right;
  } else {
    left = !strcmp(mode, "end") ? after : start;
    right = !strcmp(mode, "start") ? start : after;
  }
  set_selection(r, node, left, right, zx_void());
  return zx_void();
}

static ZxValue step_control(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                            size_t count) {
  Node *node = unwrap(fn.heap->items[0]);
  double step = step_size(node);
  if (!step || !token_in("number range", input_type(node))) {
    dom_exception(r, "InvalidStateError", "control has no numeric step");
  }
  int range = !strcmp(input_type(node), "range");
  double min = number_attr(node, "min", range ? 0 : -INFINITY);
  double max = number_attr(node, "max", range ? 100 : INFINITY);
  double base = step_base(node);
  double amount = count && args[0].type != ZX_VOID
                      ? trunc(zx_check_number(args, count, 0, "step"))
                      : 1;
  amount *= fn.heap->items[1].number;
  char *text = zx_to_utf8(r, control_value(r, node));
  double current = input_number(text, 0);
  free(text);
  double pos = (current - base) / step;
  double target = fabs(pos - round(pos)) < 1e-9 ? round(pos) + amount
                  : amount < 0                  ? floor(pos)
                                                : ceil(pos);
  double low = ceil((min - base) / step - 1e-9),
         high = floor((max - base) / step + 1e-9);
  double value = base + fmax(low, fmin(target, high)) * step;
  if (isfinite(value) && low <= high &&
      (amount > 0 ? value >= current : amount < 0 && value <= current)) {
    set_control_value(r, node, zx_text(r, zx_number(value)));
  }
  return zx_void();
}

static ZxValue read_editing(ZxRuntime *r, Node *node, const char *name, ZxValue key) {
  if (element_in(node, "input") && token_in("stepUp stepDown", name)) {
    ZxValue args[] = {node->self, zx_number(!strcmp(name, "stepUp") ? 1 : -1)};
    return zx_native_closure(r, step_control, args, 2);
  }
  if (token_in("select setSelectionRange setRangeText", name)) {
    ZxValue args[] = {node->self, key};
    return zx_native_closure(r, edit_range, args, 2);
  }
  if (!selectable_text(node)) {
    return zx_null();
  }
  if (!strcmp(name, "selectionDirection")) {
    return selection_direction(r, node);
  }
  size_t index =
      !strcmp(name, "selectionStart") ? node->selection_start : node->selection_end;
  size_t length = control_value(r, node).heap->length;
  return zx_number(index > length ? length : index);
}
