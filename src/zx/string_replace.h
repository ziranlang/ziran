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

static int regexp_replace(ZxRuntime *, ZxValue, ZxValue, ZxValue, int, ZxValue *);

static void substitute(Replacement *out, ZxValue replacement, ZxValue input, size_t at,
                       size_t end, ZxValue captures, ZxValue groups) {
  const uint16_t *pattern = replacement.heap->text;
  const uint16_t *source = input.heap->text;
  size_t length = replacement.heap->length, start = 0;
  for (size_t i = 0; i + 1 < length; i++) {
    if (pattern[i] != '$') {
      continue;
    }
    uint16_t token = pattern[i + 1];
    if (captures.type == ZX_ARRAY && token >= '0' && token <= '9') {
      size_t index = token - '0', last = i + 1;
      if (i + 2 < length && pattern[i + 2] >= '0' && pattern[i + 2] <= '9') {
        size_t pair = index * 10 + pattern[i + 2] - '0';
        if (pair < captures.heap->length) {
          index = pair;
          last++;
        }
      }
      if (!index || index >= captures.heap->length) {
        continue;
      }
      emit_units(out, pattern + start, i - start);
      ZxValue group = captures.heap->items[index];
      if (group.type == ZX_STRING) {
        emit_units(out, group.heap->text, group.heap->length);
      }
      i = last;
      start = i + 1;
      continue;
    }
    if (groups.type == ZX_OBJECT && token == '<') {
      size_t last = i + 2;
      while (last < length && pattern[last] != '>') {
        last++;
      }
      if (last == length) {
        continue;
      }
      emit_units(out, pattern + start, i - start);
      size_t size = last - i - 2;
      for (size_t j = 0; j < groups.heap->length; j++) {
        ZxValue key = groups.heap->keys[j], group = groups.heap->items[j];
        if (group.type == ZX_STRING && key.heap->length == size &&
            !memcmp(key.heap->text, pattern + i + 2, size * sizeof *pattern)) {
          emit_units(out, group.heap->text, group.heap->length);
          break;
        }
      }
      i = last;
      start = i + 1;
      continue;
    }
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
        substitute(&out, replacement, input, at, copied, zx_void(), zx_void());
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
