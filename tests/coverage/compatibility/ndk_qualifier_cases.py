"""Android resource configuration state, field widths and exact change masks."""

# Name, populated value, maximum stored value, change bit. Use numeric
# expectations independently of the guest's constants and field layout.
FIELDS = (
    ('Mcc', 310, 65535, 1), ('Mnc', 260, 65535, 2),
    ('Orientation', 2, 255, 128), ('Touchscreen', 3, 255, 8),
    ('Density', 480, 65535, 256), ('Keyboard', 2, 255, 16),
    ('Navigation', 4, 255, 64), ('KeysHidden', 3, 3, 32), ('NavHidden', 2, 3, 32),
    ('SdkVersion', 28, 65535, 1024), ('ScreenSize', 4, 15, 2048),
    ('ScreenLong', 2, 3, 2048), ('UiModeType', 6, 15, 4096), ('UiModeNight', 2, 3, 4096),
    ('ScreenWidthDp', 411, 65535, 512), ('ScreenHeightDp', 891, 65535, 512),
    ('SmallestScreenWidthDp', 360, 65535, 8192), ('LayoutDirection', 2, 3, 16384),
)
NEW_FIELDS = (('ScreenRound', 2, 3, 32768), ('GrammaticalGender', 3, 3, 131072))
CODES = (('Language', 'en', 'es'), ('Country', 'US', 'PY'))


class Configuration:
    def __init__(self, *, newer=False):
        self.fields = FIELDS + (NEW_FIELDS if newer else ())

    def declarations(self):
        yield '#include <android/configuration.h>'
        yield '''static int pair_is(AConfiguration *c, int language, char a, char b) {
            char out[4] = {11, 22, 33, 44};
            if (language) AConfiguration_getLanguage(c, out + 1);
            else AConfiguration_getCountry(c, out + 1);
            return out[0] == 11 && out[1] == a && out[2] == b && out[3] == 44;
        }'''
        yield 'static void populate(AConfiguration *c) {'
        for field, value, _, _ in self.fields:
            yield f'    AConfiguration_set{field}(c, {value});'
        for field, code, _ in CODES:
            yield f'    AConfiguration_set{field}(c, "{code}");'
        yield '}'
        for method, full in [('blank', False), ('populated', True)]:
            yield f'static int {method}(AConfiguration *c) {{'
            for field, value, _, _ in self.fields:
                yield f'    if (AConfiguration_get{field}(c) != {value if full else 0}) return 0;'
            for field, code, _ in CODES:
                a, b = map(ord, code) if full else (0, 0)
                yield f'    if (!pair_is(c, {int(field == "Language")}, {a}, {b})) return 0;'
            yield '    return 1; }'

    def checks(self):
        for name, label, body in self.cases():
            yield 'AConfiguration_' + name, label, (
                'AConfiguration *a = AConfiguration_new(), *b = AConfiguration_new(); '
                'if (!a || !b || a == b) return 80; ' + body +
                ' AConfiguration_delete(a); AConfiguration_delete(b);')

    def cases(self):
        yield 'new', 'fresh objects are zeroed and independent', (
            'populate(a); ok = populated(a) && blank(b);')
        yield 'new', 'new object after disposal starts blank', (
            'populate(a); AConfiguration_delete(a); a = AConfiguration_new(); '
            'ok = a && a != b && blank(a);')
        yield 'copy', 'all fields survive source destruction', (
            'populate(a); AConfiguration_copy(b, a); AConfiguration_delete(a); '
            'a = AConfiguration_new(); ok = a && blank(a) && populated(b);')
        yield 'copy', 'empty source clears populated destination', (
            'populate(b); AConfiguration_copy(b, a); ok = blank(a) && blank(b);')
        yield 'copy', 'self assignment retains every field', (
            'populate(a); AConfiguration_copy(a, a); ok = populated(a);')
        yield 'diff', 'same object and equal independent objects', (
            'populate(a); populate(b); ok = !AConfiguration_diff(a, a) && !AConfiguration_diff(a, b);')
        mask = 4
        for field, value, maximum, bit in self.fields:
            mask |= bit
            get = 'AConfiguration_get' + field
            set_ = 'AConfiguration_set' + field
            yield 'get' + field, 'fresh and independently populated objects', (
                f'populate(b); ok = {get}(a) == 0 && {get}(b) == {value} && {get}(a) == 0;')
            yield 'get' + field, 'read the maximum twice without modifying state', (
                f'{set_}(a, {maximum}); AConfiguration_copy(b, a); '
                f'ok = {get}(a) == {maximum} && {get}(a) == {maximum} && !AConfiguration_diff(a, b);')
            yield 'set' + field, 'clear and restore among populated neighbors', (
                f'populate(a); {set_}(a, 0); int cleared = {get}(a) == 0; '
                f'{set_}(a, {value}); ok = cleared && populated(a);')
            yield 'set' + field, 'truncate high bits without changing adjacent fields', (
                f'populate(a); {set_}(a, {maximum + 1 + value}); ok = populated(a);')
            yield 'diff', field + ' alone in both directions', (
                f'populate(a); populate(b); {set_}(a, 0); '
                f'ok = AConfiguration_diff(a, b) == {bit} && AConfiguration_diff(b, a) == {bit};')
        for field, code, replacement in CODES:
            flag = int(field == 'Language')
            yield 'get' + field, 'exactly two zero bytes with guard bytes', f'ok = pair_is(a, {flag}, 0, 0);'
            yield 'get' + field, 'two bytes with no terminator or overrun', (
                f"populate(a); ok = pair_is(a, {flag}, '{code[0]}', '{code[1]}') && populated(a);")
            yield 'set' + field, 'independent of source buffer and other locale field', (
                f'char buf[3] = "{code}"; populate(a); AConfiguration_set{field}(a, "{replacement}"); '
                f"int changed = pair_is(a, {flag}, '{replacement[0]}', '{replacement[1]}'); "
                f'AConfiguration_set{field}(a, buf); buf[0] = 0; buf[1] = 0; ok = changed && populated(a);')
            yield 'set' + field, 'two-byte raw input with embedded zero', (
                f'char buf[2] = {{0, 90}}; AConfiguration_set{field}(a, buf); ok = pair_is(a, {flag}, 0, 90);')
            yield 'diff', field + ' alone in both directions', (
                f'populate(a); populate(b); AConfiguration_set{field}(a, "{replacement}"); '
                'ok = AConfiguration_diff(a, b) == 4 && AConfiguration_diff(b, a) == 4;')
        yield 'diff', 'combined mask and cancellation after copy', (
            f'populate(a); int mask = AConfiguration_diff(a, b); AConfiguration_copy(a, b); '
            f'ok = mask == {mask} && !AConfiguration_diff(a, b);')
