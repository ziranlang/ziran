"""Profile live read effects and scratch requests in a private checker link."""
import argparse
from pathlib import Path
import runpy

HERE = Path(__file__).resolve().parent
L = runpy.run_path(str(HERE / 'held-lazy.py'))
T = L['T']


def instrument(header):
    def replace(old, new):
        nonlocal header
        if header.count(old) != 1:
            raise ValueError(old)
        header = header.replace(old, new)

    replace('#include <stdint.h>', '''#include <stdint.h>
#include <stdio.h>
#include <time.h>
static size_t reads[3], changes[3], nullable[3], resolutions, missing, blocks;
static clock_t started;''')
    # Count the effect of each read, including the direct replay path.
    replace('static void held_node(HeldTypes *h, Node *n) {',
            'static void held_step(HeldTypes *h, Node *n) {')
    anchor = 'static void held_types(HeldTypes *h, Node *n) {'
    replace(anchor, """static void held_node(HeldTypes *h, Node *n) {
  int k = n->kind == N_NAME ? 0 : n->kind == N_GET ? 1 : n->kind == N_INDEX ? 2 : -1;
  Type *before = n->type;
  int old = n->nullable;
  held_step(h, n);
  if (k >= 0) {
    reads[k]++;
    changes[k] += before != n->type;
    nullable[k] += old != n->nullable;
  }
}
""" + anchor)
    replace('static clock_t started;', """static clock_t started;
static Symbol *resolve_read(Symbol *symbol) {
  resolutions++;
  Symbol *s = frontend_resolve(symbol);
  missing += !s;
  return s;
}""")
    assert 'frontend_resolve(n->symbol)' in header
    header = header.replace('frontend_resolve(n->symbol)', 'resolve_read(n->symbol)')
    if 'HELD_NAME' in header:
        replace('            held_name(&h, n, name, kind == HELD_NARROWED);', """            reads[0]++;
            Type *before = n->type;
            int old = n->nullable;
            held_name(&h, n, name, kind == HELD_NARROWED);""")
        replace('            continue;\n          }\n          if (kind == HELD_RETURN)',
                """            changes[0] += before != n->type;
            nullable[0] += old != n->nullable;
            continue;
          }
          if (kind == HELD_RETURN)""")
    replace('      block = source_alloc(&h->scratch, sizeof *block);', '''      blocks++;
      block = source_alloc(&h->scratch, sizeof *block);''')
    replace('    h.changed = 0;', '''    h.changed = 0;
    memset(reads, 0, sizeof reads);
    memset(changes, 0, sizeof changes);
    memset(nullable, 0, sizeof nullable);
    resolutions = missing = 0;
    started = clock();''')
    replace('      continue;\n    }\n    for (SourceModule *m = f->modules;',
            '    } else for (SourceModule *m = f->modules;')
    replace('  }\n  source_free(&h.scratch);', r'''    fprintf(stderr, "READS %d %d %zu %zu %zu %.6f", h.round, h.changed,
            blocks * sizeof(HeldBlock), resolutions, missing,
            (double)(clock() - started) / CLOCKS_PER_SEC);
    for (int k = 0; k < 3; k++) {
      fprintf(stderr, " %zu %zu %zu", reads[k], changes[k], nullable[k]);
    }
    fputc('\n', stderr);
  }
  blocks = 0;
  source_free(&h.scratch);''')
    return header.encode()


def parse(log):
    rounds = []
    for line in log.decode().splitlines():
        if not line.startswith("READS "):
            continue
        label, number, changed, size, resolved, missing, cpu, *values = line.split()
        assert label == 'READS' and int(number) == len(rounds) + 1 and len(values) == 9, line[:180]
        row = dict(round=int(number), changed=int(changed), block_bytes=int(size),
                   resolutions=int(resolved), missing=int(missing), cpu_s=float(cpu))
        for i, kind in enumerate(('name', 'get', 'index')):
            row[kind] = dict(zip(('visits', 'type_changes', 'nullable_changes'), map(int, values[i*3:i*3+3])))
        rounds.append(row)
    assert rounds
    return rounds


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('action', choices=('freeze', 'alias', 'practice', 'breeze'))
    parser.add_argument('output', nargs='?', type=Path)
    args = parser.parse_args()
    if args.action == 'freeze':
        L['freeze_pair']('5fd63d3', instrument)
    elif not args.output or args.output.exists():
        parser.error('provide a new output path')
    elif args.action == 'alias':
        L['calls'](args.output, 'held-reads-alias.ts', 'late2\nlate!\n')
    else:
        T['measure'](args.action, args.output, True, parse)
