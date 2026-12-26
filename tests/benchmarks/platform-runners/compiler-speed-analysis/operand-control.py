"""Generate the temporary same-binary control from the pre-change compiler revision."""
import difflib
from pathlib import Path
import re
import subprocess

repo = Path(__file__).resolve().parents[4] / 'src/compiler'
path = 'codegen/operand_kinds.h'
base = subprocess.check_output(['git', 'show', 'f086343:' + path], cwd=repo, text=True)
source = (repo / path).read_text()


def region(text, start, end):
    return text[text.index(start):text.index(end, text.index(start))]


# The original walk shares all unchanged helpers with the candidate.
walk = region(base, 'static void scan_kinds(KindScan *scan, Node *n);', 'static void parameter_kinds(')
walk += region(base, 'static void scan_kinds(KindScan *scan, Node *n) {', '/* Whether `==`')
walk = re.sub(r'\b(scan_kinds|array_callback|call_arguments)\b', r'control_\1', walk)
text = source.replace('static unsigned type_kinds(Type *type) {', '''#include "../core/profile.h"
static int operand_control;
static unsigned type_kinds(Type *type) {''')
for signature in ('static unsigned type_kinds(Type *type)', 'static unsigned declared_kinds(SourceModule *m, Type *type)',
                  'static unsigned expression_kinds(SourceModule *m, Node *n)'):
    start = signature + ' {'
    original = region(base, start, '\n}')[len(start):]
    text = text.replace(start, start + '\n  if (operand_control) {' + original + '\n  }')
text = text.replace('if (scan->rules ==', 'if (!operand_control && scan->rules ==')
start = 'unsigned frontend_operand_rules(Frontend *f) {'
text = text.replace(start, walk + start + '''
  operand_control = getenv("ZIRAN_OPERAND_CONTROL") != NULL;
  CompilerProfile total, point;
  compiler_profile_enter(&total, "operand.total", NULL);
  compiler_profile_count(operand_control ? "operand.walk" : "operand.replay", 1);''')
loop = region(base, '  do {\n    scan.changed = 0;', '  } while (scan.changed);') + '  } while (scan.changed);'
loop = loop.replace('scan_kinds(', 'control_scan_kinds(')
text = text.replace('  scan.changed = 0;', '''  compiler_profile_enter(&point, "operand.fixed", NULL);
  if (operand_control) {
''' + loop + '''
  } else {
  scan.changed = 0;''', 1)
text = text.replace('  scan.changed = 0;', '  compiler_profile_count("operand.round", 1);\n  scan.changed = 0;')
text = text.replace('  source_free(&scan.scratch);', '''  source_free(&scan.scratch);
  }
  compiler_profile_leave(&point);''')
text = text.replace('  return scan.rules;', '''  compiler_profile_count("operand.mask", scan.rules + 1);
  compiler_profile_leave(&total);
  return scan.rules;''')
print(''.join(difflib.unified_diff(source.splitlines(True), text.splitlines(True), 'a/'+path, 'b/'+path)), end='')
