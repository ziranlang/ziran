#include "../../../modules/text/markdown_format.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static unsigned read_byte(const void *text, size_t i) {
  return ((const unsigned char *)text)[i];
}

static ZxMarkdownSource source(const char *text) {
  return (ZxMarkdownSource){text, strlen(text), read_byte};
}

int main(void) {
  ZxMarkdownMarker marker;
  ZxMarkdownCode code;
  ZxMarkdownSource s = source("### title ###  ");
  assert(zx_md_heading(&s, 0, s.length, false, &marker));
  assert(marker.number == 3 && marker.marker.end == 3);
  assert(zx_md_heading_content_end(&s, 4, s.length) == 9);
  s = source("#word");
  assert(!zx_md_heading(&s, 0, s.length, false, &marker));
  assert(zx_md_heading(&s, 0, s.length, true, &marker));
  s = source("####### word");
  assert(!zx_md_heading(&s, 0, s.length, false, &marker));
  s = source("* * *  ");
  assert(zx_md_rule(&s, 0, s.length, &marker) && marker.marker.end == 5);
  s = source("* _ *");
  assert(!zx_md_rule(&s, 0, s.length, &marker));
  s = source("``` lang `");
  assert(!zx_md_fence(&s, 0, s.length, true, &marker));
  assert(zx_md_fence(&s, 0, s.length, false, &marker));
  s = source("~~~ lang `");
  assert(zx_md_fence(&s, 0, s.length, true, &marker));
  s = source("123456789) x");
  assert(zx_md_list_marker(&s, 0, s.length, &marker));
  assert(marker.ordered && marker.number == 123456789 && marker.marker.end == 10);
  s = source("1234567890. x");
  assert(!zx_md_list_marker(&s, 0, s.length, &marker));
  s = source("+x");
  assert(!zx_md_list_marker(&s, 0, s.length, &marker));
  s = source("``a`b`` rest");
  assert(zx_md_code(&s, 0, s.length, &code));
  assert(code.raw.end == 7 && code.content.start == 2 && code.content.end == 5);
  s = source("``unterminated`");
  assert(!zx_md_code(&s, 0, s.length, &code));
  s = source("");
  assert(!zx_md_heading(&s, 0, 0, false, &marker));
  assert(!zx_md_list_marker(&s, 0, 0, &marker));
  assert(!zx_md_code(&s, 0, 0, &code));
  puts("Markdown range core: passed");
  return 0;
}
