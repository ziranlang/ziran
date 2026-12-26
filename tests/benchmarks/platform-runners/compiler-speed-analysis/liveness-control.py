"""Emit the diagnostic change against the original ZX01 liveness sweep."""
import difflib
from pathlib import Path

here = Path(__file__).resolve().parent
root = here.parents[3]
path = 'codegen/zx01.c'
base = (root / 'src/compiler' / path).read_text()
start = base.index('static void live_successors(')
body = base.index('  const ZxInstruction *op', start)
rows = base.index('  *first = l->live', body)
end = base.index('\n}', rows) + 2
loop = base.index('  int changed;', base.index('  /* Backward fixed point,'))
finish = base.index('  /* Repeating a long-lived', loop)
text = base[:start] + '''static void live_edges(const Lower *l, uint32_t last, uint32_t *x, uint32_t *y) {
''' + base[body:rows] + '''  *x = next;
  *y = other;
}

''' + base[start:body] + '''  uint32_t next, other;
  live_edges(l, last, &next, &other);
''' + base[rows:end] + '''

#include "../../../tests/benchmarks/platform-runners/compiler-speed-analysis/liveness-candidate.h"
''' + base[end:loop] + '''  static int control = -1;
  if (control < 0) {
    control = getenv("ZIRAN_INPUT_CONTROL") != NULL;
  }
  ENCODE_BEGIN(live);
  if (control) {
''' + ''.join('  '+line for line in base[loop:finish].splitlines(True)) + '''  } else {
    live_fixed_point(l, count, end, defined);
  }
  ENCODE_END(live);
''' + base[finish:]
print(''.join(difflib.unified_diff(base.splitlines(True), text.splitlines(True), 'a/'+path, 'b/'+path)), end='')
