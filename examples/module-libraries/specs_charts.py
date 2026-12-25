"""Exercise the chart view callbacks and the packaged icon atlas."""

CASES = {
    'icons/icon': [
        ('iconId = cell(6)', None),
        ('image = m.Icon({"id": iconId.read, "size": 24, "label": cell("Check").read})', None),
        ('image.tag', 'img'),
        ('image.props.width', 24),
        ('image.props.height', 24),
        ('image.props.alt()', 'Check'),
        ('image.props.srcX()', 320),
        ('image.props.srcWidth()', 64),
        ('image.props.when()', True),
        ('iconId.write(0)', None),
        ('image.props.when()', False),
    ],
    'charts/lightweight-charts': [
        ('series = {"type": m.CandlestickSeries, "lineStyle": m.LineStyle.Dashed, "colorType": m.ColorType.Solid, "crosshair": m.CrosshairMode.Normal}', None),
        ('series.type', 'Candlestick'),
        ('series.lineStyle', 2),
        ('series.colorType', 'solid'),
        ('series.crosshair', 0),
        ('m.LineStyle.Dotted', 1),
        ('m.LineSeries', 'Line'),
        ('m.HistogramSeries', 'Histogram'),
        ('m.BaselineSeries', 'Baseline'),
    ],
}

common = '"label": cell("Week").read, "width": width.read'
range_labels = '"firstLabel": cell("Mon").read, "lastLabel": cell("Tue").read'
interactive = range_labels + ', "help": cell("Select a point").read, "selected": selection.read, "onSelect": selection.write'
series = '[{"id": "visits", "label": "Visits", "color": "#336699", "minimum": 0, "maximum": 10, "bottomLabel": "0", "topLabel": "10", "points": [{"x": 0, "value": 3, "label": "Mon"}, {"x": 1, "value": 7, "label": "Tue"}]}]'
prices = '[{"time": "2026-01-05", "open": 20, "high": 25, "low": 18, "close": 23}, {"time": "2026-01-06", "open": 23, "high": 24, "low": 17, "close": 19}]'
points = '[{"slot": 0, "value": 3, "good": 1, "label": "Mon"}, {"slot": 1, "value": 7, "good": 1, "label": "Tue"}]'
for key, component, options in [
    ('bars', 'BarChart', '"values": cell([3, 7]).read, "labels": cell(["Mon", "Tue"]).read, "color": cell("#336699").read'),
    ('lines', 'LineChart', interactive + ', "rows": cell(' + series + ').read'),
    ('candles', 'CandleChart', interactive + ', "rows": cell(' + prices + ').read'),
    ('values', 'ValueChart', range_labels + ', "selected": selection.read, "onSelect": selection.write, "points": cell(' + points + ').read, "minimum": cell(0).read, "maximum": cell(10).read, "bands": cell([]).read, "slots": 2, "topLabel": cell("10").read, "bottomLabel": cell("0").read, "mode": "line", "color": cell("#336699").read'),
]:
    steps = [('width = cell(360)', None)]
    if key != 'bars':
        steps.append(('selection = cell(' + ('0' if key == 'values' else '{"id": "visits", "index": 0}') + ')', None))
    CASES['charts/' + key] = steps + [
        ('chart = m.' + component + '({"id": "' + key + '", ' + common + ', ' + options + '})', None),
        ('chart.props.id', key),
        ('chart.props.role', 'group'),
        ('chart.props.width()', 360),
        ('renderChart = chart.children[0]', None),
        ('elements = renderChart()', None),
        ('elements[0].props.className', 'bar-plot-row' if key == 'bars' else 'value-chart-row'),
        ('width.write(480)', None),
        ('chart.props.width()', 480),
        ('renderChart()[0].tag', 'div'),
    ]

FIXTURES = {key: ['examples/module-libraries/state.c'] for key in CASES if key != 'charts/lightweight-charts'}

UNEXERCISED = {
    'charts/x-charts': 'Requires a mounted chart, tested by tests/coverage/x-charts/cases.ts.',
}
