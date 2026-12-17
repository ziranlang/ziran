/* String operations use UTF-16 code units, as the TS frontend does. */
#include "string_case.h"

static const ZxClass regexp_class;

static int string_regexp(ZxRuntime *r, ZxValue value) {
  if (!proxy_object(value)) {
    return 0;
  }
  ZxValue matcher = zx_get(r, value, well_known_key(r, "match"));
  return matcher.type != ZX_VOID ? zx_truth(matcher)
                                 : zx_userdata_data(value, &regexp_class) != NULL;
}

static size_t string_position(ZxRuntime *r, const ZxValue *args, size_t n, size_t index,
                              size_t initial, size_t length) {
  if (index >= n || args[index].type == ZX_VOID) {
    return initial;
  }
  long value = integer(r, args[index]);
  return value < 0 ? 0 : (size_t)value > length ? length : (size_t)value;
}

static ZxValue string_trim(ZxRuntime *r, ZxValue value, int left, int right,
                           int python) {
  const uint16_t *text = value.heap->text;
  size_t start = 0, end = value.heap->length;
  while (left && start < end &&
         (python ? python_space(text[start]) : string_space(text[start]))) {
    ++start;
  }
  while (right && end > start &&
         (python ? python_space(text[end - 1]) : string_space(text[end - 1]))) {
    --end;
  }
  return !start && end == value.heap->length && value.heap->builtin != ZX_HEAP_BYTES
             ? value
             : string_span(r, text + start, end - start);
}

/* Save the first few boundaries while counting. Longer rows scan only
   the remaining suffix twice. A split always owns its list, even when all
   the strings came from the weak index. */
static ZxValue string_words(ZxRuntime *r, ZxValue value, const uint16_t *s) {
  struct {
    size_t first, end;
  } spans[8];

  size_t length = value.heap->length, count = 0, at = 0;
  const size_t capacity = sizeof spans / sizeof *spans;
  while (at < length) {
    if (python_space(s[at])) {
      ++at;
      continue;
    }
    size_t first = at++;
    while (at < length && !python_space(s[at])) {
      ++at;
    }
    if (count < capacity) {
      spans[count].first = first;
      spans[count].end = at;
    }
    ++count;
  }
  ZxValue result = heap(r, ZX_ARRAY, count);
  for (size_t i = 0; i < count; ++i) {
    size_t start;
    if (i < capacity) {
      start = spans[i].first;
      at = spans[i].end;
    } else {
      while (at < length && python_space(s[at])) {
        ++at;
      }
      start = at;
      while (at < length && !python_space(s[at])) {
        ++at;
      }
    }
    result.heap->items[i] = at - start == length && s == value.heap->text
                                ? value
                                : string_span(r, s + start, at - start);
  }
  return result;
}

/* Both frontends search UTF-16 storage. Python reports a code point index
   while JavaScript reports a code unit index. */
static size_t string_find_units(const ZxHeap *s, const ZxHeap *part, size_t start) {
  size_t n = part->length;
  if (!n) {
    return start;
  }
  while (n <= s->length - start) {
    if (s->text[start] == part->text[0] &&
        (n == 1 || !memcmp(s->text + start, part->text, n * sizeof(uint16_t)))) {
      return start;
    }
    ++start;
  }
  return SIZE_MAX;
}

/* A nonempty literal delimiter consumes the whole match. Save short rows'
   boundaries on the stack and allocate the final dense array exactly once.
   Longer rows rescan only the portion beyond the saved boundaries. */
