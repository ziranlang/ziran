#include <math.h>
#include <stdlib.h>

static int matches_placeholder(Type *type, const char *text, size_t length) {
  switch (type->kind) {
  case TYPE_ANY:
  case ZX_STRING:
    return 1;
  case TYPE_LITERAL:
    return strlen(type->name) == length && !memcmp(type->name, text, length);
  case TYPE_UNION:
    return matches_placeholder(type->element, text, length) ||
           matches_placeholder(type->result, text, length);
  case ZX_BOOLEAN:
    return (length == 4 && !memcmp(text, "true", 4)) ||
           (length == 5 && !memcmp(text, "false", 5));
  case ZX_NULL:
    return length == 4 && !memcmp(text, "null", 4);
  case ZX_VOID:
    return length == 9 && !memcmp(text, "undefined", 9);
  case ZX_NUMBER: {
    if (!length) {
      return 0;
    }
    char *part = malloc(length + 1);
    if (!part) {
      zx_error("out of memory");
    }
    memcpy(part, text, length);
    part[length] = 0;
    char *end;
    double value = strtod(part, &end);
    int matches = isfinite(value) && end == part + length;
    free(part);
    return matches;
  }
  default:
    return 0;
  }
}

/* Match literal separators in order. Adjacent placeholders consume one
 * character each until the final placeholder or a non-empty separator. */
static int matches_template(Node *span, const char *text) {
  while (span) {
    size_t length = strlen(span->text);
    if (strncmp(text, span->text, length)) {
      return 0;
    }
    text += length;
    if (!span->next) {
      return !*text;
    }
    const char *end;
    if (*span->next->text) {
      end = strstr(text, span->next->text);
    } else if (!span->next->next) {
      end = text + strlen(text);
    } else {
      if (!*text) {
        return 0;
      }
      end = text + 1;
      while (((unsigned char)*end & 0xc0) == 0x80) {
        end++;
      }
    }
    if (!end || !matches_placeholder(span->type, text, end - text)) {
      return 0;
    }
    text = end;
    span = span->next;
  }
  return !*text;
}
