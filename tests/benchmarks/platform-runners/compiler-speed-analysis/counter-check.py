"""Compare full counter solvers or emit the same-binary diagnostic to stdout."""
from pathlib import Path
import os
import re
import subprocess as sp
import sys
import tempfile

here = Path(__file__).resolve().parent
root = here.parents[3]
repo = root / 'src/compiler'
rev = '4175bde7ca8b49b90bdedc2e558cc3c24c772e4b'
header = repo / 'codegen/value_flow.h'
production = '377b402b9e12bb31fa495854b25f726f88640ee1'


def revision(commit):
    return sp.check_output(['git', 'show', commit + ':codegen/value_flow.h'],
                           cwd=repo, text=True)


base = revision(rev)
new = revision(production)


def body(text):
    return text[text.index('#define COUNTER_INFINITY'):text.rindex('#endif')]


# Prefix every solver symbol, including the transfer and range helpers.
old = re.sub(r'\b(counter_\w+|CounterRange|CounterFlow|COUNTER_\w+)\b',
             r'original_\1', body(base))
diag = new[:new.rindex('#endif')] + old + '''
static unsigned char *select_counter(const ZxFunction *f, const uint32_t *blocks,
                                     uint32_t count, const uint32_t *end) {
  static int control = -1;
  if (control < 0) {
    control = getenv("ZIRAN_INPUT_CONTROL") != NULL;
  }
  return control ? original_counter_words(f, blocks, count, end)
                 : counter_words(f, blocks, count, end);
}
#define counter_words select_counter
#endif
'''
mode = sys.argv[1]
if mode == 'diagnostic':
    sys.stdout.write(diag)
else:
    if mode not in ('check', 'installed'):
        raise SystemExit('choose diagnostic, check or installed')
    source = (here / 'counter-check.c').read_text()
    graphs = (here / 'encode-differential.c').read_text()
    graphs = graphs[graphs.index('static void graphs('):graphs.index('int main(')]
    source = source.replace('/* graphs */', graphs.replace('original_words(', 'original_counter_words('))
    zx = (repo / 'codegen/zx01.c').read_text()
    helpers = ''
    for name in ('ends_block', 'defines_register'):
        start = zx.index('static int ' + name + '(')
        helpers += zx[start:zx.index('\n}', start) + 2] + '\n'
    candidate = new if mode == 'check' else header.read_text()
    source = source.replace('/* implementations */', helpers + old + body(candidate))
    with tempfile.TemporaryDirectory(dir=os.getenv('TMPDIR')) as tmp:
        exe = Path(tmp) / 'check'
        sp.run(['cc', '-std=c99', '-O1', '-g', '-fsanitize=address,undefined',
                '-fno-sanitize-recover=all', '-I', root / 'src', '-x', 'c', '-',
                '-lm', '-o', exe], input=source, text=True, check=True)
        sp.run([exe], check=True, timeout=45)
