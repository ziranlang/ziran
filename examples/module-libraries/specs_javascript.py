"""Real realm compatibility adapters consumed through all six frontends."""

FIXTURES = {name: ['examples/module-libraries/javascript-realm.ts']
            for name in ('javascript/math', 'javascript/object')}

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
}
