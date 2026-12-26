#include "xlsx_structure.h"
#include "ooxml_placement.h"
#include "xlsx_fields.h"

int xlsx_check_part(const unsigned char *bytes, size_t length, const char *part,
                    XlsxPlacement *issue) {
  static const OoxmlGrammar grammar = {namespaces, fields, offsets};
  return check_part(&grammar, bytes, length, part, issue);
}
