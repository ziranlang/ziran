"""Selection and shared span storage from the pinned Android 37 sources."""
import json
from pathlib import Path
import re
import sys

import value_classes as values

TEXT = 'android/text/'
STRINGS = ('SpannableString', 'SpannedString')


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
    sources[TEXT + 'TextUtils'] = ('package android.text; import com.android.internal.util.ArrayUtils; '
                                   'public class TextUtils {\n' + source(TEXT + 'TextUtils', (150, 275),
                                   (579, 588), (1227, 1249), (1691, 1712), (2617, 2619)) + '}\n')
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
    return sources, {'SpanSelection': dict(source=caller, ids=ids)}


def build(directory):
    return values.build(directory, generate, compile_sdk=True, inherited={
        TEXT + name: TEXT + 'SpannableStringInternal' for name in STRINGS})


if __name__ == '__main__':
    print(json.dumps(build(Path(sys.argv[1]).resolve())))
