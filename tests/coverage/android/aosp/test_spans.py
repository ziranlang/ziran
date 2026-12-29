from hashlib import sha256
import json
from pathlib import Path
from statistics import median
import subprocess
from tempfile import TemporaryDirectory
import unittest

import spans
import text_utils as zx
import value_classes as values


EDGES = r'''import android.text.*;
import android.text.style.*;
import android.text.style.ForegroundColorSpan;
import android.text.Spanned;
import android.text.Spannable;
import android.text.SpanWatcher;
import static android.text.Selection.*;
public class SpanEdges implements SpanWatcher {
    public void onSpanAdded(Spannable s, Object tag, int start, int end) {
        System.out.println("added " + start + "/" + end);
    }
    public void onSpanChanged(Spannable s, Object tag, int a, int b, int x, int y) {
        System.out.println("changed " + a + "/" + b + " to " + x + "/" + y);
    }
    public void onSpanRemoved(Spannable s, Object tag, int start, int end) {
        System.out.println("removed " + start + "/" + end);
    }
    static void range(CharSequence s) {
        System.out.println(getSelectionStart(s) + "/" + getSelectionEnd(s));
    }
    static void invalid(SpannableString s, int a, int b) {
        try { s.setSpan("bad", a, b, Spanned.SPAN_PARAGRAPH); }
        catch (RuntimeException e) { System.out.println(e.getMessage()); }
    }
    public static void main(String[] args) {
        TtsSpan.TimeBuilder time = new TtsSpan.TimeBuilder(10, 30);
        TtsSpan before = time.build();
        TtsSpan after = time.setGender(TtsSpan.GENDER_NEUTRAL).setMinutes(12).build();
        System.out.println(before == after);
        System.out.println(before.getArgs() == after.getArgs());
        System.out.println(before.getArgs().getInt(TtsSpan.ARG_MINUTES));
        System.out.println(before.getArgs().getString(TtsSpan.ARG_GENDER));
        System.out.println(before.getArgs().getLong(TtsSpan.ARG_HOURS, 999L));
        time.setLongArgument("n", 12345678901L);
        System.out.println(after.getArgs().getInt("n", 42));
        time.setStringArgument("n", null);
        System.out.println(after.getArgs().getString("n", "absent"));
        System.out.println(after.getArgs().containsKey("n"));
        before.getArgs().putLong("", 12345678901L);
        System.out.println(after.getArgs().getLong(""));
        before.getArgs().putLong("", -7L);
        System.out.println(after.getArgs().getInt("", 77));
        time.setIntArgument("", -7);
        System.out.println(after.getArgs().getLong("", 78L));
        System.out.println(after.getArgs().getString("", "integer"));
        System.out.println(after.getArgs().getInt(""));
        after.getArgs().putString("", "-7");
        System.out.println(before.getArgs().getInt("", 79));
        System.out.println(before.getArgs().getString(""));
        System.out.println(before.getArgs().size());
        before.getArgs().remove("");
        System.out.println(after.getArgs().size());
        System.out.println(new TtsSpan.DateBuilder(null, null, 0, null).build().getArgs().size());
        Integer year = Integer.valueOf(2024);
        System.out.println(new TtsSpan.DateBuilder(null, 1, 0, year).build().getArgs().getInt(TtsSpan.ARG_YEAR));
        System.out.println(before.getArgs().getString("missing") == null);
        System.out.println(new TtsSpan.TextBuilder("á文").setCase(TtsSpan.CASE_DATIVE).build().getType().length());
        SpannableString s = new android.text.SpannableString("abc\n\nde");
        s.setSpan(before, 0, 2, 33);
        System.out.println(s.getSpans(0, 4, TtsSpan.class).length);
        s.removeSpan(before);
        ForegroundColorSpan first = new android.text.style.ForegroundColorSpan(0xffaa4700);
        ForegroundColorSpan second = new ForegroundColorSpan(0xffaa4700);
        SuggestionRangeSpan mark = new SuggestionRangeSpan();
        s.setSpan(first, 0, 4, 33);
        s.setSpan(second, 1, 3, 33);
        s.setSpan(mark, 0, 2, 33);
        SpannedString snapshot = new SpannedString(s);
        s.removeSpan(first);
        s.removeSpan(mark);
        System.out.println(snapshot.getSpans(0, 4, ForegroundColorSpan.class).length);
        System.out.println(s.getSpans(0, 4, ForegroundColorSpan.class).length);
        System.out.println(snapshot.getSpans(0, 4, SuggestionRangeSpan.class).length);
        System.out.println(snapshot.getSpans(0, 4, UnderlineSpan.class).length);
        System.out.println(snapshot.getSpanStart(first) + "/" + snapshot.getSpanStart(second));
        System.out.println(snapshot.getSpanStart(new ForegroundColorSpan(0xffaa4700)));
        s.removeSpan(second);
        System.out.println(new BulletSpan(7, -1, 2147483647).getLeadingMargin(true));
        System.out.println(new QuoteSpan(-1, 2147483647, 4).getLeadingMargin(false));
        System.out.println(new RelativeSizeSpan(1.1f).toString());
        System.out.println(new ScaleXSpan(2).toString());
        System.out.println(new URLSpan("https://waozi.xyz").getURL().length());
        System.out.println(s.charAt(1));
        System.out.println(s.toString().length());
        System.out.println(s.subSequence(1, 5).charAt(0));
        System.out.println(SpannedString.valueOf(s).toString().length());
        Spannable alias = s;
        Spanned view = new SpannedString(s);
        alias.setSpan("alias", 1, 2, 17);
        System.out.println(alias.getSpanStart("alias") + "/" + view.getSpanStart("alias"));
        System.out.println(alias.getSpans(0, 3, String.class).length);
        alias.removeSpan("alias");
        invalid(s, -1, 1);
        invalid(s, 2, 1);
        invalid(s, 0, 8);
        invalid(s, 1, 7);
        invalid(s, 0, 2);
        s.setSpan("p", 0, 4, Spanned.SPAN_PARAGRAPH);
        s.setSpan("q", 4, 7, Spanned.SPAN_INCLUSIVE_INCLUSIVE);
        s.setSpan("r", 4, 4, Spanned.SPAN_EXCLUSIVE_EXCLUSIVE);
        System.out.println(s.getSpans(4, 4, String.class).length);
        System.out.println(s.getSpans(0, 4, String.class).length);
        System.out.println(s.getSpans(4, 6, String.class).length);
        SpannedString part = new SpannedString(s.subSequence(2, 5));
        System.out.println(part.getSpanStart("p") + "/" + part.getSpanEnd("p") + "/" + part.getSpanEnd("q"));
        s.removeSpan("absent");
        s.setSpan("q", 1, 4, 34);
        System.out.println(s.getSpanStart("q") + "/" + s.getSpans(0, 7, Object.class).length);
        System.out.println(part.getSpanStart("q") + "/" + part.getSpanFlags("missing"));
        System.out.println(getSelectionStart(null) + "/" + getSelectionEnd(null));
        range(TextUtils.stringOrSpannedString(null));
        try { selectAll(null); }
        catch (NullPointerException e) { System.out.println("null selection"); }
        try { new SpannedString(null); }
        catch (NullPointerException e) { System.out.println("null snapshot"); }
        System.out.println(extendToParagraphEnd(s));
        range(s);
        setSelection(s, 7, 4);
        System.out.println(extendToParagraphStart(s));
        range(s);
        System.out.println(extendToParagraphStart(s));
        range(s);
        try { setSelection(s, 2, 10); }
        catch (IndexOutOfBoundsException e) { range(s); }
        s.setSpan(SELECTION_END, 3, 6, 17);
        range(s);
        range(s.subSequence(1, 5));
        removeSelection(s);
        SpanEdges observer = new SpanEdges();
        s.setSpan(observer, 0, 7, 17);
        System.out.println(s.getSpans(0, 7, SpanWatcher.class).length);
        System.out.println(s.getSpans(0, 7, String.class).length);
        s.setSpan("q", 1, 3, 17);
        s.removeSpan("q");
        setSelection(s, 3, 6);
        setSelection(s, 3, 6);
        extendSelection(s, 7);
        removeSelection(s);
        SpanEdges other = new SpanEdges();
        s.setSpan(other, 2, 6, 131089);
        s.setSpan(other, 0, 5, 131089);
        SpannableString watched = new SpannableString(new SpannedString(s).subSequence(1, 6));
        watched.removeSpan(observer);
        watched.setSpan("active", 1, 2, 17);
        watched.removeSpan(other);
        watched.setSpan("active", 3, 4, 17);
        s.removeSpan(observer);
        setSelection(s, 1);
        s.removeSpan(other);
        removeSelection(s);
        SpannableString lines = new SpannableString("\n\na𐐀\n");
        for (int i = 0; i <= lines.length(); i++) {
            setSelection(lines, i);
            System.out.println(extendToParagraphStart(lines));
            range(lines);
            setSelection(lines, i);
            System.out.println(extendToParagraphEnd(lines));
            range(lines);
        }
        SpannableString empty = new SpannableString("");
        System.out.println(extendToParagraphStart(empty));
        range(empty);
        selectAll(empty);
        range(empty);
        System.out.println(extendToParagraphEnd(empty));
        try { empty.charAt(0); }
        catch (StringIndexOutOfBoundsException e) { System.out.println("empty"); }
        try { empty.subSequence(0, -1); }
        catch (StringIndexOutOfBoundsException e) { System.out.println("negative"); }
    }
}'''


