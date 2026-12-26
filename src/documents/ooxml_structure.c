#include "ooxml_structure.h"
#include "ooxml_placement.h"
#include "ooxml_fields.h"

int ooxml_check_part(const unsigned char *bytes, size_t length, const char *part,
                     OoxmlPlacement *issue) {
  static const OoxmlGrammar grammar = {namespaces, fields, offsets};
  return check_part(&grammar, bytes, length, part, issue);
}
