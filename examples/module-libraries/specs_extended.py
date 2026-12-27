"""More real shared SDK operations; no host or rendered output is simulated."""
import io
import zipfile

# A genuine ZIP fixture. SDK calls must parse its directory, inflate and verify CRC.
_zip = io.BytesIO()
with zipfile.ZipFile(_zip, 'w', compression=zipfile.ZIP_DEFLATED) as archive:
    info = zipfile.ZipInfo('hello.txt', (2026, 1, 1, 0, 0, 0))
    info.compress_type = zipfile.ZIP_DEFLATED
    archive.writestr(info, 'ZX archive example')
_zip_bytes = list(_zip.getvalue())
_gltf = list(b'{"asset":{"version":"2.0"},"nodes":[{"name":"Root"}],"scenes":[{"nodes":[0]}],"scene":0}')

CASES = {
    'i18n/i18n': [('translate = m.createI18n(["hello|Hello\\n", "hello|Hola\\n"])', None), ('translate(1, "hello")', 'Hola'), ('translate(0, "hello")', 'Hello')],
    'charts/inspection': [('m.inspectChart("sdk-example", "point", 2, True)', True), ('m.inspection("sdk-example").index', 2), ('m.clearInspection("sdk-example", True)', False), ('m.clearInspection("sdk-example", False)', True), ('m.inspection("sdk-example").index', -1)],
    'ui/scroll-motion': [('state = m.scrollMotion()', None), ('m.scrollTo(state, 200, 100)', None), ('state.offset', 100), ('m.scrollBegin(state, 100)', None), ('m.scrollDrag(state, 42, 100)', None), ('state.offset', 42), ('state.phase', 'drag')],
    'theme/system': [('result = m.parseSystemTheme(\'{"state":"error","error":"unavailable"}\')', None), ('result.state', 'error'), ('result.error', 'unavailable')],
    'gdx/gdx': [('vector = construct(m.Vector2, 3, 4)', None), ('vector.len()', 5), ('vector.add(3, 0)', None), ('vector.x', 6), ('rectangle = construct(m.Rectangle, 1, 2, 6, 7)', None), ('rectangle.area()', 42), ('rectangle.contains(2, 3)', True),
        ('limited = construct(m.Vector2, 0, 4)', None),
        ('equal(limited.limit(2), limited)', True), ('limited.y', 2),
        ('limited.rotate90(-1)', None), ('limited.x', 2), ('limited.y', 0),
        ('limited.isPerpendicular(construct(m.Vector2, 0, 3))', True),
        ('limited.epsilonEquals(2, 0)', True),
        ('rectangle.merge(-2, 12)', None), ('rectangle.x', -2), ('rectangle.height', 10),
        ('out = construct(m.Vector2)', None),
        ('equal(rectangle.getSize(out), out)', True), ('out.x', 9), ('out.y', 10)],
    'gdx/contracts': [('m.Keys.valueOf("A")', 29), ('m.Keys.toString(29)', 'A'), ('m.Touchable.enabled.name()', 'enabled'), ('m.Touchable.enabled.ordinal()', 0), ('equal(m.Touchable.valueOf("disabled"), m.Touchable.disabled)', True), ('tokens = m.Touchable.values()', None), ('length(tokens)', 3), ('equal(m.Touchable.values()[0], m.Touchable.enabled)', True)],
    'gdx/collections': [('map = construct(m.ObjectIntMap)', None), ('map.put("red", 3)', None), ('map.getAndIncrement("red", 0, 4)', 3), ('map.get("red", -1)', 7), ('copy = construct(m.ObjectIntMap, map)', None), ('map.remove("red", -1)', 7), ('copy.size', 1), ('copy.get("red", -1)', 7), ('values = copy.values().toArray()', None), ('values.get(0)', 7), ('objects = construct(m.Array)', None), ('objects.add("one", "two")', None), ('objects.removeIndex(0)', 'one'), ('objects.first()', 'two')],
    'gdx/color': [('color = construct(m.Color, 1, 0.5, 0, 1)', None), ('color.toString()', 'ff7f00ff'), ('copy = color.cpy()', None), ('color.mul(0.5)', None), ('copy.r', 1), ('color.r', 0.5), ('m.Color.rgba8888(copy)', -8453889), ('decoded = m.Color.valueOf("#12345678")', None), ('decoded.toString()', '12345678')],
    'gdx/records': [('palette = construct(m.ListStyle)', None), ('color = palette.fontColorSelected', None), ('color.set(1, 0.5, 0, 1)', None), ('style = construct(m.LabelStyle, None, color)', None), ('copy = construct(m.LabelStyle, style)', None), ('equal(copy.fontColor, style.fontColor)', False), ('color.set(0, 0, 0, 1)', None), ('copy.fontColor.r', 1), ('drawable = construct(m.BaseDrawable)', None), ('drawable.setMinWidth(42)', None), ('button = construct(m.ButtonStyle, drawable, None, None)', None), ('buttonCopy = construct(m.ButtonStyle, button)', None), ('equal(buttonCopy.up, drawable)', True), ('buttonCopy.up.getMinWidth()', 42), ('model = construct(m.ModelData)', None), ('model.nodes.add(construct(m.ModelNode))', None), ('model.nodes.size', 1), ('attribute = m.VertexAttribute.TexCoords(3)', None), ('attribute.getKey()', 1027), ('attribute.getSizeInBytes()', 8), ('attribute.alias', 'a_texCoord3'), ('attribute.copy().offset', 0)],
    'gdx/math': [('m.MathUtils.nextPowerOfTwo(17)', 32), ('m.MathUtils.isPowerOfTwo(32)', True), ('m.MathUtils.floor(-2.25)', -3), ('m.MathUtils.map(0, 10, 20, 40, 5)', 30), ('m.MathUtils.lerpAngleDeg(350, 10, 0.5)', 0), ('m.MathUtils.sinDeg(90)', 1),
        ('affine = construct(m.Affine2)', None), ('affine.setToTrnScl(4, -3, 2, 5)', None),
        ('affine.det()', 10), ('matrix = construct(m.Matrix3)', None),
        ('matrix.set(affine)', None), ('matrix.det()', 10),
        ('matrix.translate(1, 2)', None), ('matrix.getValues()[6]', 6),
        ('matrix.getValues()[7]', 7), ('affine.m02', 4),
        ('world = construct(m.Matrix4)', None), ('world.set(matrix)', None),
        ('world.getValues()[12]', 6), ('world.getValues()[13]', 7),
        ('world.trn(3, 4, 5)', None), ('world.getValues()[14]', 5),
        ('affine.set(world)', None), ('affine.m02', 9), ('affine.m12', 11),
        ('rotation = construct(m.Quaternion, 0.5, 0.5, 0.5, 0.5)', None),
        ('rotation.len2()', 1), ('rotation.toString()', '[0.5|0.5|0.5|0.5]'),
        ('world.set(rotation)', None), ('world.getValues()[1]', 1),
        ('rotation.idt()', None), ('rotation.isIdentity()', True),
        ('world.getRotation(rotation)', None), ('rotation.w', 0.5),
        ('rotation.mul(rotation)', None), ('rotation.w', -0.5),
        ('world.setToScaling(2, 3, -4)', None), ('world.translate(-1, 2, 3)', None),
        ('world.getValues()[14]', -12), ('world.det3x3()', -24),
        ('world.getScaleZ()', 4), ('world.setToOrtho2D(0, 0, 4, 8)', None),
        ('world.getValues()[0]', 0.5), ('world.getValues()[13]', -1),
        ('world.setToTranslationAndScaling(8, -6, 2, 2, 4, 1)', None),
        ('world.det()', 8), ('inverse = world.cpy()', None),
        ('equal(inverse.inv(), inverse)', True), ('inverse.getValues()[12]', -4),
        ('world.mul(inverse)', None), ('world.getValues()[12]', 0),
        ('world.getValues()[5]', 1), ('world.avg(construct(m.Matrix4).setToTranslation(4, 8, 2), 0.25)', None),
        ('world.getValues()[12]', 3), ('world.getValues()[13]', 6)],
    'gdx/geometry': [('circle = construct(m.Circle, 2, 3, 5)', None), ('circle.contains(5, 7)', True), ('circle.contains(8, 3)', False), ('point = construct(m.GridPoint3, 3, 4, 12)', None), ('point.dst(3, 4, 0)', 12), ('point.add(-2, 1, 0)', None), ('point.x', 1), ('point.y', 5), ('ellipse = construct(m.Ellipse, 2, 3, 8, 4)', None), ('ellipse.contains(2, 3)', True), ('ellipse.contains(7, 3)', False)],
    'gdx/gl': [('m.GL20.GL_TEXTURE0', 33984), ('m.GL30.GL_TEXTURE0', 33984), ('m.GL31.GL_COMPUTE_SHADER', 37305), ('m.GL32.GL_GEOMETRY_SHADER', 36313), ('m.GL30.GL_TIMEOUT_IGNORED', -1)],
    'gdx/arrays': [('numbers = construct(m.IntArray, False, 2)', None), ('numbers.add(3, 7)', None), ('numbers.add(9)', None), ('numbers.removeIndex(0)', 3), ('numbers.get(0)', 9), ('numbers.size', 2), ('numbers.ordered', False), ('numbers.incr(-2)', None), ('numbers.get(0)', 7), ('numbers.get(1)', 5), ('snapshot = numbers.toArray()', None), ('numbers.set(0, 42)', None), ('snapshot[0]', 7), ('flags = construct(m.BooleanArray, False, 2)', None), ('flags.add(True, False)', None), ('flags.size', 2), ('flags.get(0)', True), ('text = construct(m.CharArray, "á😀Z")', None), ('text.length()', 4), ('text.charAt(1)', 55357), ('text.charAt(2)', 56832), ('text.substring(1, 3)', '😀'), ('text.append("é")', None), ('text.toString()', 'á😀Zé'),
        ('text.reverseCodePoints()', None), ('text.toString()', 'éZ😀á'),
        ('text.replaceFirst("😀", "λ")', None), ('text.toString()', 'éZλá'),
        ('text.deleteAll("Z")', None), ('text.toString()', 'éλá')],
    'gdx/vector3': [('vector = construct(m.Vector3, 2, 3, 6)', None), ('vector.len()', 7), ('equal(vector.crs(construct(m.Vector3, 1, 0, 0)), vector)', True), ('vector.x', 0), ('vector.y', 6), ('vector.z', -3), ('copy = vector.cpy()', None), ('vector.setZero()', None), ('copy.len2()', 45), ('vector.isZero()', True),
        ('origin = construct(m.Vector3, 1, 2, 3)', None),
        ('direction = construct(m.Vector3, 0, 3, 4)', None),
        ('ray = construct(m.Ray, origin, direction)', None),
        ('ray.getEndPoint(vector, 5)', None), ('vector.y', 5), ('vector.z', 7),
        ('box = construct(m.BoundingBox, vector, origin)', None),
        ('box.getHeight()', 3), ('box.contains(origin)', True),
        ('segment = construct(m.Segment, origin, vector)', None), ('segment.len()', 5),
        ('sphere = construct(m.Sphere, origin, 2)', None),
        ('sphere.overlaps(construct(m.Sphere, vector, 3))', False),
        ('plane = construct(m.Plane, direction, -5)', None), ('plane.distance(direction)', 0),
        ('origin.mul4x3([1,0,0,0,2,0,0,0,3,4,5,6])', None),
        ('origin.x', 5), ('origin.y', 9), ('origin.z', 15)],
    'direct2d/d2d1': [('m.D2D1IsMatrixInvertible({"_11": 1, "_12": 0, "_21": 0, "_22": 1, "_31": 5, "_32": 7})', True), ('m.D2D1IsMatrixInvertible({"_11": 0, "_12": 0, "_21": 0, "_22": 0, "_31": 0, "_32": 0})', False)],
    'direct2d/dwrite': [('m.DWriteIncrementalTabStop(12)', 48)],
    'react/index': [('element = m.createElement("div", {"id": "example"}, "ZX")', None), ('m.isValidElement(element)', True), ('m.isValidElement(42)', False), ('copy = m.cloneElement(element, {"id": "changed"}, None)', None), ('m.isValidElement(copy)', True)],
    'react/screens': [('m.enableScreens(False)', None), ('m.screensEnabled()', False), ('m.enableScreens(True)', None), ('m.screensEnabled()', True)],
    'react/reanimated': [('value = m.makeMutable(7)', None), ('value.get()', 7), ('value.set(42)', None), ('value.get()', 42), ('m.cancelAnimation(value)', None)],
    'terminal/xterm': [('term = m.create({"cols": 20, "rows": 3})', None), ('term.write("ZX terminal")', None), ('term.buffer.active.getLine(0).translateToString(True)', 'ZX terminal'), ('m.unicode15.wcwidth(30028)', 2), ('term.dispose()', None)],
    'gltf/gltf': [(f'model = m.inspect({_gltf!r})', None), ('model.ok', True), ('model.nodes', 1), ('model.meshes', 0)],
    'zip/zip': [(f'buffer = m.beginBytes({len(_zip_bytes)})', None), (f'buffer.append({_zip_bytes!r})', True), ('archive = buffer.finish()', None), ('archive.ready()', True), ('archive.entries()[0].name', 'hello.txt'), ('archive.readText("hello.txt", 100)', 'ZX archive example'), ('archive.close()', None)],
    'raster/raster': [('canvas = m.createCanvas(64, 32, "#ffffff")', None), ('equal(canvas, 0)', False), ('m.drawText(canvas, "ZX", {"x": 0, "y": 0, "width": 64, "height": 32}, {"size": 18, "color": "#000000"})', True), ('m.clearCanvas(canvas, "#ff0000")', None), ('image = m.canvasImage(canvas)', None), ('image.mime', 'image/x-ziran-rgba'), ('m.freeCanvas(canvas)', None)],
    # The Lua numeric for loop's bound coercions: numbers pass, decimal
    # integers, signed text, hex limits, fractions, exponents and padded text.
    'lua/lua': [
        ('m.for_number(7, 0)', 7), ('m.for_number("12", 0)', 12),
        ('m.for_number("-4", 1)', -4), ('m.for_number("0x1f", 1)', 31),
        ('m.for_number("0X10", 2)', 16), ('m.for_number("2.5", 2)', 2.5),
        ('m.for_number("1e3", 0)', 1000), ('m.for_number("  8  ", 0)', 8),
    ],
}
