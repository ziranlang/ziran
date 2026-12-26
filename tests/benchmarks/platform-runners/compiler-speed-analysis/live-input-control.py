"""Generate a temporary original-loop control for the production block classifier."""
import difflib
from pathlib import Path
import subprocess

repo = Path(__file__).resolve().parents[4] / 'src/compiler'
path = 'codegen/zx01.c'
base = subprocess.check_output(['git', '-C', repo, 'show', '87b51c2:' + path], text=True)
source = (repo / path).read_text()
start = base.index('  for (uint32_t i = 0; i < f->registers; i++) {', base.index('  /* Repeating a long-lived value'))
end = base.index('  if (!l->fn->debug_scope)', start)
loop = base[start:end]
helper = 'static void scalar_block_inputs(Lower *l, uint32_t count, const uint32_t *defined, const uint32_t *seen) {\n  const ZxFunction *f = l->fn;\n' + loop + '}\n\n'
needle = 'static uint32_t *analyze('
assert source.count(needle) == 1
text = source.replace(needle, helper + needle)
start = text.index('  block_inputs(f->registers, count,')
end = text.index('  ENCODE_END(inputs);', start)
call = text[start:end]
text = text[:start] + '''  if (getenv("ZIRAN_INPUT_CONTROL")) {
    scalar_block_inputs(l, count, defined, seen);
  } else {
''' + call + '  }\n' + text[end:]
print(''.join(difflib.unified_diff(source.splitlines(True), text.splitlines(True), 'a/' + path, 'b/' + path)), end='')
