# Covers: stdlib.sre_constants
import warnings

with warnings.catch_warnings(record=True) as notices:
    warnings.simplefilter('always')
    import sre_constants as c

print([str(w.message) for w in notices])
for table in (c.OPCODES, c.ATCODES, c.CHCODES):
    print([(item.name, int(item), table[item] is item) for item in table])
for ops in (c.OP_IGNORE, c.OP_UNICODE_IGNORE, c.OP_LOCALE_IGNORE, c.AT_MULTILINE,
            c.AT_LOCALE, c.AT_UNICODE, c.CH_LOCALE, c.CH_UNICODE):
    print([(repr(k), str(v), int(v)) for k, v in ops.items()])
print(c.MAX_REPEAT in c.OPCODES, c.MIN_REPEAT in c.OPCODES, c.MAXREPEAT - 1)
print(c.error is c.PatternError, c.SRE_FLAG_DOTALL | c.SRE_FLAG_VERBOSE)
for text in ('a\nbc', b'x\nzc', '🙂a\nx', '🙂zxc\n', b'abc\n'):
    error = c.PatternError('bad token', text, 3)
    print(str(error), error.msg, error.pattern, error.pos, error.lineno, error.colno)
for pos in (-1, 1, 9):
    print(c.error('test', 'a\n🙂b', pos), c.error('test', b'x\ny', pos))
