#include "internal.h"
#include "supports.h"
#include "../bidi.h"
#include <limits.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

/* Of the ways to wrap, only `balance` differs from the usual one here. */
int css_text_wrap(const char *p, const char *v, Style *s, const Style *parent) {
  if (strcasecmp(p, "text-wrap") && strcasecmp(p, "text-wrap-style")) {
    return 0;
  }
  if (!css_property_grammar(p, v)) {
    return -1;
  }
  const size_t length = strlen(v), word = strlen("balance");
  s->balanced = !strcasecmp(v, "inherit") || !strcasecmp(v, "unset")
                    ? parent && parent->balanced
                    : length >= word && (!strncasecmp(v, "balance", word) ||
                                         !strcasecmp(v + length - word, "balance"));
  return 1;
}

/* Both ways to clamp lines set the same values, so the later one counts. */
int css_clamp_property(const char *p, const char *v, Style *s, const Style *parent) {
  static const Style initial;
  int same = !strcasecmp(v, "inherit");
  const Style *from = same && parent ? parent : &initial;
  int reset = same || !strcasecmp(v, "initial") || !strcasecmp(v, "unset") ||
              !strcasecmp(v, "revert");
  if (reset || !strcasecmp(v, "none")) {
    s->line_clamp = from->line_clamp;
    s->clamp_kind = from->clamp_kind;
    return 1;
  }
  char *end;
  long lines = strtol(v, &end, 10);
  int kind = *p == '-' ? CLAMP_OLD : CLAMP_ELLIPSIS;
  if (end == v || lines < 1) {
    return 0;
  }
  if (kind == CLAMP_ELLIPSIS && !strcasecmp(end, " no-ellipsis")) {
    kind = CLAMP_BARE;
  } else if (*end && (kind == CLAMP_OLD || strcasecmp(end, " ellipsis"))) {
    return 0;
  }
  s->line_clamp = (unsigned short)(lines > USHRT_MAX ? USHRT_MAX : lines);
  s->clamp_kind = (unsigned char)kind;
  return 1;
}

int css_text_property(const char *p, const char *v, Style *s) {
  if (!strcasecmp(p, "line-height")) {
    if (!strcmp(v, "normal")) {
      s->line_height = -1;
      s->line_height_relative = 0;
    } else {
      /* Unitless numbers are multipliers; em resolves to a fixed pixel height for
       * this element, and a percentage once its font size is known. */
      char *end;
      double unitless = ascii_strtod(v, &end);
      if (end != v && !*end && unitless >= 0 && isfinite(unitless)) {
        s->line_height = (float)unitless;
        s->line_height_relative = 1;
      } else {
        int mode;
        double n;
        if (!css_parse_length_float(v, &mode, &n, 0, 1) || n < 0) {
          return 0;
        }
        if (mode == STYLE_PERCENT) {
          s->line_height = (float)(n / 100.0);
          s->line_height_relative = LINE_HEIGHT_PERCENT;
        } else if (mode == STYLE_PX) {
          s->line_height = (float)n;
          s->line_height_relative = 0;
        } else {
          return 0;
        }
      }
    }
    s->flags |= STYLE_LINE_HEIGHT;
  } else if (!strcasecmp(p, "letter-spacing")) {
    if (!strcmp(v, "normal")) {
      s->letter_spacing = 0;
    } else {
      int mode;
      double n;
      if (!css_parse_length_float(v, &mode, &n, 0, 0) || mode != STYLE_PX) {
        return 0;
      }
      s->letter_spacing = (float)n;
    }
    s->flags |= STYLE_LETTER_SPACING;
  } else if (!strcasecmp(p, "white-space")) {
    if (!strcasecmp(v, "normal") || !strcasecmp(v, "initial")) {
      s->white_space = WHITE_SPACE_NORMAL;
    } else if (!strcasecmp(v, "nowrap")) {
      s->white_space = WHITE_SPACE_NOWRAP;
    } else if (!strcasecmp(v, "pre")) {
      s->white_space = WHITE_SPACE_PRE;
    } else if (!strcasecmp(v, "pre-wrap")) {
      s->white_space = WHITE_SPACE_PRE_WRAP;
    } else if (!strcasecmp(v, "pre-line")) {
      s->white_space = WHITE_SPACE_PRE_LINE;
    } else if (!strcasecmp(v, "unset")) {
      s->white_space = WHITE_SPACE_NORMAL;
    } else {
      return 0;
    }
  } else if (!strcasecmp(p, "overflow-wrap") || !strcasecmp(p, "word-wrap")) {
    if (!strcasecmp(v, "normal") || !strcasecmp(v, "initial")) {
      s->overflow_wrap = OVERFLOW_WRAP_NORMAL;
    } else if (!strcasecmp(v, "break-word")) {
      s->overflow_wrap = OVERFLOW_WRAP_BREAK_WORD;
    } else if (!strcasecmp(v, "anywhere")) {
      s->overflow_wrap = OVERFLOW_WRAP_ANYWHERE;
    } else {
      return 0;
    }
  } else if (!strcasecmp(p, "word-break")) {
    if (!strcasecmp(v, "normal") || !strcasecmp(v, "initial") ||
        !strcasecmp(v, "auto-phrase")) {
      s->word_break = WORD_BREAK_NORMAL;
    } else if (!strcasecmp(v, "break-all")) {
      s->word_break = WORD_BREAK_ALL;
    } else if (!strcasecmp(v, "keep-all")) {
      s->word_break = WORD_BREAK_KEEP_ALL;
    } else if (!strcasecmp(v, "break-word")) {
      s->word_break = WORD_BREAK_WORD;
    } else {
      return 0;
    }
  } else if (!strcasecmp(p, "text-overflow")) {
    if (!strcasecmp(v, "clip") || !strcasecmp(v, "initial") ||
        !strcasecmp(v, "unset")) {
      s->text_overflow = TEXT_OVERFLOW_CLIP;
    } else if (!strcasecmp(v, "ellipsis")) {
      s->text_overflow = TEXT_OVERFLOW_ELLIPSIS;
    } else {
      return 0;
    }
  } else if (!strcasecmp(p, "text-align")) {
    static const char *const names[] = {"start", "center", "right", "left", "end"};
    unsigned i = 0;
    while (i < sizeof names / sizeof *names && strcmp(v, names[i])) {
      i++;
    }
    if (i == sizeof names / sizeof *names) {
      return 0;
    }
    s->text_align = (unsigned char)i;
    s->flags |= STYLE_TEXT_ALIGN;
  } else {
    return 0;
  }
  return 1;
}

int css_text_base(const Style *s) {
  return s->unicode_bidi == UNICODE_BIDI_PLAINTEXT ? BIDI_AUTO
         : s->text_direction                       ? BIDI_RTL
                                                   : BIDI_LTR;
}

int css_text_align(const Style *s) {
  return text_align_side(s->text_align, s->text_direction);
}
