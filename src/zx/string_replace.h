/* Measure substitutions before allocating the result. Guest callbacks run only
 * in the first pass and their strings remain reachable across later calls. */
typedef struct {
  uint16_t *text;
  size_t length;
} Replacement;

static void emit_units(Replacement *out, const uint16_t *text, size_t size) {
  if (size > ZX_STRING_LIMIT - out->length) {
    zx_error("replacement string is too long");
  }
  if (out->text && size) {
    memcpy(out->text + out->length, text, size * sizeof *text);
  }
  out->length += size;
}

static void substitute(Replacement *out, ZxValue replacement, ZxValue input, size_t at,
                       size_t end) {
  const uint16_t *pattern = replacement.heap->text;
  const uint16_t *source = input.heap->text;
  size_t length = replacement.heap->length, start = 0;
  for (size_t i = 0; i + 1 < length; i++) {
    if (pattern[i] != '$') {
      continue;
    }
    uint16_t token = pattern[i + 1];
    if (token != '$' && token != '&' && token != '`' && token != '\'') {
      continue;
    }
    emit_units(out, pattern + start, i - start);
    if (token == '$') {
      emit_units(out, pattern + i, 1);
    } else if (token == '&') {
      emit_units(out, source + at, end - at);
    } else if (token == '`') {
      emit_units(out, source, at);
    } else {
      emit_units(out, source + end, input.heap->length - end);
    }
    start = ++i + 1;
  }
  emit_units(out, pattern + start, length - start);
}

static ZxValue string_replace(ZxRuntime *r, ZxValue input, ZxValue match,
                              ZxValue replacement, int all) {
  const uint16_t *text = input.heap->text;
  size_t length = input.heap->length, width = match.heap->length;
  int callback = replacement.type == ZX_FUNCTION;
  ZxValue live[] = {input, match, replacement,
                    callback ? zx_array(r, NULL, 0) : zx_void()};
  ZxRoots roots = {r->roots, live, 4};
  r->roots = &roots;
  ZxValue result = zx_void();
  for (int pass = 0; pass < 2; pass++) {
    Replacement out = {pass ? result.heap->text : NULL, 0};
    size_t copied = 0, index = 0;
    for (size_t at = 0; at <= length && width <= length - at;) {
      if (width && memcmp(text + at, match.heap->text, width * sizeof *text)) {
        at++;
        continue;
      }
      emit_units(&out, text + copied, at - copied);
      copied = at + width;
      if (callback) {
        if (!pass) {
          ZxValue call[] = {match, zx_number((double)at), input};
          size_t count = replacement.heap->builtin >= 0
                             ? zx_builtin_arity(replacement.heap->builtin)
                             : 3;
          if (count > 3) {
            zx_error("replacement callback requires too many arguments");
          }
          ZxValue value = zx_text(r, zx_call(r, replacement, call, count));
          zx_set(r, live[3], zx_number((double)index), value);
        }
        ZxValue part = live[3].heap->items[index++];
        emit_units(&out, part.heap->text, part.heap->length);
      } else {
        substitute(&out, replacement, input, at, copied);
      }
      if (!all) {
        break;
      }
      at += width ? width : 1;
    }
    emit_units(&out, text + copied, length - copied);
    if (!pass) {
      result = allocate_heap(r, ZX_STRING, out.length, true);
    }
  }
  r->roots = roots.parent;
  return result;
}
