/* WebVTT file and cue timing parser. The callback consumes borrowed strings
 * before the caller releases the UTF-8 resource. */
#ifndef ZIRAN_HTML_WEBVTT_H
#define ZIRAN_HTML_WEBVTT_H
#include <math.h>
#include <string.h>

typedef struct {
  const char *id, *text, *settings;
  double start, end;
} VttCue;

static int vtt_digits(char **input, size_t required, double *number) {
  char *p = *input;
  double n = 0;
  while (*p >= '0' && *p <= '9') {
    n = n * 10 + (*p++ - '0');
  }
  if (p == *input || (required && (size_t)(p - *input) != required) || !isfinite(n)) {
    return 0;
  }
  *input = p;
  *number = n;
  return 1;
}

static int vtt_timestamp(char **input, double *time) {
  char *p = *input;
  double first, minutes, seconds, millis, hours = 0;
  if (!vtt_digits(&p, 0, &first) || *p != ':') {
    return 0;
  }
  int long_form = p - *input != 2 || first > 59;
  p++;
  if (!vtt_digits(&p, 2, &seconds)) {
    return 0;
  }
  minutes = first;
  if (*p == ':' || long_form) {
    hours = first;
    minutes = seconds;
    if (*p++ != ':' || !vtt_digits(&p, 2, &seconds)) {
      return 0;
    }
  }
  if (minutes > 59 || seconds > 59 || *p++ != '.' || !vtt_digits(&p, 3, &millis)) {
    return 0;
  }
  *time = (hours * 60 + minutes) * 60 + seconds + millis / 1000;
  *input = p;
  return isfinite(*time);
}

static char *vtt_line(char **input) {
  char *line = *input, *end = strchr(line, '\n');
  if (end) {
    *end++ = 0;
  }
  *input = end;
  return line;
}

static int vtt_parse(char *input, void (*emit)(void *, const VttCue *), void *context) {
  if (!strncmp(input, "\xef\xbb\xbf", 3)) {
    input += 3;
  }
  char *out = input;
  for (char *p = input; *p; p++) {
    char ch = *p;
    *out++ = ch == '\r' ? '\n' : *p;
    if (ch == '\r' && p[1] == '\n') {
      p++;
    }
  }
  *out = 0;
  char *header = vtt_line(&input);
  if (strncmp(header, "WEBVTT", 6) || (header[6] && !strchr(" \t", header[6]))) {
    return 0;
  }
  while (input && *input && *input != '\n') {
    char *arrow = strstr(input, "-->");
    if (arrow && (size_t)(arrow - input) < strcspn(input, "\n")) {
      break;
    }
    vtt_line(&input);
  }
  while (input && *input) {
    input += strspn(input, "\n");
    if (!*input) {
      break;
    }
    char *block = input;
    input = strstr(block, "\n\n");
    if (input) {
      *input = 0;
      input += 2;
    }
    char *line = vtt_line(&block);
    if (!strncmp(line, "NOTE", 4) && (!line[4] || strchr(" \t", line[4]))) {
      continue;
    }
    VttCue cue = {.id = ""};
    if (!strstr(line, "-->")) {
      if (!block) {
        continue;
      }
      cue.id = line;
      line = vtt_line(&block);
    }
    line += strspn(line, " \t");
    if (!vtt_timestamp(&line, &cue.start)) {
      continue;
    }
    line += strspn(line, " \t");
    if (strncmp(line, "-->", 3)) {
      continue;
    }
    line += 3;
    line += strspn(line, " \t");
    if (!vtt_timestamp(&line, &cue.end)) {
      continue;
    }
    cue.settings = line + strspn(line, " \t");
    if (block) {
      size_t n = strlen(block);
      if (n && block[n - 1] == '\n') {
        block[n - 1] = 0;
      }
    }
    cue.text = block ? block : "";
    emit(context, &cue);
  }
  return 1;
}
#endif