class AndroidSpans(unittest.TestCase):
    def test_android_reference(self):
        with TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            probes = spans.build(root)['probes']
            self.assertEqual({k: len(v['ids']) for k, v in probes.items()},
                             {'SpanSelection': 43, 'CharacterSpans': 50, 'ParagraphSpans': 40,
                              'SpeechArguments': 69, 'SpeechNumbers': 40})
            caller = root / 'SpanEdges.java'
            caller.write_text(EDGES)
            jar = values.platform_jar()
            classes = root / 'classes'
            subprocess.run(['javac', '-J-XX:ActiveProcessorCount=1', '-source', '8', '-target', '8', '-Xlint:none',
                            '-bootclasspath', jar, '-cp', jar, '-d', classes, caller], check=True)
            expected = subprocess.check_output(['java', '-XX:ActiveProcessorCount=1', '-cp', classes, caller.stem],
                                               text=True, timeout=20)
            self.assertIn('changed 1/4 to 1/3\nremoved 1/3\n', expected)
            self.assertIn('12345678901\n77\n78\ninteger\n-7\n79\n-7\n', expected)
            outputs = {root / (key + '.java'): probe['output'] for key, probe in probes.items()}
            for profile in ('android-37.0', 'android-37.0-source'):
                for path, output in [*outputs.items(), (caller, expected)]:
                    with self.subTest(profile=profile, caller=path.name):
                        image = zx.compile_image(root, path, profile)
                        self.assertEqual(zx.run_image(image).decode(), output)

    def test_invalid_signatures(self):
        with TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            caller = root / 'BadSpan.java'
            for call in ['new SpannableString()', 'new SpannedString("a").removeSpan("x")',
                         'new SpannableString("b").removeSpan("x", 512)', 'Selection.setSelection(null)',
                         'new AbsoluteSizeSpan(3, 4)', 'new BulletSpan(1, 2, 3, 4)', 'new QuoteSpan(0, 2)',
                         'new RelativeSizeSpan(1.0)', 'new StyleSpan()', 'new URLSpan(3)',
                         'new SuggestionRangeSpan().setBackgroundColor(true)',
                         'new QuoteSpan().getLeadingMargin(2)', 'new UnderlineSpan().getSpanTypeId(1)',
                         'new TtsSpan.TimeBuilder(10)', 'new TtsSpan.TimeBuilder().setYear(2027)',
                         'new TtsSpan.MeasureBuilder().setNumber(true)', 'new TtsSpan.TextBuilder(3)',
                         'new TtsSpan.FractionBuilder(1, 2, "3")', 'new TtsSpan.DateBuilder(1, 2, 3, false)',
                         'new TtsSpan("bad", 3)', 'new android.os.PersistableBundle().putInt("k", 5L)']:
                caller.write_text('import android.text.*; import android.text.style.*; public class BadSpan { '
                                  'public static void main(String[] args) { ' + call + '; }}')
                with self.subTest(call=call), self.assertRaises(subprocess.CalledProcessError):
                    zx.compile_image(root, caller)

    def test_portable_cost(self):
        folder = values.ROOT / 'tests/benchmarks/coverage'
        receipt = folder / 'android-aosp-spans.json'
        report = json.loads(receipt.read_text())
        profile = json.loads((folder / 'android-span-cost.json').read_text())
        for path in (receipt, folder / 'android_span_cost.py', Path(spans.__file__)):
            self.assertEqual(profile['inputs'][str(path.relative_to(values.ROOT))], values.sdk.sha256_of(path))
        artifacts = report['artifacts']
        self.assertEqual(profile['worker'], artifacts['worker'])
        self.assertEqual(profile['inputs']['build/ziran-compile'], artifacts['compiler'])
        self.assertEqual(profile['source'], report['source_sha256'])
        self.assertEqual(profile['sdk'], report['sdk_sha256'])
        self.assertEqual(set(profile['runs']), {'CharacterSpans', 'ParagraphSpans', 'SpeechArguments', 'SpeechNumbers'})
        for name, runs in profile['runs'].items():
            with self.subTest(name=name):
                self.assertEqual(runs['workload']['caller'], artifacts[name + '.java'])
                output = report['probes'][name]['output'].encode()
                self.assertEqual(runs['workload']['output'], sha256(output).hexdigest())
                for field in ('caller', 'image', 'output'):
                    self.assertEqual(len({run[field] for run in runs.values()}), 3)
                for mode, count in [('baseline', 0), ('workload', 256), ('extended', 1024)]:
                    row = runs[mode]
                    self.assertEqual(row['iterations'], count)
                    self.assertEqual(len(row['samples_ns']), 9)
                    self.assertTrue(all(t > 0 for t in row['samples_ns']))
                    self.assertEqual(median(row['samples_ns']), row['median_ns'])
                baseline, normal, extended = (runs[mode]['frames'] for mode in ('baseline', 'workload', 'extended'))
                self.assertGreater(normal, baseline)
                self.assertEqual(extended - baseline, 4 * (normal - baseline))

    def test_paired_launches(self):
        folder = values.ROOT / 'tests/benchmarks/coverage'
        report = json.loads((folder / 'android-aosp-spans.json').read_text())
        pair = json.loads((folder / 'android-span-pair.json').read_text())
        verified = json.loads((folder / 'android-span-optimized.json').read_text())
        self.assertEqual(verified['probes'], report['probes'])
        self.assertEqual(verified['verified'], 242)
        for key in ('validated_before_and_after_freeze', 'artifacts_stable', 'imports_stable'):
            self.assertTrue(verified[key])
        for key in ('sdk_sha256', 'source_sha256'):
            self.assertEqual(verified[key], report[key])
        self.assertEqual(verified['artifacts']['worker'], pair['worker'])
        for name in ('CharacterSpans', 'ParagraphSpans'):
            self.assertEqual(verified['artifacts'][name + '.zx'], report['artifacts'][name + '.zx'])
        before, after = pair['before'], pair['after']
        artifacts = report['artifacts']
        self.assertEqual(pair['worker'], artifacts['worker'])
        self.assertEqual(before['inputs']['build/ziran-compile'], artifacts['compiler'])
        self.assertEqual(before['inputs'].keys(), after['inputs'].keys())
        changed = {k for k, v in before['inputs'].items() if after['inputs'][k] != v}
        self.assertEqual(changed, {'build/ziran-compile', 'src/compiler/frontends/java/android_spans.h',
                                   'src/compiler/frontends/java/android_speech.h'})
        for script in (folder / 'android_span_pair.py', Path(spans.__file__)):
            self.assertEqual(before['inputs'][str(script.relative_to(values.ROOT))], values.sdk.sha256_of(script))
        cases = {'SpanSelection': 64, 'SpeechArguments': 256, 'SpeechNumbers': 256}
        for batch in (before, after):
            self.assertEqual(batch['sdk'], report['sdk_sha256'])
            self.assertEqual(batch['source'], report['source_sha256'])
            self.assertEqual(set(batch['images']), {f'{name}-{n}' for name, count in cases.items()
                                                    for n in (0, count, 8 * count)})
        for name, count in cases.items():
            normal = before['images'][f'{name}-{count}']
            self.assertEqual(normal['caller'], artifacts[name + '.java'])
            self.assertEqual(normal['image'], artifacts[name + '.zx'])
            optimized = after['images'][f'{name}-{count}']
            self.assertEqual(optimized['image'], verified['artifacts'][name + '.zx'])
            self.assertEqual(optimized['caller'], verified['artifacts'][name + '.java'])
            self.assertEqual(normal['output'], sha256(report['probes'][name]['output'].encode()).hexdigest())
            for key in ('caller', 'image', 'output'):
                self.assertEqual(len({before['images'][f'{name}-{n}'][key] for n in (0, count, count * 8)}), 3)
        for case, old in before['images'].items():
            with self.subTest(case=case):
                new = after['images'][case]
                self.assertEqual(old['caller'], new['caller'])
                self.assertEqual(old['output'], new['output'])
                self.assertNotEqual(old['image'], new['image'])
                self.assertLess(new['frames'], old['frames'])
                for row in (old, new):
                    self.assertEqual(len(row['samples_ns']), 12)
                    self.assertTrue(all(t > 0 for t in row['samples_ns']))
                    self.assertEqual(median(row['samples_ns']), row['median_ns'])
                savings = [a - b for a, b in zip(old['samples_ns'], new['samples_ns'])]
                self.assertEqual(median(savings), new['median_saved_ns'])
                self.assertEqual(sum(t > 0 for t in savings), new['faster_pairs'])
