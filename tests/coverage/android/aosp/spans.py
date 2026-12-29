"""Selection, shared span storage and styling metadata from the pinned Android 37 sources."""
import json
from pathlib import Path
import re
import sys

import value_classes as values

TEXT = 'android/text/'
STRINGS = ('SpannableString', 'SpannedString')


# Complete fields and methods for the non-rendering, non-Parcel surface. Drop
# inheritance and annotations so these source slices run without Android's VM.
STYLE_LINES = {
    'AbsoluteSizeSpan': [(38, 39), (44, 46), (52, 55), (66, 79), (100, 102), (113, 115), (137, 139)],
    'BackgroundColorSpan': [(41, 41), (50, 52), (62, 75), (93, 95), (106, 108)],
    'ForegroundColorSpan': [(41, 41), (51, 53), (63, 76), (94, 96), (107, 109)],
    'BulletSpan': [(69, 71), (75, 82), (87, 89), (96, 98), (107, 109), (119, 121), (126, 132),
                   (145, 158), (175, 177), (184, 186), (193, 195), (202, 204), (252, 258)],
    'QuoteSpan': [(65, 65), (70, 70), (76, 76), (79, 83), (88, 90), (97, 99), (109, 114), (126, 141),
                  (164, 166), (173, 175), (182, 184), (187, 189), (209, 215)],
    'RelativeSizeSpan': [(40, 40), (47, 49), (59, 72), (88, 90), (103, 105)],
    'ScaleXSpan': [(42, 42), (50, 52), (62, 75), (93, 95), (108, 110)],
    'StyleSpan': [(50, 51), (60, 62), (76, 79), (92, 105), (122, 124), (132, 134), (191, 196)],
    'StrikethroughSpan': [(42, 43), (52, 65), (83, 85)],
    'UnderlineSpan': [(42, 43), (52, 65), (83, 85)],
    'SuperscriptSpan': [(43, 44), (53, 66), (89, 91)],
    'SubscriptSpan': [(46, 47), (56, 69), (92, 94)],
    'NoWritingToolsSpan': [(41, 42), (45, 58), (71, 73)],
    'URLSpan': [(47, 47), (54, 56), (66, 79), (97, 99), (115, 117)],
    'SuggestionRangeSpan': [(32, 37), (58, 60), (73, 88)],
    'Annotation': [(28, 34), (41, 52), (64, 70)],
}


def style_owner(name):
    return TEXT + ('' if name == 'Annotation' else 'style/') + name


def style_probe(title, cases, loop):
    ids, body = [], []
    for index, (name, constructors, getters) in enumerate(cases):
        def observe(signature, expression):
            ids.append(style_owner(name) + '#' + signature)
            body.append('System.out.println(' + expression + ');')

        for variant, (descriptor, args) in enumerate(constructors):
            var = f's{index}_{variant}'
            body.append(f'{name} {var} = new {name}({args});')
            read = {'Annotation': 'getValue', 'SuggestionRangeSpan': 'getBackgroundColor'}.get(name, 'toString')
            observe(f'<init>({descriptor})V', f'{var}.{read}()')
        if name == 'SuggestionRangeSpan':
            body.extend([f'SuggestionRangeSpan alias = {var};', 'alias.setBackgroundColor(0xff0123ab);'])
            observe('setBackgroundColor(I)V', f'{var}.getBackgroundColor()')
        for method in getters.split():
            arg = 'false' if '(Z)' in method else ''
            observe(method, f'{var}.{method.split("(")[0]}({arg})')
        if name not in ('Annotation', 'SuggestionRangeSpan'):
            observe('toString()Ljava/lang/String;', f'{var}.toString()')
        observe('describeContents()I', f'{var}.describeContents()')
        checksum = ' + "/" + exercise()' if index == len(cases) - 1 else ''
        observe('getSpanTypeId()I', f'{var}.getSpanTypeId(){checksum}')
    main = '\n        '.join(body)
    return dict(ids=ids, source=f'''import android.text.Annotation;
import android.text.style.*;
public class {title} {{
    static int exercise() {{
        int sum = 0;
        for (int i = 0; i < 256; i++) {{
            {loop}
        }}
        return sum;
    }}
    public static void main(String[] args) {{
        {main}
    }}
}}
''')


