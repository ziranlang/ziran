/* The methods of texts and comments. They count in UTF-16 units. */

static ZxValue text_slice(ZxRuntime *r, ZxValue text, size_t from, size_t to) {
  return zx_string(r, text.heap->text + from, to - from);
}

/* The whole text around NODE: its neighbours that are texts too. */
static ZxValue whole_text(ZxRuntime *r, Node *node) {
  while (node->previous && node->previous->html.type == HTML_TEXT) {
    node = node->previous;
  }
  ZxValue text = text_content(r, node);
  while ((node = next(node)) && node->html.type == HTML_TEXT) {
    text = zx_join_strings(r, text, text_content(r, node));
  }
  return text;
}

/* appendData, insertData, deleteData, replaceData, substringData and splitText */
static ZxValue edit_text(ZxRuntime *r, Node *node, const char *name,
                         const ZxValue *args, size_t count) {
  int splits = !strcmp(name, "splitText"), inserts = !strcmp(name, "insertData"),
      replaces = !strcmp(name, "replaceData"), reads = !strcmp(name, "substringData");
  const char *type = splits ? "Text" : "CharacterData";
  ZxValue text = text_content(r, node);
  size_t length = text.heap->length;
  if (!strcmp(name, "appendData")) {
    need_arguments(r, type, name, count, 1);
    set_data(r, node, zx_join_strings(r, text, zx_text(r, args[0])));
    return zx_void();
  }
  need_arguments(r, type, name, count, splits ? 1 : replaces ? 3 : 2);
  double offset = collection_index(r, args[0]);
  if (offset > (double)length) {
    char why[128];
    snprintf(why, sizeof why,
             splits ? "The offset %.0f is larger than the Text node's length."
                    : "The offset %.0f is greater than the node's length (%zu).",
             offset, length);
    failed(r, "IndexSizeError", type, name, why);
  }
  size_t from = (size_t)offset, to = length;
  if (inserts) {
    to = from;
  } else if (!splits) {
    double size = collection_index(r, args[1]);
    to = size < (double)(length - from) ? from + (size_t)size : length;
  }
  ZxValue part = text_slice(r, text, from, to);
  if (reads) {
    return part;
  }
  ZxValue rest = splits ? zx_utf8(r, "") : text_slice(r, text, to, length);
  if (inserts || replaces) {
    rest = zx_join_strings(r, zx_text(r, args[inserts ? 1 : 2]), rest);
  }
  Node *created = splits ? text_node(r, part) : NULL;
  if (splits && parent(node)) {
    insert_node(r, parent(node), created, next(node), NULL);
  }
  ranges_text(r, node, from, to, rest.heap->length - (splits ? 0 : length - to),
              created);
  set_data(r, node, zx_join_strings(r, text_slice(r, text, 0, from), rest));
  return splits ? created->self : zx_void();
}
