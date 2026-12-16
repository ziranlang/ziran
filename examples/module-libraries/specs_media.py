"""Real QR image decoding and in-memory paint engine editing/history."""

CASES = {
    'qr/qr': [
        ('decoded = m.decodeFile("examples/module-libraries/fixtures/qr.png", 65536)', None),
        ('decoded.ok', True),
        ('decoded.text', 'ZX library examples: real QR image'),
        ('limited = m.decodeFile("examples/module-libraries/fixtures/qr.png", 1)', None),
        ('limited.ok', False),
    ],
    'paint/paint': [
        ('page = m.openScene(30, False)', None),
        ('page.width', 960),
        ('page.height', 720),
        ('m.colorAt(20, 20)', 15),
        ('m.fill(20, 20, 7)', 691200),
        ('m.colorAt(20, 20)', 7),
        ('m.remember()', None),
        ('m.fill(20, 20, 9)', 691200),
        ('m.colorAt(20, 20)', 9),
        ('m.undo()', True),
        ('m.colorAt(20, 20)', 7),
        ('m.setStory(["ZX paint example"])', None),
        ('document = m.saveDocument()', None),
        ('m.clearPage()', None),
        ('m.loadDocument(document).scene', 30),
        ('m.colorAt(20, 20)', 7),
        ('m.pageState().story[0]', 'ZX paint example'),
        ('m.forgetHistory()', None),
        ('m.clearPage()', None),
    ],
}

FIXTURES = {'qr/qr': ['examples/module-libraries/fixtures/qr.png']}
