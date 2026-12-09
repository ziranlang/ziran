#include "internal.h"
#include <math.h>
#include <strings.h>

static int length(const char *s, float *result, int *relative) {
  char *end;
  float n = ascii_strtof(s, &end);
  if (end == s || !isfinite(n)) {
    return 0;
  }
  *relative = !*end;
  if (!strcmp(end, "rem")) {
    n *= 16;
    end += 3;
  } else if (!strcmp(end, "px")) {
    end += 2;
  }
  if (*end || n < -32768 || n > 32767) {
    return 0;
  }
  *result = n;
  return 1;
}

int css_text_property(const char *p, const char *v, Style *s) {
  if (!strcasecmp(p, "line-height")) {
    float n;
    int relative;
    if (!strcmp(v, "normal")) {
      s->line_height = -1;
      s->line_height_relative = 0;
    } else {
      if (!length(v, &n, &relative) || n < 0) {
        return 0;
      }
      s->line_height = n;
      s->line_height_relative = (unsigned char)relative;
    }
    s->flags |= STYLE_LINE_HEIGHT;
  } else if (!strcasecmp(p, "letter-spacing")) {
    float n = 0;
    int relative;
    if (strcmp(v, "normal") && !length(v, &n, &relative)) {
      return 0;
    }
    s->letter_spacing = n;
    s->flags |= STYLE_LETTER_SPACING;
  } else if (!strcasecmp(p, "white-space")) {
    if (!strcasecmp(v, "normal") || !strcasecmp(v, "initial")) {
      s->white_space = WHITE_SPACE_NORMAL;
    } else if (!strcasecmp(v, "nowrap")) {
      s->white_space = WHITE_SPACE_NOWRAP;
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
    if (!strcmp(v, "left") || !strcmp(v, "start")) {
      s->text_align = 0;
    } else if (!strcmp(v, "center")) {
      s->text_align = 1;
    } else if (!strcmp(v, "right") || !strcmp(v, "end")) {
      s->text_align = 2;
    } else {
      return 0;
    }
    s->flags |= STYLE_TEXT_ALIGN;
  } else {
    return 0;
  }
  return 1;
}