def generate_styles(archive, platform, text_methods=''):
    def read(owner):
        return archive.read('src/' + owner + '.java').decode()

    span_ids = '\n'.join(read(TEXT + 'TextUtils').splitlines()[733:798])
    constants = re.findall(r'public static final int [A-Z_]+ = [0-9]+;', span_ids)
    config = 'android/content/res/Configuration'
    weight, = re.findall(r'public static final int FONT_WEIGHT_ADJUSTMENT_UNDEFINED = .*?;', read(config))
    imports = 'import com.android.internal.util.ArrayUtils; ' if text_methods else ''
    text = f'package android.text; {imports}public class TextUtils {{\n' + text_methods + '\n'.join(constants) + '}\n'
    sources = {TEXT + 'TextUtils': text,
               config: 'package android.content.res; public class Configuration { ' + weight + ' }\n'}
    for name, ranges in STYLE_LINES.items():
        owner = style_owner(name)
        lines = read(owner).splitlines(keepends=True)
        body = ''.join(''.join(lines[start-1:end]) for start, end in ranges)
        body = re.sub(r'@[\w.]+(?:\([^)]*\))?', '', body)
        package = owner.rsplit('/', 1)[0].replace('/', '.')
        sources[owner] = (f'package {package}; import android.text.TextUtils; import android.content.res.Configuration; '
                          f'public class {name} {{\n{body}}}\n')
    string = 'Ljava/lang/String;'
    probes = {}
    probes['CharacterSpans'] = style_probe('CharacterSpans', [
        ('AbsoluteSizeSpan', [('I', '18'), ('IZ', '29, true')], 'getSize()I getDip()Z'),
        ('StyleSpan', [('I', '3'), ('II', '1, -125')], 'getStyle()I getFontWeightAdjustment()I'),
        ('RelativeSizeSpan', [('F', '1.375f')], 'getSizeChange()F'),
        ('ScaleXSpan', [('F', '0.625f')], 'getScaleX()F'),
        ('ForegroundColorSpan', [('I', '0xff00ab12')], 'getForegroundColor()I'),
        ('BackgroundColorSpan', [('I', '0x0034cdef')], 'getBackgroundColor()I'),
        *((name + 'Span', [('', '')], '') for name in ('Strikethrough', 'Underline', 'Superscript', 'Subscript')),
    ], '''AbsoluteSizeSpan size = new AbsoluteSizeSpan(i + 5, true);
            StyleSpan style = new StyleSpan(i & 3, i - 100);
            sum += size.getSize() + style.getStyle() + style.getFontWeightAdjustment();''')
    probes['ParagraphSpans'] = style_probe('ParagraphSpans', [
        ('BulletSpan', [('', ''), ('I', '7'), ('II', '5, 0xffaacc88'), ('III', '9, 0x000abcde, 6')],
         'getGapWidth()I getBulletRadius()I getColor()I getLeadingMargin(Z)I'),
        ('QuoteSpan', [('', ''), ('I', '0x7f012345'), ('III', '0xffc032ab, 8, 3')],
         'getColor()I getStripeWidth()I getGapWidth()I getLeadingMargin(Z)I'),
        ('URLSpan', [(string, '"https://waozi.xyz/á?a=1&b=2"')], 'getURL()' + string),
        ('Annotation', [(string * 2, '"言語", "es-PY"')], 'getKey()' + string + ' getValue()' + string),
        ('SuggestionRangeSpan', [('', '')], 'getBackgroundColor()I'),
        ('NoWritingToolsSpan', [('', '')], ''),
    ], '''BulletSpan bullet = new BulletSpan(i, i * 3, i & 7);
            QuoteSpan quote = new QuoteSpan(i * 5, 2, i);
            sum += bullet.getLeadingMargin(true) + quote.getLeadingMargin(false) + bullet.getColor();''')
    return sources, probes


