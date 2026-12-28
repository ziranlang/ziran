"""Resource filtering and ranking with independently constructed configurations."""

from json import dumps


# r28c declares setScreenRound but neither API 28 nor API 35 exports it.
EXACT = {'Mcc': 310, 'Mnc': 260, 'LayoutDirection': 2, 'ScreenLong': 2,
         'UiModeType': 6, 'UiModeNight': 2, 'Orientation': 2, 'Touchscreen': 3,
         'KeysHidden': 2, 'NavHidden': 2, 'Keyboard': 2, 'Navigation': 4}
MINIMUM = {'SmallestScreenWidthDp': 360, 'ScreenWidthDp': 411, 'ScreenHeightDp': 891,
           'ScreenSize': 3, 'SdkVersion': 28}
FIELDS = (*EXACT, *MINIMUM, 'Language', 'Country', 'Density')


def declarations():
    yield '#include <android/configuration.h>'


def make(var, fields):
    code = [f'AConfiguration *{var} = AConfiguration_new(); if (!{var}) return 41;']
    for field, value in fields.items():
        code.append(f'AConfiguration_set{field}({var}, {dumps(value)});')
    return '\n'.join(code)


def match(label, base, requested, expected):
    code = [make('a', base), make('r', requested),
            f'ok = AConfiguration_match(a, r) == {int(expected)};',
            'AConfiguration_delete(a); AConfiguration_delete(r);']
    return 'AConfiguration_match', label, '\n'.join(code)


def rank(label, first, second, requested, *, tied=False):
    code = [make('a', first), make('b', second)]
    if requested is not None:
        code.append(make('r', requested))
        code.append('if (!AConfiguration_match(a, r) || !AConfiguration_match(b, r)) return 42;')
    req = 'NULL' if requested is None else 'r'
    # libandroid invokes the first argument's ResTable_config::isBetterThan.
    # Test both directions so a tie cannot pass as a preference.
    code.append(f'int forward = AConfiguration_isBetterThan(a, b, {req});')
    code.append(f'int reverse = AConfiguration_isBetterThan(b, a, {req});')
    code.append(f'ok = forward == {int(not tied)} && reverse == 0;')
    if requested is not None:
        code.append('AConfiguration_delete(r);')
    code.append('AConfiguration_delete(a); AConfiguration_delete(b);')
    return 'AConfiguration_isBetterThan', label, '\n'.join(code)


def checks():
    full = dict(**EXACT, **MINIMUM, Language='es', Country='PY', Density=320)
    yield match('empty resource', {}, full, True)
    yield match('all specified', full, full, True)
    for field, value in EXACT.items():
        yield match(field + ' exact', {field: value}, {field: value}, True)
        yield match(field + ' conflict among matches', full, dict(full, **{field: 1}), False)
        yield match(field + ' absent from request', {field: value}, {}, False)
    for field, value in MINIMUM.items():
        for delta in (-1, 0, 1):
            yield match(f'{field} threshold {delta:+d}', {field: value + delta}, full, delta <= 0)
    yield match('density scales', {'Density': 640}, {'Density': 120}, True)
    yield match('anydpi with unspecified density', {'Density': 65534}, {}, True)
    yield match('visible keyboard matches soft', {'KeysHidden': 1}, {'KeysHidden': 3}, True)
    yield match('soft keyboard requires soft', {'KeysHidden': 3}, {'KeysHidden': 1}, False)
    yield match('language only', {'Language': 'es'}, full, True)
    yield match('wrong language', {'Language': 'en'}, full, False)
    yield match('country conflict without script', {'Language': 'es', 'Country': 'AR'}, full, False)
    yield rank('empty tie', {}, {}, {}, tied=True)
    yield rank('identical qualifiers', full, full, full, tied=True)
    yield rank('no request, tie', {}, {}, None, tied=True)
    for field, value in {**EXACT, **MINIMUM}.items():
        yield rank(field + ' preferred over unspecified', {field: value}, {}, full)
        yield rank(field + ' more specific without request', {field: value}, {}, None)
    for field, value in MINIMUM.items():
        yield rank(field + ' nearest eligible', {field: value}, {field: value - 1}, full)
    yield rank('MCC precedes MNC', {'Mcc': 310}, {'Mnc': 260}, full)
    yield rank('direction precedes width', {'LayoutDirection': 2}, {'ScreenWidthDp': 411}, full)
    yield rank('smallest width precedes dimensions', {'SmallestScreenWidthDp': 320},
               {'ScreenWidthDp': 411, 'ScreenHeightDp': 891}, full)
    yield rank('sum of dimension differences', {'ScreenWidthDp': 398, 'ScreenHeightDp': 890},
               {'ScreenWidthDp': 411, 'ScreenHeightDp': 800}, full)
    yield rank('equal dimension distance', {'ScreenWidthDp': 401, 'ScreenHeightDp': 891},
               {'ScreenWidthDp': 411, 'ScreenHeightDp': 881}, full, tied=True)
    yield rank('keyboard exact before compatible', {'KeysHidden': 3}, {'KeysHidden': 1}, {'KeysHidden': 3})
    yield rank('locale specificity', {'Language': 'es', 'Country': 'PY'}, {'Language': 'es'}, None)
    yield rank('requested language over default', {'Language': 'es'}, {}, full)
    yield rank('density alone has no specificity', {'Density': 480}, {}, None, tied=True)
    for preferred, other, target in [(320, 480, 320), (480, 320, 640), (240, 320, 160), (65534, 320, 320)]:
        yield rank(f'density {preferred} over {other} at {target}', {'Density': preferred},
                   {'Density': other}, {'Density': target})
