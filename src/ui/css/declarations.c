#include "internal.h"
#include "syntax.h"
#include <string.h>
#include <strings.h>

/* WHATWG Compat legacy name aliases and CSS Gaps legacy grid names.
 * Canonicalize only listed aliases, never arbitrary prefixed properties. */
const char *css_property_name(const char *name) {
  if (*name == '-' && !strncasecmp(name, "-webkit-", 8)) {
    /* Index by suffix length so unrelated prefixed names, including the
     * legacy box mappings, do not scan every alias. */
    static const char *const aliases[][7] = {
        [4] = {"flex", "mask"},
        [5] = {"order"},
        [6] = {"filter"},
        [9] = {"animation", "flex-flow", "flex-grow", "flex-wrap", "mask-clip",
               "mask-size", "transform"},
        [10] = {"align-self", "appearance", "box-shadow", "box-sizing", "flex-basis",
                "mask-image", "transition"},
        [11] = {"align-items", "flex-shrink", "mask-origin", "mask-repeat",
                "perspective", "user-select"},
        [13] = {"align-content", "border-radius", "mask-position"},
        [14] = {"animation-name", "flex-direction", "mask-composite"},
        [15] = {"animation-delay", "background-clip", "background-size",
                "justify-content", "transform-style"},
        [16] = {"text-size-adjust", "transform-origin", "transition-delay"},
        [17] = {"background-origin"},
        [18] = {"animation-duration", "perspective-origin"},
        [19] = {"animation-direction", "animation-fill-mode", "backface-visibility",
                "transition-duration", "transition-property"},
        [20] = {"animation-play-state"},
        [22] = {"border-top-left-radius"},
        [23] = {"border-top-right-radius"},
        [25] = {"animation-iteration-count", "animation-timing-function",
                "border-bottom-left-radius"},
        [26] = {"border-bottom-right-radius", "transition-timing-function"},
    };
    const char *suffix = name + 8;
    if ((*suffix | 0x20) == 'm' && !strncasecmp(suffix, "mask-box-image", 14)) {
      static const char *const borders[] = {"mask-border",        "mask-border-outset",
                                            "mask-border-repeat", "mask-border-slice",
                                            "mask-border-source", "mask-border-width"};
      for (size_t i = 0; i < sizeof borders / sizeof *borders; i++) {
        if (!strcasecmp(suffix + sizeof "mask-box-image" - 1,
                        borders[i] + sizeof "mask-border" - 1)) {
          return borders[i];
        }
      }
    }
    size_t length = strlen(suffix);
    if (length < sizeof aliases / sizeof *aliases) {
      for (size_t i = 0; i < sizeof aliases[0] / sizeof aliases[0][0]; i++) {
        const char *entry = aliases[length][i];
        if (!entry) {
          break;
        }
        if ((*suffix | 0x20) == *entry && !strcasecmp(suffix, entry)) {
          return entry;
        }
      }
    }
  } else if ((*name == 'f' || *name == 'F') && !strcasecmp(name, "font-stretch")) {
    return "font-width";
  } else if ((*name == 'w' || *name == 'W') && !strcasecmp(name, "word-wrap")) {
    return "overflow-wrap";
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
