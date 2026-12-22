"""Real realm compatibility adapters consumed through all six frontends."""

FIXTURES = {name: ['examples/module-libraries/javascript-realm.ts']
            for name in ('javascript/math', 'javascript/object', 'javascript/json',
                         'javascript/reflect', 'javascript/proxy',
                         'javascript/promise', 'javascript/array-async',
                         'javascript/disposable', 'javascript/async-disposable')}

FIXTURES['javascript/console'] = ['examples/module-libraries/javascript-console.ts']

CASES = {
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
        ('m.installObject(realm.target, realm.descriptor, realm.iterator, realm.primitive)', None),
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
