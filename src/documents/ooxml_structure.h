#ifndef ZIRAN_OOXML_STRUCTURE_H
#define ZIRAN_OOXML_STRUCTURE_H

#include <stddef.h>

/* Check declared element and attribute placement in one named DOCX or PPTX part.
   Returns 1 on success, 0 for an undeclared field (with a diagnostic), or
   -1 for unreadable input. This optional check excludes extension wildcards
   and does not check order, cardinality, values or cross-part references. */
typedef struct {
  char parent[128], member[128];
  int attribute;
} OoxmlPlacement;

int ooxml_check_part(const unsigned char *bytes, size_t length, const char *part,
                     OoxmlPlacement *issue);

#endif
