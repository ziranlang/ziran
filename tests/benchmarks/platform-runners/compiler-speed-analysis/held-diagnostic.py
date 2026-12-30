"""Generate a benchmark-only diff on stdout. Never change the production checkout."""
import difflib
import hashlib
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[3]
REL = 'semantics/checking/held_types.h'
HEADER = ROOT / 'src/compiler' / REL
PREIMAGE = 'c18dbee49bf58acbe1b0413e2916fef8718ce20372f84622a0bb672527050b1f'
FRONTENDS = ('java', 'c99', 'lua', 'python', 'typescript', 'go', 'kotlin', 'pascalscript')
FIELDS = 'visits actions eligible mutated type loose nullable symbol result member signature parameter requests'.split()


def sha(data):
    return hashlib.sha256(data).hexdigest()


def instrument():
    original = HEADER.read_text()
    if sha(original.encode()) != PREIMAGE:
        raise ValueError('unexpected held solver preimage')
    text = original

    def replace(old, new, count=1):
        nonlocal text
        if text.count(old) != count:
            raise ValueError(old)
        text = text.replace(old, new)

    def before(anchor, line):
        replace(anchor, line + '\n' + anchor)

    def after(anchor, line):
        replace(anchor, anchor + '\n' + line)

    before('typedef struct HeldResult {', (HERE / 'held-diagnostic.h').read_text())
    after('  Arena scratch;', '  HeldMeter meter;')
    # Mark entry to a guarded transfer independently of whether it widens anything.
    for fn in ('hold', 'hold_result', 'hold_pattern', 'hold_target', 'hold_parameters'):
        start = text.index('static void ' + fn + '(')
        after(text[start:text.index('{', start) + 1], '  h->meter.eligible = 1;')
    after('  int open = loose || callee->loose || (member && callee->a->loose);',
          '  h->meter.eligible |= open;')
    before('  int assigns = parse_assignment_operator(op);', '  h->meter.eligible = 1;')
    before('      if (n->a->kind != N_VARIABLES) {', '      h->meter.eligible = 1;')
    before('    n->nullable |= holds_null(t);', '    int old_nullable = n->nullable;')
    after('    n->nullable |= holds_null(t);', '    if (old_nullable != n->nullable) { HELD_EVENT(nullable); }')
    before('  n->type = n->type ? held_union(h, n->type, t) : t;', '  Type *old_type = n->type;')
    before('  n->loose = 1;', '''  if (old_type != n->type) { HELD_EVENT(type); }
  if (!n->loose) { HELD_EVENT(loose); }''')
    before('  Type *before = s->held ? s->held : frontend_symbol_type(h->frontend, s);',
           '  Type *old_held = s->held;')
    after('                                         : held_union(h, before, t);',
          '  if (old_held != s->held) { HELD_EVENT(symbol); }')
    before('    h->members = 1;', '    if (!h->members) { HELD_EVENT(member); }')
    after('    known = source_alloc(&h->scratch, sizeof *known);',
          '    h->meter.result_bytes += sizeof *known;')
    after('    *slot = known;', '    HELD_EVENT(result);')
    before('    known->type = held_union(h, known->type, t);', '    Type *old_result = known->type;')
    after('    known->type = held_union(h, known->type, t);',
          '    if (old_result != known->type) { HELD_EVENT(result); }')
    after('      function->type = type = copy;', '      HELD_EVENT(signature);')
    after('    type->parameters[place] = any;', '    HELD_EVENT(parameter);')
    replace('h->changed = 1;', 'h->meter.row->requests++; h->changed = 1;', 4)
    after('      block = source_alloc(&h->scratch, sizeof *block);',
          '      h->meter.block_bytes += sizeof *block;')
    before('  if (h->round == 1) {', '  h->meter.row->actions++;')
    before('static void held_types(HeldTypes *h, Node *n) {', '''static void held_observe(HeldTypes *h, Node *n, Symbol *binding, int narrowed) {
  HeldMeter *m = &h->meter;
  if ((unsigned)n->kind >= N_TYPE_NAME) { abort(); }
  m->row = &m->rows[n->kind];
  m->row->visits++;
  m->eligible = m->mutated = 0;
  if (binding) {
    m->row->actions++;
    held_name(h, n, binding, narrowed);
  } else {
    held_node(h, n);
  }
  m->row->eligible += m->eligible;
  m->row->mutated += m->mutated;
}
''')
    replace('  h->function = outer;\n  held_node(h, n);',
            '  h->function = outer;\n  held_observe(h, n, NULL, 0);')
    replace('          held_node(&h, n);',
            '          held_observe(&h, n, NULL, 0);')
    replace('            held_name(&h, n, name, kind == HELD_NARROWED);',
            '            held_observe(&h, n, name, kind == HELD_NARROWED);')
    after('    size_t slots = kind == HELD_NODE ? 1 : 2;', '''    h->meter.slots += slots;
    if (block && block->count + slots > HELD_SLOTS) {
      h->meter.padding += HELD_SLOTS - block->count;
    }''')
    after('    h.changed = 0;', '    held_begin(&h.meter);')
    replace('      continue;\n    }\n    for (SourceModule *m = f->modules;',
            '      held_finish(&h.meter, h.round, h.changed);\n      continue;\n    }\n    for (SourceModule *m = f->modules;')
    replace('  }\n  source_free(&h.scratch);', '    held_finish(&h.meter, h.round, h.changed);\n  }\n  fprintf(stderr, "HELD_DONE %d\\n", h.round);\n  source_free(&h.scratch);')
    before('#endif', '#undef HELD_EVENT')
    patch = ''.join(difflib.unified_diff(original.splitlines(True), text.splitlines(True),
                                         'a/' + REL, 'b/' + REL))
    return text, patch


if __name__ == '__main__':
    print(instrument()[1], end='')