static ZxValue string_fields(ZxRuntime *r, ZxValue value, ZxValue delimiter,
                             size_t limit) {
  const ZxHeap *s = value.heap, *part = delimiter.heap;
  size_t ends[8], start = 0, count = 0;
  while (count < limit) {
    size_t at = string_find_units(s, part, start);
    if (count < sizeof ends / sizeof *ends) {
      ends[count] = at;
    }
    ++count;
    if (at == SIZE_MAX) {
      break;
    }
    start = at + part->length;
  }
  ZxValue result = heap(r, ZX_ARRAY, count);
  start = 0;
  for (size_t i = 0; i < count; ++i) {
    size_t at =
        i < sizeof ends / sizeof *ends ? ends[i] : string_find_units(s, part, start);
    size_t end = at == SIZE_MAX ? s->length : at;
    result.heap->items[i] = !start && at == SIZE_MAX && s->builtin != ZX_HEAP_BYTES
                                ? value
                                : string_span(r, s->text + start, end - start);
    if (at == SIZE_MAX) {
      break;
    }
    start = at + part->length;
  }
  return result;
}

/* The guard supplies exactly one positional argument. Other receiver and
   argument types retain the ordinary Python method dispatch. */
int zx_plain_string_arg(ZxRuntime *r, ZxValue value, ZxValue name, ZxValue arg,
                        ZxValue *out) {
  const ZxHeap *s = value.heap;
  if (s->builtin == ZX_HEAP_BYTES || arg.type != ZX_STRING ||
      arg.heap->builtin == ZX_HEAP_BYTES) {
    return 0;
  }
  const ZxHeap *part = arg.heap;
  if (named(name, "split") && part->length) {
    *out = string_fields(r, value, arg, SIZE_MAX);
  } else if (named(name, "startswith") || named(name, "endswith")) {
    size_t n = part->length;
    size_t offset = name.heap->text[0] == 'e' && n <= s->length ? s->length - n : 0;
    *out = zx_boolean(n <= s->length &&
                      !memcmp(s->text + offset, part->text, n * sizeof(uint16_t)));
  } else if (named(name, "find")) {
    size_t at = string_find_units(s, part, 0);
    *out = zx_number(at == SIZE_MAX ? -1 : (double)codepoint_count(s, at));
  } else {
    return 0;
  }
  return 1;
}

/* Private zero-argument string methods lowered by the Python frontend. */
int zx_plain_string_call(ZxRuntime *r, ZxValue value, ZxValue name, ZxValue *out) {
  if (value.heap->builtin == ZX_HEAP_BYTES) {
    return 0;
  }
  if (named(name, "strip")) {
    *out = string_trim(r, value, 1, 1, 1);
  } else if (named(name, "split")) {
    *out = string_words(r, value, value.heap->text);
  } else if (named(name, "lower") || named(name, "upper")) {
    *out = string_case(r, value, name.heap->text[0] == 'u', CASE_DEFAULT);
  } else {
    return 0;
  }
  return 1;
}

/* ASCII case changes preserve whitespace and only the last case mapping
   matters. Keep short intermediate text in private storage. A trailing
   whitespace split consumes both edges even without an explicit strip. */
static int plain_chain(ZxRuntime *r, ZxValue value, const ZxValue *names, size_t count,
                       ZxValue *result) {
  uint16_t mapped[256];
  size_t length = value.heap->length;
  if (value.heap->builtin == ZX_HEAP_BYTES || length > sizeof mapped / sizeof *mapped) {
    return 0;
  }
  unsigned first = 0;
  int strip = 0, split = 0;
  for (size_t i = 0; i < count; ++i) {
    if (named(names[i], "lower")) {
      first = 'A';
    } else if (named(names[i], "upper")) {
      first = 'a';
    } else if (named(names[i], "strip")) {
      strip = 1;
    } else if (i + 1 == count && named(names[i], "split")) {
      split = 1;
    } else {
      return 0;
    }
  }
  const uint16_t *s = value.heap->text;
  if (first) {
    if (!zx_ascii_case_units(s, length, first, mapped)) {
      return 0;
    }
    s = mapped;
  }
  if (split) {
    *result = string_words(r, value, s);
  } else if (!first) {
    *result = string_trim(r, value, 1, 1, 1);
  } else {
    size_t start = 0;
    while (strip && start < length && python_space(s[start])) {
      ++start;
    }
    while (strip && length > start && python_space(s[length - 1])) {
      --length;
    }
    *result = string_span(r, s + start, length - start);
  }
  return 1;
}

