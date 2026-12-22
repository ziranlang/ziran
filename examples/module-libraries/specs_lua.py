"""Lua standard libraries opened and called through all six frontends."""

_FIXTURE = 'examples/module-libraries/lua-library.c'


def _library(name, checks, environment='environment'):
    steps = [(f'environment = fixture("lua-library.c", "{environment}")', None),
             ('m.open(environment)', None)]
    for function, call, expected in checks:
        steps.append((f'{function}_member = fixture("lua-library.c", "member", "{name}", "{function}")', None))
        if call is not None:
            steps.append((f'{function}_member({call})', expected))
    return steps


CASES = {
    'lua/base': [
        ('m.tostring(42)', '42'),
        ('m.tonumber("0x1f")', 31),
        ('m.type("text")', 'string'),
        ('m.select("#", 1, 2, 3)', 3),
        ('m.rawequal(m.globals(), m.globals())', True),
    ],
    'lua/json': [
        ('m.decode("1.25e2", None)', 125),
        ('m.decode("true", None)', True),
        ('m.decode("false", None)', False),
        ('m.decode("null", "json-null")', 'json-null'),
        (r'm.decode("\"z\\u0078\"", None)', 'zx'),
        ('decoded = m.decode(\'{"answer":42,"items":[1.25,null,false]}\', "json-null")', None),
        ('fixture("lua-library.c", "rawget", decoded, "answer")', 42),
        ('items = fixture("lua-library.c", "rawget", decoded, "items")', None),
        ('fixture("lua-library.c", "rawget", items, 1)', 1.25),
        ('fixture("lua-library.c", "rawget", items, 2)', 'json-null'),
        ('fixture("lua-library.c", "rawget", items, 3)', False),
    ],
    'lua/bit': _library('bit', [
        ('band', '12, 10', 8), ('bor', '12, 10', 14), ('bxor', '12, 10', 6),
        ('lshift', '3, 4', 48), ('tohex', '255', '000000ff'),
    ]),
    'lua/string': _library('string', [
        ('upper', '"zx image"', 'ZX IMAGE'), ('rep', '"zx", 3', 'zxzxzx'),
        ('len', '"portable"', 8), ('format', '"%05d|%s", 43, "ok"', '00043|ok'),
    ]),
    'lua/os': _library('os', [
        ('difftime', '50, 8', 42), ('date', '"!%Y-%m-%d", 0', '1970-01-01'),
    ]),
    'lua/io': _library('io', [('type', '7', None), ('write', '""', None)]) + [
        ('equal(write_member, type_member)', False),
    ],
    'lua/table': _library('table', [('concat', None, None), ('insert', None, None)]) + [
        ('equal(concat_member, insert_member)', False),
    ],
    'lua/coroutine': _library('coroutine', [('isyieldable', '', False)]),
    'lua/debug': _library('debug', [('traceback', '"failed"', None)]),
    'lua/package': _library('package', [('seeall', None, None)], 'packageEnvironment'),
    'lua/state': [('length(m.metadata)', 2)],
}

FIXTURES = {name: [_FIXTURE, 'modules/lua/base.c'] for name in CASES
            if name not in ('lua/base', 'lua/state')}
