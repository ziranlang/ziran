/* A channel belongs to its opening document. Dispatch takes a fresh clone per
 * listener and checks for close() again when the queued task runs. */
enum { BC_DOCUMENT, BC_NAME, BC_ORIGIN, BC_FIELDS, BC_CLOSED };

static ZxValue broadcast_delivery(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                  size_t count) {
  (void)args;
  (void)count;
  ZxValue *state = fn.heap->items[0].heap->items;
  if (!zx_truth(state[BC_CLOSED]) && !unwrap(state[BC_DOCUMENT])->closed) {
    notify_handler(r, state[BC_FIELDS], "onmessage", fn.heap->items[1]);
  }
  return zx_void();
}

static ZxValue broadcast_action(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                size_t count) {
  ZxValue channel = fn.heap->items[0], channels = host_state(r).heap->items[5];
  ZxValue *state = channel.heap->items;
  if (zx_truth(fn.heap->items[1])) {
    state[BC_CLOSED] = zx_boolean(1);
    for (size_t i = 0; i < channels.heap->length; i++) {
      if (channels.heap->items[i].heap == channel.heap) {
        remove_index(channels, i);
        break;
      }
    }
    return zx_void();
  }
  if (zx_truth(state[BC_CLOSED])) {
    dom_exception(r, "InvalidStateError", "channel is closed");
  }
  if (!count) {
    dom_exception(r, "TypeError", "message required");
  }
  ZxValue data = clone_value(r, args[0]);
  Node *owner = unwrap(state[BC_DOCUMENT]);
  for (size_t i = 0; i < channels.heap->length; i++) {
    ZxValue recipient = channels.heap->items[i];
    ZxValue *to = recipient.heap->items;
    Node *doc = unwrap(to[BC_DOCUMENT]);
    if (recipient.heap == channel.heap ||
        !zx_truth(zx_binary(r, 6, to[BC_NAME], state[BC_NAME])) ||
        !zx_truth(zx_binary(r, 6, to[BC_ORIGIN], state[BC_ORIGIN])) ||
        (doc != owner && (doc->opaque_origin || owner->opaque_origin))) {
      continue;
    }
    ZxValue event = new_event(r, "MessageEvent", zx_utf8(r, "message"), zx_void());
    put(r, event, "origin", state[BC_ORIGIN]);
    put(r, event, "data", clone_value(r, data));
    ZxValue pair[] = {recipient, event};
    document_task(r, to[BC_DOCUMENT], zx_native_closure(r, broadcast_delivery, pair, 2),
                  zx_array(r, NULL, 0), 0, 0, 0);
  }
  return zx_void();
}

static ZxValue broadcast_channel(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                 size_t count) {
  if (!count) {
    dom_exception(r, "TypeError", "channel name required");
  }
  Node *doc = unwrap(fn.heap->items[0]);
  ZxValue fields = zx_object(r, NULL, NULL, 0), name = zx_text(r, args[0]);
  ZxValue initial[] = {doc->self, name, url_part(r, document_url(r, doc), "origin"),
                       fields, zx_boolean(0)};
  ZxValue channel = zx_array(r, initial, 5);
  put(r, fields, "name", name);
  put(r, fields, "onmessage", zx_null());
  for (int i = 0; i < 2; i++) {
    ZxValue captures[] = {channel, zx_boolean(i)};
    put(r, fields, i ? "close" : "postMessage",
        zx_native_closure(r, broadcast_action, captures, 2));
  }
  push(r, host_state(r).heap->items[5], channel);
  return fields;
}

static ZxValue binary_string_codec(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                   size_t count) {
  if (!count) {
    dom_exception(r, "TypeError", "expected a binary string");
  }
  ZxValue input = zx_text(r, args[0]);
  if (zx_truth(fn.heap->items[0])) {
    ZxValue bytes = canvas_bytes(r, ZX_TA_U8, input.heap->length);
    for (size_t i = 0; i < input.heap->length; i++) {
      unsigned value = input.heap->text[i];
      if (value > 255) {
        dom_exception(r, "InvalidCharacterError", "expected Latin-1 characters");
      }
      zx_set(r, bytes, zx_number(i), zx_number(value));
    }
    return zx_method(r, bytes, zx_utf8(r, "toBase64"), NULL, 0);
  }
  ZxValue params[] = {zx_number(ZX_TA_U8), zx_number(ZX_TA_FROM_BASE64), input},
          decoded;
  if (!zx_protected_call(r, zx_builtin(r, ZX_BUILTIN_NUMERIC_ARRAY), params, 3,
                         &decoded)) {
    dom_exception(r, "InvalidCharacterError", "invalid base64 data");
  }
  size_t length = field(r, decoded, "length").number;
  uint16_t *units = malloc((length + 1) * sizeof *units);
  if (!units) {
    zx_error("out of memory");
  }
  for (size_t i = 0; i < length; i++) {
    units[i] = zx_get(r, decoded, zx_number(i)).number;
  }
  ZxValue result = zx_string(r, units, length);
  free(units);
  return result;
}

static void channel_globals(ZxRuntime *r, Node *doc, ZxValue fields) {
  put(r, fields, "BroadcastChannel",
      zx_native_closure(r, broadcast_channel, &doc->self, 1));
  for (int i = 0; i < 2; i++) {
    ZxValue encode = zx_boolean(i);
    put(r, fields, i ? "btoa" : "atob",
        zx_native_closure(r, binary_string_codec, &encode, 1));
  }
}
