/* Only a successful, unambiguous named lookup creates a past name. Keep a
 * weak chain of these maps so changes of form owner invalidate old aliases
 * even when a control leaves and returns between two reads. */
static _Thread_local FormNames *form_names;

static void forget_form_names(FormNames *map) {
  if (map->previous) {
    map->previous->next = map->next;
  } else {
    form_names = map->next;
  }
  if (map->next) {
    map->next->previous = map->previous;
  }
  map->form->past_names = NULL;
  free(map);
}

/* Attribute changes and insertions can redirect an external control by ID.
 * Removal can also leave its form inside the detached subtree. */
static void prune_form_names(Node *changed, Node *removed) {
  if (!form_names) {
    return;
  }
  Node *root = tree_root(changed);
  for (FormNames *map = form_names, *following; map; map = following) {
    following = map->next;
    Node *tree = tree_root(map->form);
    if (tree != root && tree != removed) {
      continue;
    }
    ZxHeap *entries = map->entries.heap;
    size_t kept = 0;
    for (size_t i = 0; i < entries->length; i += 2) {
      Node *node = unwrap(entries->items[i + 1]);
      Node *owner = element_in(node, "img") ? ancestor(node, "form") : form_owner(node);
      if (owner == map->form) {
        entries->items[kept++] = entries->items[i];
        entries->items[kept++] = node->self;
      }
    }
    entries->length = kept;
    if (!kept) {
      forget_form_names(map);
    }
  }
}

static ZxValue past_name(ZxRuntime *r, Node *form, ZxValue key, ZxValue item) {
  FormNames *map = form->past_names;
  if (!map) {
    if (item.type == ZX_VOID) {
      return item;
    }
    map = calloc(1, sizeof *map);
    if (!map) {
      zx_error("out of memory");
    }
    *map =
        (FormNames){.form = form, .next = form_names, .entries = zx_array(r, NULL, 0)};
    if (form_names) {
      form_names->previous = map;
    }
    form_names = form->past_names = map;
  }
  ZxHeap *entries = map->entries.heap;
  for (size_t i = 0; i < entries->length; i += 2) {
    if (zx_same_value(entries->items[i], key)) {
      if (item.type != ZX_VOID) {
        entries->items[i + 1] = item;
      }
      return entries->items[i + 1];
    }
  }
  if (item.type != ZX_VOID) {
    push(r, map->entries, key);
    push(r, map->entries, item);
  }
  return item;
}

/* A canonical index always addresses elements, even when it is out of range.
 * Images participate only if no listed control matches the requested name. */
static ZxValue form_item(ZxRuntime *r, Node *form, ZxValue key, int remember) {
  char name[64];
  member_name(key, name);
  if (!*name) {
    return zx_void();
  }
  ZxValue controls = collection(r, form, FORM_ELEMENTS);
  double index = named_index(name);
  if (index >= 0) {
    return list_at(r, controls, index);
  }
  ZxValue item = list_named(r, controls, key);
  if (item.type == ZX_VOID) {
    char *text = zx_to_utf8(r, key);
    ZxValue images = collect(r, form, FORM_IMAGES, text);
    free(text);
    if (images.heap->length > 1) {
      return list_of(r, form, RADIO_NODE_LIST, FORM_IMAGES, key, zx_void());
    }
    if (images.heap->length) {
      item = images.heap->items[0];
    }
  }
  if (item.type == ZX_VOID || (remember && list_class(item) != RADIO_NODE_LIST)) {
    return past_name(r, form, key, item);
  }
  return item;
}

static int form_operation(ZxRuntime *r, Node *form, int operation, const ZxValue *args,
                          size_t count, ZxValue *result) {
  if (operation == ZX_OPERATION_OWN_KEYS) {
    *result = zx_array(r, NULL, 0);
    size_t length = list_items(r, collection(r, form, FORM_ELEMENTS)).heap->length;
    for (size_t i = 0; i < length; i++) {
      push(r, *result, zx_text(r, zx_number(i)));
    }
    own_keys(r, form->self, *result);
    return 1;
  }
  if ((operation != ZX_OPERATION_OWN_PROPERTY && operation != ZX_OPERATION_HAS) ||
      count < 2 || zx_is_symbol(args[1])) {
    return 0;
  }
  ZxValue key = zx_text(r, args[1]);
  ZxValue value = form_item(r, form, key, 0);
  if (value.type == ZX_VOID) {
    return 0;
  }
  char name[64];
  member_name(key, name);
  *result = operation == ZX_OPERATION_HAS
                ? zx_boolean(1)
                : property_of(r, value, 0, named_index(name) >= 0);
  return 1;
}
