from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory
import unittest

import health_units as units
import text_utils as zx
import value_classes as values


class HealthUnits(unittest.TestCase):
    def test_pinned_values(self):
        with TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            probes = values.build(root, units.generate)['probes']
            self.assertEqual([len(probe['ids']) for probe in probes.values()], [24, 24, 18])
            self.assertEqual(probes['HealthUnits8']['output'].splitlines()[1:4], [
                '-0.0/NaN/Infinity', '-1/1/0/-1/1/0/-1', 'true/false/false/false/true/true/false/false'])
            for name, probe in probes.items():
                for profile in ('android-37.0', 'android-37.0-source'):
                    with self.subTest(name=name, profile=profile):
                        image = zx.compile_image(root, root / (name + '.java'), profile)
                        self.assertEqual(zx.run_image(image).decode(), probe['output'])
            # Branching identity and exception checks do not earn extra credit.
            caller = root / 'HealthEdges.java'
            caller.write_text('''import android.health.connect.datatypes.units.*;
import static android.health.connect.datatypes.units.Length.*;
public class HealthEdges { public static void main(String[] args) {
    Length x = fromMeters(1);
    android.health.connect.datatypes.units.Mass m = android.health.connect.datatypes.units.Mass.fromGrams(1);
    System.out.println(x == fromMeters(1));
    System.out.println(x.equals(m));
    System.out.println(x.getInMeters() / 2);
    System.out.println(Percentage.fromValue(125).toString());
    System.out.println(TemperatureDelta.fromCelsius(-38).equals(Temperature.fromCelsius(-38)));
    System.out.println(Volume.fromLiters(Double.NEGATIVE_INFINITY).toString());
    try { x.compareTo(null); System.out.println(false); }
    catch (NullPointerException e) { System.out.println(true); }
}}''')
            jar = values.platform_jar()
            classes = root / 'classes'
            subprocess.run(['javac', '-J-XX:ActiveProcessorCount=1', '-source', '8', '-target', '8', '-Xlint:none',
                            '-bootclasspath', jar, '-cp', jar, '-d', classes, caller], check=True)
            expected = subprocess.check_output(['java', '-XX:ActiveProcessorCount=1', '-cp', classes, caller.stem], timeout=20)
            self.assertEqual(expected, b'false\nfalse\n0.5\n125.0%\nfalse\n-Infinity L\ntrue\n')
            self.assertEqual(zx.run_image(zx.compile_image(root, caller)), expected)

    def test_invalid_calls(self):
        with TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            caller = root / 'HealthInvalid.java'
            for expr in ['Length.fromMeters()', 'Length.fromMeters(1,2)', 'new Length(2)',
                         'Length.fromMeters(1).getInMeters(1)', 'Mass.fromMeters(2)', 'base.compareTo(delta)',
                         'Temperature.fromCelsius(2).compareTo(TemperatureDelta.fromCelsius(2))']:
                caller.write_text('import android.health.connect.datatypes.units.*; public class HealthInvalid { '
                                  'public static void main(String[] args) { Temperature base = Temperature.fromCelsius(2); '
                                  'TemperatureDelta delta = TemperatureDelta.fromCelsius(2); System.out.println(' + expr + '); }}')
                with self.subTest(expr=expr), self.assertRaises(subprocess.CalledProcessError):
                    zx.compile_image(root, caller)
