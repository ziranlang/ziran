"""Real in-memory compatibility operations; no playback, shell or save files.

Unexercised: wasm4/index only exports a cartridge event loop with save I/O;
gdx/audio requires an imported audio Resource absent from the expression DSL;
terminal/terminal needs a real PTY session and asynchronous polling to observe
its useful behavior. These integrations are not replaced with fake providers.
"""
UNEXERCISED = {
    'wasm4/index': 'Its cartridge event loop and save I/O have no bounded standalone example yet.',
    'gdx/audio': 'Requires a real imported audio Resource; no playable audio fixture is authored yet.',
    'terminal/terminal': 'Requires a real PTY session and asynchronous polling; no bounded session example is authored yet.',
}

CASES = {
    'three/three': [
        ('vector = construct(m.Vector3, 3, 4, 0)', None),
        ('vector.length()', 5), ('vector.lengthSq()', 25),
        ('other = construct(m.Vector3, 1, 2, 3)', None),
        ('vector.dot(other)', 11), ('vector.add(other)', None),
        ('vector.x', 4), ('vector.y', 6), ('vector.z', 3),
        ('copy = vector.clone()', None), ('copy.multiplyScalar(2)', None),
        ('copy.x', 8), ('vector.x', 4),
        ('axis = construct(m.Vector3, 1, 0, 0)', None),
        ('axis.cross(construct(m.Vector3, 0, 1, 0))', None),
        ('axis.x', 0), ('axis.y', 0), ('axis.z', 1),
    ],
    'three/fiber': [
        ('canvas = m.Canvas({"id": "scene", "style": {"width": 320, "backgroundColor": "red"}, "camera": {"position": [1, 2, 3]}, "flat": True, "children": []})', None),
        ('canvas.tag', 'threeCanvas'), ('canvas.props.id()', 'scene'),
        ('canvas.props.style()', 'width: 320px; background-color: red; '),
        ('canvas.props.camera().position[2]', 3),
        ('canvas.props.flat()', True), ('canvas.props.onFrame(16)', True),
    ],
    'gdx/game': [
        ('m.Gdx.graphics.isGL30Available()', False),
        ('m.Gdx.graphics.isGL31Available()', False),
        ('m.Gdx.graphics.isGL32Available()', False),
        ('viewport = construct(m.FitViewport, 100, 50)', None),
        ('viewport.update(400, 400, True)', None),
        ('viewport.getScreenX()', 0), ('viewport.getScreenY()', 100),
        ('viewport.getScreenWidth()', 400), ('viewport.getScreenHeight()', 200),
        ('projected = viewport.project({"x": 25, "y": 10})', None),
        ('projected.x', 100), ('projected.y', 140),
        ('world = viewport.unproject({"x": 100, "y": 260})', None),
        ('world.x', 25), ('world.y', 10),
        ('viewport.update(200, 100, False)', None),
        ('viewport.getScreenY()', 0), ('viewport.getScreenWidth()', 200),
    ],
    'love/love': [
        ('m.math.isConvex(0, 0, 4, 0, 4, 4, 0, 4)', True),
        ('m.math.isConvex(0, 0, 4, 0, 1, 1, 0, 4)', False),
        ('m.data.encode("string", "hex", "abc", 0)', '616263'),
        ('m.data.decode("string", "hex", "616263")', 'abc'),
        ('m.data.encode("string", "base64", "hello", 0)', 'aGVsbG8='),
        ('m.data.decode("string", "base64", "aGVsbG8=")', 'hello'),
        ('packed_data = m.data.compress("data", "gzip", "hello hello hello", 6)', None),
        ('m.data.decompress("string", "gzip", packed_data)', 'hello hello hello'),
        ('packed = m.data.compress("string", "gzip", "hello hello hello", 6)', None),
        ('m.data.decompress("string", "gzip", packed)', 'hello hello hello'),
    ],
    'love/ui': [
        ('m.open({"tag": "div", "props": {}, "children": []})', None),
        ('m.isOpen()', True), ('m.close()', None), ('m.isOpen()', False),
        ('m.close()', None), ('m.isOpen()', False),
    ],
    'zip/zlib': [
        ('packed = m.gzipSync(raw([0, 255, 65, 66, 65, 66]), {"level": 6})', None),
        ('packed[0]', 31), ('packed[1]', 139),
        ('plain = m.gunzipSync(packed, {"maxOutputLength": 6})', None),
        ('length(plain)', 6), ('plain[0]', 0), ('plain[1]', 255),
        ('plain[2]', 65), ('plain[3]', 66), ('plain[4]', 65), ('plain[5]', 66),
    ],
    'terminal/engine': [
        ('engine = m.create(3, 12, 20)', None),
        ('m.feed(engine, [65, 66, 67])', True),
        ('screen = m.snapshot(engine)', None),
        ('screen.rows', 3), ('screen.columns', 12),
        ('screen.lines[0][0].chars[0]', 65),
        ('screen.lines[0][1].chars[0]', 66),
        ('screen.cursor.column', 3),
        ('m.feed(engine, [27, 91, 50, 74, 27, 91, 72, 90])', True),
        ('m.snapshot(engine).lines[0][0].chars[0]', 90),
        ('m.resize(engine, 4, 16)', True), ('m.info(engine).rows', 4),
        ('m.info(engine).columns', 16),
        ('m.key(engine, "Enter", 0)', True),
        ('m.output(engine)[0]', 13),
        ('m.utf8("é")[0]', 195), ('m.utf8("é")[1]', 169),
        ('m.close(engine)', None),
    ],
    'terminal/view': [
        ('props = {"id": "term", "session": None, "interactive": False, "role": "application", "children": "empty"}', None),
        ('view = m.TerminalView(props)', None),
        ('view.tag', 'div'), ('view.props.id', 'term'),
        ('view.props.role', 'application'), ('view.props.tabIndex', 0),
        ('props._terminalView.image', 0),
        ('view.children[0][0].tag', 'img'),
        ('view.children[0][0].props.alt', ''),
        ('view.children[0][1]', 'empty'),
    ],
    'i18n/languages': [
        ('language = m.systemLanguage()', None),
        ('contains(m.languageCodes, language)', True),
    ],
}