ZxValue zx_text_chain(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t n) {
  ZxValue result;
  if (args[0].type == ZX_STRING && r->depth < 504 && !r->lua_debug_event &&
      plain_chain(r, args[0], args + 1, n - 2, &result)) {
    return result;
  }
  /* Dynamic receivers may change type or call user code at every step.
     Keep each intermediate alive through the next call and its safepoints. */
  ZxValue call[] = {args[0], zx_void(), args[n - 1]};
  ZxRoots roots = {r->roots, call, 3};
  r->roots = &roots;
  for (size_t i = 1; i + 1 < n; ++i) {
    call[1] = args[i];
    call[0] = zx_guarded(r, ZX_GUARD_MEMBER, fn, call, 3);
  }
  r->roots = roots.parent;
  return call[0];
}

/* Limit constructed strings before multiplying a repetition count or allocating
 * a guest-controlled amount of memory. Lengths are UTF-16 code units. */
#define ZX_STRING_LIMIT ((size_t)0x1fffffe8)
#include "string_replace.h"

static ZxValue string_fill(ZxRuntime *r, ZxValue value, ZxValue fill, size_t count,
                           int start) {
  size_t length = value.heap->length, width = fill.heap->length;
  if (!count || !width) {
    return value;
  }
  if (length > ZX_STRING_LIMIT || count > ZX_STRING_LIMIT - length) {
    numeric_range_error(r, "invalid string length");
  }
  ZxValue result = allocate_heap(r, ZX_STRING, length + count, true);
  memcpy(result.heap->text + (start ? count : 0), value.heap->text,
         length * sizeof(uint16_t));
  uint16_t *out = result.heap->text + (start ? 0 : length);
  size_t used = count < width ? count : width;
  memcpy(out, fill.heap->text, used * sizeof *out);
  while (used < count) {
    size_t n = count - used < used ? count - used : used;
    memcpy(out + used, out, n * sizeof *out);
    used += n;
  }
  return result;
}

static ZxValue string_concat(ZxRuntime *r, ZxValue value, const ZxValue *args,
                             size_t count) {
  size_t total = value.heap->length;
  ZxValue parts = heap(r, ZX_ARRAY, count);
  ZxRoots roots = {r->roots, &parts, 1};
  r->roots = &roots;
  for (size_t i = 0; i < count; i++) {
    ZxValue part = parts.heap->items[i] = zx_text(r, args[i]);
    if (total > ZX_STRING_LIMIT || part.heap->length > ZX_STRING_LIMIT - total) {
      numeric_range_error(r, "invalid string length");
    }
    total += part.heap->length;
  }
  ZxValue result = allocate_heap(r, ZX_STRING, total, true);
  size_t at = 0;
  for (size_t i = 0; i <= count; i++) {
    ZxValue part = i ? parts.heap->items[i - 1] : value;
    memcpy(result.heap->text + at, part.heap->text,
           part.heap->length * sizeof(uint16_t));
    at += part.heap->length;
  }
  r->roots = roots.parent;
  return result;
}

static ZxValue well_formed(ZxRuntime *r, ZxValue value, int repair) {
  ZxValue result = value;
  const uint16_t *text = value.heap->text;
  size_t length = value.heap->length;
  for (size_t i = 0; i < length; i++) {
    if (zx_text_pair_at(text, length, i)) {
      i++;
    } else if (text[i] >= 0xd800 && text[i] <= 0xdfff) {
      if (!repair) {
        return zx_boolean(0);
      }
      if (result.heap == value.heap) {
        result = zx_string(r, text, length);
      }
      result.heap->text[i] = 0xfffd;
    }
  }
  return repair ? result : zx_boolean(1);
}

