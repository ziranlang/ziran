#include "internal.h"
#include "syntax.h"
#include <strings.h>

/* WHATWG Compat legacy name aliases and CSS Gaps legacy grid names.
 * Canonicalize only listed aliases, never arbitrary prefixed properties. */
const char *css_property_name(const char *name) {
  if (*name == '-' && !strncasecmp(name, "-webkit-", 8)) {
    static const char *const aliases[] = {"animation",
                                          "animation-delay",
                                          "animation-direction",
                                          "animation-duration",
                                          "animation-fill-mode",
                                          "animation-iteration-count",
                                          "animation-name",
                                          "animation-play-state",
                                          "animation-timing-function",
                                          "transition",
                                          "transition-delay",
                                          "transition-duration",
                                          "transition-property",
                                          "transition-timing-function",
                                          "background-clip",
                                          "background-origin",
                                          "background-size",
                                          "align-content",
                                          "align-items",
                                          "align-self",
                                          "justify-content",
                                          "order",
                                          "flex",
                                          "flex-basis",
                                          "flex-direction",
                                          "flex-flow",
                                          "flex-grow",
                                          "flex-shrink",
                                          "flex-wrap",
                                          "box-sizing",
                                          "transform",
                                          "transform-origin",
                                          "box-shadow",
                                          "border-radius",
                                          "border-top-left-radius",
                                          "border-top-right-radius",
                                          "border-bottom-left-radius",
                                          "border-bottom-right-radius"};
    for (size_t i = 0; i < sizeof aliases / sizeof *aliases; i++) {
      if (!strcasecmp(name + 8, aliases[i])) {
        return aliases[i];
      }
    }
  } else if ((*name == 'g' || *name == 'G') && !strncasecmp(name, "grid-", 5) &&
             (!strcasecmp(name + 5, "gap") || !strcasecmp(name + 5, "row-gap") ||
              !strcasecmp(name + 5, "column-gap"))) {
    return name + 5;
  }
  return name;
}

/* Split declaration tokens once, independently of their eventual property
 * grammar. Delimiters inside strings/functions are values, not separators. */
int css_declaration(const char **cursor, CssDeclaration *out) {
  while (**cursor) {
    char text[CSS_MAX_DECLS];
    size_t used = 0;
    int depth = 0, valid = 1;
    char quote = 0;
    const char *p = *cursor;
    for (; *p; p++) {
      if (!quote && p[0] == '/' && p[1] == '*') {
        p += 2;
        while (*p && !(p[0] == '*' && p[1] == '/')) {
          p++;
        }
        if (!*p) {
          valid = 0;
          break;
        }
        p++;
        if (used + 1 < sizeof text) {
          text[used++] = ' ';
        } else {
          valid = 0;
        }
        continue;
      }
      if (!quote && !depth && *p == ';') {
        break;
      }
      if (used + 1 < sizeof text) {
        text[used++] = *p;
      } else {
        valid = 0;
      }
      if (*p == '\\' && p[1]) {
        p++;
        if (used + 1 < sizeof text) {
          text[used++] = *p;
        } else {
          valid = 0;
        }
        continue;
      }
      if (quote) {
        if (*p == quote) {
          quote = 0;
        }
        continue;
      }
      if (*p == '\'' || *p == '"') {
        quote = *p;
        continue;
      }
      if (*p == '(' || *p == '[' || *p == '{') {
        depth++;
      }
      if (*p == ')' || *p == ']' || *p == '}') {
        if (!depth) {
          valid = 0;
        } else {
          depth--;
        }
      }
    }
    *cursor = *p ? p + 1 : p;
    text[used] = 0;
    if (!valid || quote || depth) {
      continue;
    }
    char *colon = strchr(text, ':');
    if (!colon) {
      continue;
    }
    *colon = 0;
    char *name = trim(text), *value = trim(colon + 1);
    const char *name_end = name;
    if (!css_ident_read(&name_end, out->name, sizeof out->name) || *name_end) {
      continue;
    }
    /* Only top-level !important is an annotation. A quoted or nested bang
     * remains part of a custom property's token stream. */
    char *bang = NULL;
    int bangs = 0;
    depth = 0;
    quote = 0;
    for (char *q = value; *q; q++) {
      if (*q == '\\' && q[1]) {
        q++;
        continue;
      }
      if (quote) {
        if (*q == quote) {
          quote = 0;
        }
        continue;
      }
      if (*q == '\'' || *q == '"') {
        quote = *q;
        continue;
      }
      if (*q == '(' || *q == '[' || *q == '{') {
        depth++;
      } else if (*q == ')' || *q == ']' || *q == '}') {
        depth--;
      } else if (!depth && *q == '!') {
        bang = q;
        bangs++;
      }
    }
    out->important = bang && !strcasecmp(trim(bang + 1), "important");
    if (bangs && (!out->important || bangs != 1)) {
      continue;
    }
    if (out->important) {
      *bang = 0;
      value = trim(value);
    }
    if (!*value || strlen(value) >= sizeof out->value) {
      continue;
    }
    strcpy(out->value, value);
    return 1;
  }
  return 0;
}
