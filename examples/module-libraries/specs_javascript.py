"""Real realm compatibility adapters consumed through all six frontends."""

FIXTURES = {name: ['examples/module-libraries/javascript-realm.ts']
            for name in ('javascript/math', 'javascript/object', 'javascript/json',
                         'javascript/reflect', 'javascript/proxy',
                         'javascript/promise', 'javascript/array-async',
                         'javascript/disposable', 'javascript/async-disposable')}

FIXTURES['javascript/console'] = ['examples/module-libraries/javascript-console.ts']

CASES = {
    'javascript/number-predicates': [
        ('m.isFinite(" 42 ")', True),
        ('m.isFinite("Infinity")', False),
        ('m.isNaN("not a number")', True),
        ('m.isNaN("0x10")', False),
    ],
    'javascript/date-fns': [
        ('base = m.parseISO("2024-01-31")', None),
        ('m.format(m.addMonths(base, 1), "yyyy-MM-dd")', '2024-02-29'),
        ('m.format(base, "yyyy-MM-dd")', '2024-01-31'),
    ],
    'javascript/dayjs': [
        ('base = m.dayjs("2024-01-31")', None),
        ('base.add(1, "month").format("YYYY-MM-DD")', '2024-02-29'),
        ('base.date()', 31),
    ],
    'javascript/luxon': [
        ('base = m.DateTime.fromISO("2024-01-31", {"zone": "utc"})', None),
        ('base.plus({"months": 1}).toISODate()', '2024-02-29'),
        ('base.day', 31),
    ],
    'javascript/console': [
        ('m.getConsole() == fixture("javascript-console.ts", "consoleNamespace")', True),
        ('m.formatConsole(fixture("javascript-console.ts", "consoleInput"))', "answer: { x: [ 1, 'two' ] }"),
    ],
    'javascript/math': [
        ('namespace = fixture("javascript-realm.ts", "mathNamespace")', None),
        ('m.getMath() == namespace', True),
        ('namespace.abs(-43)', 43),
        ('namespace.pow(2, 5)', 32),
        ('namespace.sumPrecise(fixture("javascript-realm.ts", "numbers", 10000000000000000.0, 1, -10000000000000000.0))', 1),
        ('sum = m.createSumPrecise(fixture("javascript-realm.ts", "iteratorKey"))', None),
        ('sum(fixture("javascript-realm.ts", "numbers", 1, 42, 0))', 43),
    ],
    'javascript/object': [
        ('realm = fixture("javascript-realm.ts", "objectRealm")', None),
        ('m.installFromEntries()', None),
        ('m.installHasOwn()', None),
        ('m.installSameValue()', None),
        ('record = realm.fromEntries(fixture("javascript-realm.ts", "entries"))', None),
        ('record.answer', 43),
        ('record["__proto__"]', 7),
        ('realm.hasOwn(record, "answer")', True),
        ('realm.hasOwn(record, "toString")', False),
        ('realm.sameValue(record, record)', True),
        ('realm.sameValue(0, -0.0)', False),
    ],
    'javascript/json': [
        ('m.getJSON() == fixture("javascript-realm.ts", "jsonNamespace")', True),
        ('parsed = m.parseSafe(\'{"answer":43}\')', None),
        ('parsed.ok', True),
        ('parsed.value.answer', 43),
        ('rejected = m.parseSafe("{")', None),
        ('rejected.ok', False),
        ('rejected.error', 'key at 1'),
        ('m.stringifyValue({"answer": 43})', '{"answer":43}'),
    ],
    'javascript/date': [
        ('m.parseISODateUTC("2026-12-22T01:02:03.004Z")', 1797901323004.0),
        ('m.formatISODate(0)', '1970-01-01T00:00:00.000Z'),
        ('m.makeUTCDate(1970, 0, 2, 0, 0, 0, 0)', 86400000),
        ('m.clipDateTime(12.75)', 12),
    ],
    'javascript/reflect': [
        ('reflect = fixture("javascript-realm.ts", "reflectNamespace")', None),
        ('m.getReflect() == reflect', True),
        ('record = {"answer": 43}', None),
        ('reflect.has(record, "answer")', True),
        ('reflect.get(record, "answer")', 43),
        ('reflect.deleteProperty(record, "answer")', True),
        ('reflect.has(record, "answer")', False),
    ],
    'javascript/proxy': [
        ('constructor = fixture("javascript-realm.ts", "proxyConstructor")', None),
        ('m.getProxy() == constructor', True),
        ('pair = constructor.revocable({"answer": 43}, {})', None),
        ('pair.proxy.answer', 43),
        ('pair.revoke()', None),
    ],
    'javascript/promise': [
        ('constructor = fixture("javascript-realm.ts", "promiseConstructor")', None),
        ('m.getPromise() == constructor', True),
        ('open = fixture("javascript-realm.ts", "openPromise")', None),
        ('m.resolve(open, 43)', None),
        ('m.adopt(open) == open', True),
    ],
    'javascript/array-async': [
        ('fromAsync = fixture("javascript-realm.ts", "fromAsyncFunction")', None),
        ('m.getFromAsync() == fromAsync', True),
    ],
    'javascript/disposable': [
        ('constructor = fixture("javascript-realm.ts", "stackConstructor")', None),
        ('m.getDisposable() == constructor', True),
    ],
    'javascript/async-disposable': [
        ('constructor = fixture("javascript-realm.ts", "asyncStackConstructor")', None),
        ('m.getAsyncDisposable() == constructor', True),
    ],
}

