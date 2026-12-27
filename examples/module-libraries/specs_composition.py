"""Observe a real ZX composition before and after frame requests and teardown."""

CASES = {
    'ui/composition': [
        ('count = m.mutableState(7)', None),
        ('requested = m.mutableState(False)', None),
        ('root = m.createComposition(lambda scope: m.readState(scope, count), lambda: m.writeState(requested, True))', None),
        ('view = m.composeView(root)', None),
        ('view()', 7),
        ('m.writeState(count, 7)', False),
        ('m.readState(None, requested)', False),
        ('m.writeState(count, 8)', True),
        ('m.readState(None, requested)', True),
        ('m.writeState(requested, False)', True),
        ('m.writeState(count, 9)', True),
        ('m.readState(None, requested)', False),
        ('view()', 9),
        ('m.disposeComposition(root)', None),
        ('m.writeState(count, 10)', True),
        ('m.readState(None, requested)', False),
    ],
}
