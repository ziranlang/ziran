from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from zipfile import ZipFile

import measure_units as units
import text_utils as zx
import value_classes as values


class AndroidUnits(unittest.TestCase):
    def test_android_and_zx(self):
        with TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            probes = values.build(root, units.generate)['probes']
            self.assertEqual(sum(len(p['ids']) for p in probes.values()), 166)
            self.assertEqual(probes['IcuUnits0']['output'].splitlines()[-2:], [
                'true/false/false/false/true', '7/second/minute/hour/day/week/month/year'])
            for name, probe in probes.items():
                for profile in ('android-37.0-source', 'android-37.0'):
                    with self.subTest(name=name, profile=profile):
                        image = zx.compile_image(root, root / (name + '.java'), profile)
                        self.assertEqual(zx.run_image(image).decode(), probe['output'])

    def test_unit_table(self):
        with ZipFile(values.ARCHIVE) as archive, ZipFile(values.platform_jar()) as platform:
            _, fields, table = units.extract(archive, platform)
        self.assertEqual((len(fields), len(set(table.values()))), (159, 157))
        self.assertEqual(len({identifier for _, identifier in table.values()}), 157)
        self.assertEqual(units.HEADER.read_text(), units.header(table))

    def test_imports_and_identity(self):
        with TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            path = root / 'UnitImports.java'
            path.write_text('''import static android.icu.util.MeasureUnit.*;
import android.icu.util.TimeUnit;
public class UnitImports { public static void main(String[] args) {
    System.out.println(METRIC_TON == android.icu.util.MeasureUnit.TONNE);
    System.out.println(MILLIGRAM_PER_DECILITER == MILLIGRAM_OFGLUCOSE_PER_DECILITER);
    System.out.println(TimeUnit.values()[0] == SECOND);
    System.out.println(METER == KILOMETER);
    String[] words = {"abc"}; words[0] = null;
    System.out.println(words[0] == null);
}}''')
            self.assertEqual(zx.run_image(zx.compile_image(root, path)), b'true\ntrue\ntrue\nfalse\ntrue\n')