# The compiler links these where a program uses the language feature. They install it or
# work for the engine and have no calls of their own to show, so tests run the feature.
UNEXERCISED = {
    'javascript/' + name: 'Linked by the compiler for the language feature; tested by ' + test + '.'
    for name, test in {
        'parents': 'tests/zx-image/parents_script.py',
        'clone': 'tests/zxv/clone.js',
        'regexp': 'tests/zx-image/js_regexp.py',
        'temporal': 'tests/coverage/typescript/temporal.ts',
        'intl': 'tests/zxv/intl.js',
        'locale': 'tests/zxv/intl.js',
        'iterator': 'tests/coverage/typescript/collections.ts',
        'collection-source': 'tests/zx-image/collection_methods.py',
        'collections': 'tests/zx-image/collection_methods.py',
        'number-methods': 'tests/zx-image/number_methods.py',
        'string-number': 'tests/coverage/typescript/primitives.ts',
        'function-prototype': 'tests/zx-image/lazy_members.py',
        'string-methods': 'tests/zx-image/string_methods.py',
        'array-methods': 'tests/zx-image/array_methods.py',
        'typed-array-methods': 'tests/zx-image/typed_array_methods.py',
        'object-statics': 'tests/zx-image/object_statics.py',
        'operands': 'src/compiler/frontends/typescript/tests/sdk/operands.py',
        'operators': 'src/compiler/frontends/typescript/tests/sdk/operators.py',
        'arguments': 'src/compiler/frontends/typescript/tests/sdk/js_functions.py',
        'date-locale': 'src/compiler/frontends/typescript/tests/sdk/js_library.py',
        'encoding': 'src/compiler/frontends/typescript/tests/sdk/js_library.py',
        'escape': 'src/compiler/frontends/typescript/tests/sdk/js_library.py',
    }.items()
}
UNEXERCISED['python/asyncio'] = 'Python only; tested by src/compiler/frontends/python/tests/sdk/python_async.py.'
UNEXERCISED['python/awaiting'] = 'Python only, linked for await; tested by src/compiler/frontends/python/tests/sdk/python_async.py.'
UNEXERCISED['files/photos'] = 'Opens the system picker; tested by modules/files/tests/photos.py.'
UNEXERCISED['python/asyncio_sync'] = ('Python only, linked for locks, events and queues; '
                                      'tested by tests/compiler/program_end/waiting.py.')
UNEXERCISED['python/format'] = ("Linked for format(), f-strings and %; "
                                'tested by the programs in tests/coverage/python.')
UNEXERCISED['python/strings'] = ('Linked for texts in a Python program; '
                                 'tested by src/compiler/frontends/python/tests/sdk/python_values.py.')
UNEXERCISED['python/json_errors'] = ("Linked for the errors of Python's json; "
                                     'tested by the programs in tests/coverage/python.')
UNEXERCISED['lua/json'] = ('Lua only; reading a value is tested by '
                           'src/compiler/frontends/lua/tests/sdk/lua_number_sharing.py.')
UNEXERCISED['python/frames'] = 'Python stack inspection, tested by tests/coverage/python/programs/tracebacks.py.'
