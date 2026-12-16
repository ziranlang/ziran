"""Real data transformations and state changes from the published shared SDK entries."""
import json
CASES = {
    'math/math': [('m.gcd(84, 30)', 6), ('m.lcm(6, 14)', 42), ('m.isqrt(81)', 9), ('m.clamp(12, 0, 10)', 10)],
    'math/range': [
        ('reverse = m.plan(6, -2)', None), ('reverse.ok', True),
        ('reverse.first', 5), ('reverse.stop', -1), ('reverse.step', -2), ('reverse.count', 3),
        ('m.plan(6, -2, 5, -1).count', 0), ('m.plan(6, 2, -4, 99).first', 2),
        ('m.plan(6, 2, -4, 99).count', 2), ('m.plan(0, -1).count', 0),
        ('m.plan(6, 0).ok', False), ('m.plan(-1, 1).ok', False), ('m.plan(3, 1.5).ok', False),
    ],
    'color/rgb': [('m.rgb(255, 0, 128)', '#ff0080')],
    'formula/integer': [('result = m.evaluate("price * count + 2", {"price": 8, "count": 5}, 1000)', None), ('result.ok', True), ('result.value', 42)],
    'formula/number': [('m.numberText(42.125)', '42.125')],
    'formula/reference': [('m.columnName(27)', 'AB'), ('m.relocate("=A1+$B$2", 2, 1)', '=B3+$B$2'), ('m.findReference("=B3", 0, []).firstRow', 2)],
    'statistics/samples': [('samples = [1, 2, 3]', None), ('m.appendSample(samples, 9, 3)', None), ('samples[0]', 2), ('m.average100(samples)', 467)],
    'csv/csv': [('rows = m.parse(\'a,"b,c"\\n1,2\', ",")', None), ('rows[0][1]', 'b,c'), ('m.format([["a", "b,c"]], ",")', 'a,"b,c"')],
    'json/json': [('value = m.mergeObject({"retained": 7, "count": 1}, {"count": 42})', None), ('value.retained', 7), ('value.count', 42), ('m.isObject(value)', True)],
    'json/members': [('members = m.objectMembers(\'{"n":1e2,"n":3}\')', None), ('members[0].text', '1e2'), ('members[1].name', 'n'), ('m.memberText(members, "n")', '1e2')],
    'json/patch': [('value = m.mergePatch({"nested": {"a": 1}, "old": 9}, {"nested": {"b": 2}, "old": None})', None), ('value.nested.a', 1), ('value.nested.b', 2)],
    'json/diagnostics': [
        ('valid = m.validate(\'{"n":1e9999,"n":[true,false,null,"\\\\uD800"]}\')', None),
        ('valid.ok', True), ('valid.code', 'ok'),
        ('astral = m.validate(\'{"😀": 1,}\')', None),
        ('astral.ok', False), ('astral.code', 'trailing-object-comma'), ('astral.offset', 8),
        ('m.validate(\'[1,\\n 2 x]\').offset', 7),
        ('m.validate(\'[1,\\n 2 x]\').code', 'comma'),
        ('m.validate(\'{"a" 1}\').code', 'colon'),
        ('m.validate(\'{a:1}\').code', 'key'),
        ('m.validate(\'[1,]\').code', 'trailing-array-comma'),
        ('m.validate(\'"\\\\q"\').code', 'escape'),
        ('m.validate(\'"\\\\u00X0"\').code', 'unicode-escape'),
        ('m.validate(\'"unfinished\').code', 'string-end'),
        ('m.validate(\'"line\\nfeed"\').code', 'control'),
        ('m.validate("01").code', 'extra'),
        ('m.validate("NaN").code', 'value'),
        ('m.validate("").code', 'value'),
        ('m.validate("[]  ").offset', 4),
    ],
    'text/ascii': [('m.trim("  ZX  ")', 'ZX'), ('m.equalIgnoringCase("Ziran", "ZIRAN")', True), ('m.integer("42")', 42)],
    'text/concat': [('m.concat(["shared", " ", "ZX"])', 'shared ZX')],
    'text/utf8': [('m.byteLength("café")', 5), ('encoded = m.encodeUtf8("café")', None), ('encoded[3]', 195), ('m.decodeUtf8(encoded)', 'café'), ('m.displayWidth("界", False)', 2)],
    'text/fit': [('fit = m.chooseTextFit([24, 18, 12], [60, 40, 20], 45)', None), ('fit.size', 18), ('fit.height', 40)],
    'text/format': [('m.filled("%d of %d", 3, 7)', '3 of 7')],
    'text/markdown': [('lines = m.markdownLines("# Title\\nplain **bold**")', None), ('lines[0].kind', 'heading'), ('lines[0].level', 1), ('lines[1].spans[1].style', 'strong')],
    'text/marked': [('m.parseInline("**ZX**")', '<strong>ZX</strong>')],
    'time/calendar': [('m.lastDayOfMonth(2024, 2)', 29), ('m.calendarDate(m.dayOrdinal(20240229))', 20240229)],
    'time/duration': [('m.durationText(3661)', '1h 01m')],
    'time/month': [('m.monthStart(20240229, 1)', 20240301), ('grid = m.monthGrid(20240229, 0, 1)', None), ('grid.days', 29), ('grid.month', 2)],
    'time/rfc3339': [('m.parseRfc3339("1970-01-01T01:00:00+01:00")', 0), ('m.parseRfc3339("1970-01-01T00:00:01.234Z")', 1234)],
    'time/utc': [('m.parseUtc("1970-01-01T00:00:01.234Z")', 1234), ('m.formatUtc(1234)', '1970-01-01T00:00:01.234Z')],
    'time/time': [('m.clockText(m.clockMinute("09:30"))', '09:30'), ('m.dateText(20240229)', '2024-02-29')],
    'time/picker': [('m.pickerPart(571, 0)', 9), ('m.pickerPart(571, 1)', 31)],
    'ui/grid': [('rows = m.gridRows([1, 2, 3, 4, 5], 2)', None), ('rows[1][0]', 3), ('rows[2][0]', 5)],
    'ui/animation': [('clock = m.animationClock()', None), ('clock.frame(100)', None), ('clock.frame(150)', None), ('clock.elapsed()', 50)],
    'ui/time-picker-state': [('state = m.timePickerState()', None), ('state.open', False), ('state.column', 0)],
    'charts/geometry': [('m.chartY(25, 0, 100, 200)', 150), ('m.gridPoints([10, 20], 100)', '10,100 10,0 10,100 20,100 20,0 20,100')],
    'charts/series': [('m.seriesX({"x": 0.5, "value": 2, "label": "mid"}, 200)', 100), ('m.segmentDistance(5, 3, 0, 0, 10, 0)', 9)],
    'qr/encode': [('code = m.encode("ZX shared SDK", "M")', None), ('code.ok', True), ('code.size', 21), ('code.modules[0]', 1), ('code.modules[6]', 1)],
    'raylib/raylib': [('m.CheckCollisionRecs({"x": 0, "y": 0, "width": 10, "height": 10}, {"x": 5, "y": 5, "width": 10, "height": 10})', True), ('m.CheckCollisionRecs({"x": 0, "y": 0, "width": 2, "height": 2}, {"x": 5, "y": 5, "width": 2, "height": 2})', False), ('m.ColorLerpRGBA(4278190335, 65535, 1)', 65535)],
    'raylib/raygui': [('m.GuiSetState(2)', None), ('m.GuiGetState()', 2), ('m.GuiLock()', None), ('m.GuiIsLocked()', True), ('m.GuiUnlock()', None), ('m.GuiIsLocked()', False), ('m.GuiSetStyle(0, 0, 123456)', None), ('m.GuiGetStyle(0, 0)', 123456)],
}

for count, leaf, expected in [(512, '0', True), (513, '0', False),
                              (512, '[]', True), (513, '[]', False)]:
    document = '[' * count + leaf + ']' * count
    CASES['json/diagnostics'].append(('m.validate(' + json.dumps(document) + ').ok', expected))

for document in ['{"a":01}', '{"a":NaN}', '{"a":"\\q"}', '{"a":[1,]}']:
    CASES['json/members'].append(('is_undefined(m.objectMembers(' + json.dumps(document) + '))', True))
CASES['json/members'] += [
    ('unicode = m.objectMembers(\'{"😀":"café"}\')', None),
    ('unicode[0].name', '😀'), ('unicode[0].text', '"café"'),
]
