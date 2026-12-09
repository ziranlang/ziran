#include "internal.h"
#include <strings.h>

/* Width/height media features use CSS pixels, not physical display pixels. */
int css_media_matches(const char *text, int width, int height) {
  int any = 0;
  while (*text) {
    int match = 1, clauses = 0;
    while (*text && *text != ',') {
      while (isspace((unsigned char)*text)) {
        text++;
      }
      if (!*text || *text == ',') {
        break;
      }
      if (!strncmp(text, "and", 3) && isspace((unsigned char)text[3])) {
        text += 3;
        continue;
      }
      if (*text != '(') {
        return -1;
      }
      const char *end = strchr(++text, ')');
      if (!end) {
        return -1;
      }
      char feature[96];
      size_t n = (size_t)(end - text);
      if (n >= sizeof feature) {
        return -1;
      }
      memcpy(feature, text, n);
      feature[n] = 0;
      char *colon = strchr(feature, ':');
      if (!colon) {
        return -1;
      }
      *colon = 0;
      char *name = trim(feature), *unit;
      float value = ascii_strtof(trim(colon + 1), &unit);
      if (unit == trim(colon + 1) || value < 0) {
        return -1;
      }
      if (!strncmp(unit, "px", 2)) {
        unit += 2;
      }
      while (isspace((unsigned char)*unit)) {
        unit++;
      }
      if (*unit) {
        return -1;
      }
      if (!strcmp(name, "min-width")) {
        match &= width >= value;
      } else if (!strcmp(name, "max-width")) {
        match &= width <= value;
      } else if (!strcmp(name, "min-height")) {
        match &= height >= value;
      } else if (!strcmp(name, "max-height")) {
        match &= height <= value;
      } else {
        return -1;
      }
      clauses++;
      text = end + 1;
    }
    any |= match && clauses;
    if (*text == ',') {
      text++;
    }
  }
  return any;
}
