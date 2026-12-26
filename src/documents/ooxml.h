#ifndef ZIRAN_OOXML_H
#define ZIRAN_OOXML_H

#include <stddef.h>
#include <stdint.h>

/* Read DOCX (pptx == 0) or PPTX. On success free *out with free().
   On rejection returns zero and clears *out. */
int ziran_ooxml_text(const unsigned char *bytes, size_t length, int pptx, char **out);

typedef enum {
  OOXML_STRING,
  OOXML_SWITCH,
  OOXML_INTEGER,
  OOXML_PERCENT,
  OOXML_HEX
} OoxmlValueKind;

typedef struct {
  char *text;     /* Original decoded spelling. Free after a successful read. */
  int64_t number; /* Switch, integer, thousandths of a percent or hexadecimal. */
} OoxmlValue;

/* Follow slash-separated internal relationship IDs from the office document
   (empty for the main part). Match a root-relative path including the root,
   using canonical w:, p:, a: and c: prefixes independent of the file's aliases.
   Example: w:document/w:body/w:p/w:pPr/w:spacing, w:after. Occurrence is the
   zero-based matching element, even when it lacks the requested attribute.
   Returns 1 for a value, 0 for absent and -1 for malformed input or conversion. */
int ziran_ooxml_property(const unsigned char *bytes, size_t length, const char *ids,
                         const char *path, const char *attribute, size_t occurrence,
                         OoxmlValueKind kind, OoxmlValue *out);

#endif
