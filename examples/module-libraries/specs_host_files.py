"""Real app asset reads and prior-version file reads from isolated fixtures."""

CASES = {
    'i18n/resources': [
        ('inputs = fixture("catalog-inputs.ts", "catalogs")', None),
        ('translate = m.createResourceI18n(inputs)', None),
        ('translate(0, "hello")', 'Hello'),
        ('translate(1, "hello")', '¡Hola!'),
        ('translate(0, "hello")', 'Hello'),
    ],
    'assets/assets': [
        ('m.assetText("assets/example.txt")', 'ZX asset: café\n'),
        ('asset = m.asset("assets/example.txt")', None),
        ('asset.mime', 'text/plain'),
        ('equal(asset["__ziranResource"], m.asset("assets/example.txt")["__ziranResource"])', True),
        ('is_undefined(m.assetText("assets/missing.txt"))', True),
    ],
    'migrate/migrate': [
        ('m.readEarlier("sdk-prior-example", "utf8.txt", False)', 'ZX previous: café\n'),
        ('m.readEarlier("sdk-prior-example", "latin1.txt", True)', 'café'),
        ('is_undefined(m.readEarlier("sdk-prior-example", "missing.txt", False))', True),
    ],
}

FIXTURES = {'assets/assets': ['examples/module-libraries/entries/assets_assets/assets/example.txt']}

FIXTURES['i18n/resources'] = ['examples/module-libraries/' + path for path in (
    'catalog-inputs.ts', 'fixtures/en.txt', 'fixtures/es.txt')]
