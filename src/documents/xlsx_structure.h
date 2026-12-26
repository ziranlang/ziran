#ifndef ZIRAN_XLSX_STRUCTURE_H
#define ZIRAN_XLSX_STRUCTURE_H

#include "ooxml_structure.h"

typedef OoxmlPlacement XlsxPlacement;

/* Check declared element and attribute placement in one named XLSX part.
   Returns 1 on success, 0 for an undeclared field (with a diagnostic), or
   -1 for unreadable input. This optional check excludes extension wildcards
   and does not check order, cardinality, values or cross-part references. */
int xlsx_check_part(const unsigned char *bytes, size_t length, const char *part,
                    XlsxPlacement *issue);

#endif
