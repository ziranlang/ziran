"""React runtime, server and static entries called through all six frontends."""

CASES = {
    'react/jsx-runtime': [
        ('element = m.jsx("p", {"children": "ZX"}, "row")', None),
        ('element.type', 'p'), ('element.key', 'row'), ('element.props.children', 'ZX'),
        ('pair = m.jsxs(m.Fragment, {"children": ["first", "second"]})', None),
        ('length(pair.props.children)', 2), ('pair.props.children[1]', 'second'),
    ],
    'react/jsx-dev-runtime': [
        ('element = m.jsxDEV("p", {"children": "ZX"}, "row", False)', None),
        ('element.type', 'p'), ('element.key', 'row'), ('element.props.children', 'ZX'),
    ],
    'react/server': [
        ('element = fixture("ziran/react/jsx-runtime", "jsx", "p", {"children": "x<y"}, "row")', None),
        ('m.renderToString(element)', '<p>x&lt;y</p>'),
        ('m.renderToStaticMarkup(element)', '<p>x&lt;y</p>'),
    ],
    'react/static': [
        ('element = fixture("ziran/react/jsx-runtime", "jsx", "p", {"children": "static"}, "row")', None),
        ('rendered = m.prerender(element)', None),
        ('then_equal(fixture("react-entries.ts", "hasPrelude", rendered), True)', None),
    ],
    'react/compiler-runtime': [
        ('fixture("react-entries.ts", "renderCached", m.c, "kept")', '<i>kept</i>'),
    ],
    'react/test-utils': [
        ('value = cell(17)', None),
        ('m.act(value.close)', None),
        ('value.read()', False),
    ],
    'react/sound': [
        ('loaded = cell(True)', None),
        ('sound = construct(m.default, "missing.wav", "", loaded.write)', None),
        ('sound.isLoaded()', False), ('sound.getFilename()', 'missing.wav'),
        ('sound.getVolume()', 1), ('sound.setNumberOfLoops(2)', None),
        ('sound.getNumberOfLoops()', 2), ('sound.getDuration()', -1),
    ],
}

FIXTURES = {
    'react/server': ['modules/react/jsx-runtime.c'],
    'react/static': ['modules/react/jsx-runtime.c', 'examples/module-libraries/react-entries.ts'],
    'react/compiler-runtime': ['examples/module-libraries/react-entries.ts'],
}

UNEXERCISED = {
    'react/window-state': 'Requires window lifecycle changes, tested by tests/android/window_state.py.',
}