static int zx_string_method(ZxRuntime *r, ZxValue value, ZxValue name,
                            const ZxValue *args, size_t n, ZxValue *result) {
  size_t length = value.heap->length;
  const uint16_t *text = value.heap->text;
  int upper = named(name, "toUpperCase") || named(name, "toLocaleUpperCase");
  if (upper || named(name, "toLowerCase") || named(name, "toLocaleLowerCase")) {
    int localized =
        named(name, "toLocaleLowerCase") || named(name, "toLocaleUpperCase");
    *result = string_case(r, value, upper,
                          localized && n ? case_language(first_locale(r, args[0]))
                                         : CASE_DEFAULT);
    return 1;
  }
  if (named(name, "valueOf")) {
    *result = value;
    return 1;
  }
  if (named(name, "at") || named(name, "codePointAt")) {
    int relative = named(name, "at");
    long index = n && args[0].type != ZX_VOID ? integer(r, args[0]) : 0;
    if (relative && index < 0 && length <= LONG_MAX) {
      index += (long)length;
    }
    size_t at = (size_t)index;
    *result = index < 0 || at >= length ? zx_void()
              : relative                ? string_span(r, text + at, 1)
                         : zx_number(zx_text_next_point(text, length, &at));
    return 1;
  }
  if (named(name, "isWellFormed") || named(name, "toWellFormed")) {
    *result = well_formed(r, value, named(name, "toWellFormed"));
    return 1;
  }
  if (named(name, "concat")) {
    *result = string_concat(r, value, args, n);
    return 1;
  }
  if (named(name, "lastIndexOf")) {
    ZxValue search = zx_text(r, n ? args[0] : zx_void());
    ZxRoots roots = {r->roots, &search, 1};
    r->roots = &roots;
    size_t width = search.heap->length;
    double position = n > 1 ? property_number(r, args[1]) : NAN;
    size_t from = isnan(position) || position >= length ? length
                  : position <= 0                       ? 0
                                                        : (size_t)position;
    *result = zx_number(-1);
    if (width <= length) {
      size_t at = from > length - width ? length - width : from;
      for (;;) {
        if (!memcmp(text + at, search.heap->text, width * sizeof *text)) {
          *result = zx_number((double)at);
          break;
        }
        if (!at--) {
          break;
        }
      }
    }
    r->roots = roots.parent;
    return 1;
  }
  if (named(name, "repeat")) {
    long count = n && args[0].type != ZX_VOID ? integer(r, args[0]) : 0;
    if (count < 0 || (n && isinf(args[0].number)) ||
        (length && (size_t)count > ZX_STRING_LIMIT / length)) {
      numeric_range_error(r, "invalid repetition count");
    }
    *result = string_fill(r, zx_utf8(r, ""), value, length * (size_t)count, 0);
    return 1;
  }
  if (named(name, "padStart") || named(name, "padEnd")) {
    long width = n && args[0].type != ZX_VOID ? integer(r, args[0]) : 0;
    ZxValue fill =
        n < 2 || args[1].type == ZX_VOID ? zx_utf8(r, " ") : zx_text(r, args[1]);
    *result = width <= 0 || (size_t)width <= length
                  ? value
                  : string_fill(r, value, fill, (size_t)width - length,
                                named(name, "padStart"));
    return 1;
  }
  if (named(name, "replace") || named(name, "replaceAll")) {
    ZxValue search = n ? args[0] : zx_void();
    ZxValue replacement = n > 1 ? args[1] : zx_void();
    int all = named(name, "replaceAll");
    if (proxy_object(search)) {
      if (all && zx_truth(zx_get(r, search, well_known_key(r, "match")))) {
        ZxValue flags = zx_get(r, search, zx_utf8(r, "flags"));
        if (flags.type == ZX_VOID || flags.type == ZX_NULL) {
          property_error(r, "expected regular expression flags");
        }
        flags = zx_text(r, flags);
        size_t i = 0;
        while (i < flags.heap->length && flags.heap->text[i] != 'g') {
          i++;
        }
        if (i == flags.heap->length) {
          property_error(r, "replaceAll requires a global regular expression");
        }
      }
      ZxValue method = zx_get(r, search, well_known_key(r, "replace"));
      if (method.type != ZX_VOID && method.type != ZX_NULL) {
        ZxValue params[] = {value, replacement};
        *result = invoke_with_receiver(r, method, search, params, 2);
        return 1;
      }
    }
    search = zx_text(r, search);
    ZxRoots roots = {r->roots, &search, 1};
    r->roots = &roots;
    if (replacement.type != ZX_FUNCTION) {
      replacement = zx_text(r, replacement);
    }
    *result = string_replace(r, value, search, replacement, all);
    r->roots = roots.parent;
    return 1;
  }
  if ((named(name, "trim") || named(name, "trimStart") || named(name, "trimEnd")) &&
      !n) {
    *result =
        string_trim(r, value, !named(name, "trimEnd"), !named(name, "trimStart"), 0);
    return 1;
  }
  if (named(name, "fixed")) {
    ZxValue parts[] = {value, zx_utf8(r, "</tt>")};
    *result = string_concat(r, zx_utf8(r, "<tt>"), parts, 2);
    return 1;
  }
  if (named(name, "substr")) {
    /* The second argument counts UTF-16 code units from the resolved start.
     * Clamp it before addition so even an infinite count remains in range. */
    long offset = n ? integer(r, args[0]) : 0;
    if (offset < 0) {
      offset += (long)length;
    }
    size_t start = offset < 0 ? 0 : (size_t)offset > length ? length : (size_t)offset;
    size_t count = string_position(r, args, n, 1, length - start, length - start);
    *result = string_span(r, text + start, count);
    return 1;
  }
  if (named(name, "substring") && n <= 2) {
    size_t start = string_position(r, args, n, 0, 0, length);
    size_t end = string_position(r, args, n, 1, length, length);
    if (start > end) {
      size_t swap = start;
      start = end;
      end = swap;
    }
    *result = string_span(r, text + start, end - start);
    return 1;
  }
  if (named(name, "startsWith") || named(name, "endsWith")) {
    ZxValue search = n ? args[0] : zx_void();
    if (string_regexp(r, search)) {
      property_error(r, "regular expression is not a string search value");
    }
    search = zx_text(r, search);
    ZxRoots roots = {r->roots, &search, 1};
    r->roots = &roots;
    size_t count = search.heap->length;
    int end = named(name, "endsWith");
    size_t position = string_position(r, args, n, 1, end ? length : 0, length);
    int fits = end ? count <= position : count <= length - position;
    size_t offset = end && fits ? position - count : position;
    *result = zx_boolean(
        fits && !memcmp(text + offset, search.heap->text, count * sizeof *text));
    r->roots = roots.parent;
    return 1;
  }
  if (named(name, "split")) {
    ZxValue delimiter = n ? args[0] : zx_void();
    ZxValue bound = n > 1 ? args[1] : zx_void();
    if (proxy_object(delimiter)) {
      ZxValue method = zx_get(r, delimiter, well_known_key(r, "split"));
      if (method.type != ZX_VOID && method.type != ZX_NULL) {
        ZxValue params[] = {value, bound};
        *result = invoke_with_receiver(r, method, delimiter, params, 2);
        return 1;
      }
    }
    uint32_t limit =
        bound.type == ZX_VOID ? UINT32_MAX : uint32(property_number(r, bound));
    if (delimiter.type != ZX_VOID) {
      delimiter = zx_text(r, delimiter);
    }
    if (!limit) {
      *result = heap(r, ZX_ARRAY, 0);
    } else if (delimiter.type == ZX_VOID) {
      *result = zx_array(r, &value, 1);
    } else if (delimiter.heap->length) {
      *result = string_fields(r, value, delimiter, limit);
    } else {
      size_t count = length < limit ? length : limit;
      *result = heap(r, ZX_ARRAY, count);
      for (size_t at = 0; at < count; ++at) {
        result->heap->items[at] = string_span(r, text + at, 1);
      }
    }
    return 1;
  }
  return 0;
}