def generate(archive, platform):
    def source(owner, *ranges):
        body = archive.read('src/' + owner + '.java').decode()
        if ranges:
            lines = body.splitlines(keepends=True)
            body = ''.join(''.join(lines[start-1:end]) for start, end in ranges)
        body = re.sub(r'^\s*(?:import android\.(?:annotation|compat|os.Build)|@android.ravenwood|'
                      r'@UnsupportedAppUsage|@TestApi).*$', '', body, flags=re.M)
        return body.replace('@NonNull ', '').replace('@Nullable ', '')

    sources = {TEXT + name: source(TEXT + name) for name in (*STRINGS, 'SpannableStringInternal',
               'Spanned', 'Spannable', 'NoCopySpan', 'GetChars', 'SpanWatcher', 'TextWatcher')}
    # Omit layout navigation and unrelated framework dependencies.
    sources[TEXT + 'Selection'] = 'package android.text;\n' + source(
        TEXT + 'Selection', (31, 189), (351, 351), (413, 443), (637, 648))
    text_methods = source(TEXT + 'TextUtils', (150, 275), (579, 588), (1227, 1249), (1691, 1712), (2617, 2619))
    for owner, imports, ranges in (
            ('libcore/util/EmptyArray', '', [(60, 60), (75, 75)]),
            ('com/android/internal/util/GrowingArrayUtils', '', [(211, 213)]),
            ('com/android/internal/util/ArrayUtils', 'import libcore.util.EmptyArray; import java.lang.reflect.Array;',
             [(50, 51), (61, 63), (82, 84), (213, 229)])):
        package, name = owner.rsplit('/', 1)
        # Host JVM allocation replaces ART's unpadded array intrinsic only.
        body = source(owner, *ranges).replace('VMRuntime.getRuntime().newUnpaddedArray(', 'Array.newInstance(')
        sources[owner] = f'package {package.replace("/", ".")}; {imports} public class {name} {{\n{body}}}\n'

    # Keep each SDK ID aligned with its observable output line in the caller.
    ids = []
    for name, methods in (
            ('SpannableString', '<init> length charAt toString getChars setSpan getSpans getSpanStart '
             'getSpanEnd getSpanFlags nextSpanTransition subSequence valueOf hashCode'),
            ('SpannedString', '<init>'), ('SpannableString', 'equals'),
            ('SpannedString', 'equals length charAt toString getChars hashCode valueOf subSequence getSpans '
             'nextSpanTransition getSpanStart getSpanEnd getSpanFlags'),
            ('SpannableString', 'removeSpan'), ('TextUtils', 'copySpansFrom'),
            ('Selection', 'getSelectionStart getSelectionEnd setSelection(Landroid/text/Spannable;II)V '
             'SELECTION_START SELECTION_END setSelection(Landroid/text/Spannable;I)V'),
            ('TextUtils', 'stringOrSpannedString'),
            ('Selection', 'extendSelection extendToParagraphStart extendToParagraphEnd selectAll removeSelection')):
        owner = TEXT + name
        api = values.members(platform.read(owner + '.class'), owner)
        for method in methods.split():
            key, = (key for key in api if key == owner + '#' + method or
                    re.split('[:(]', key.split('#')[1])[0] == method)
            ids.append(key)
    caller = Path(__file__).with_name('SpanSelection.java').read_text()
    styles, probes = generate_styles(archive, platform, text_methods)
    return {**sources, **styles}, {'SpanSelection': dict(source=caller, ids=ids), **probes}


def build(directory):
    return values.build(directory, generate, compile_sdk=True, inherited={
        TEXT + name: TEXT + 'SpannableStringInternal' for name in STRINGS})


if __name__ == '__main__':
    print(json.dumps(build(Path(sys.argv[1]).resolve())))
