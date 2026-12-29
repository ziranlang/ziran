from hashlib import sha256
import json
from pathlib import Path
from statistics import median
import subprocess
from tempfile import TemporaryDirectory
import unittest
from zipfile import ZipFile

import health_units as units
import summary
import text_utils as zx
import value_classes as values


class HealthUnits(unittest.TestCase):
    def test_pinned_values(self):
        with TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            probes = values.build(root, units.generate)['probes']
            self.assertEqual([len(probe['ids']) for probe in probes.values()], [24, 24, 18, 31, 30, 8, 20, 14, 10, 15, 6])
            fixtures = [[name, probe['ids'], values.sdk.sha256_of(root / (name + '.java')), probe['output']]
                        for name, probe in probes.items()]
            self.assertEqual(sha256(summary.encode(fixtures)).hexdigest(), summary.SOURCE_FIXTURES['health_units'])
            for name in ('ExerciseCompletionGoals', 'ExercisePerformanceGoals'):
                self.assertEqual(probes[name]['output'].splitlines()[-2:], ['true/false/false'] * 2)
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

    def test_goal_edges(self):
        with TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            values.build(root, units.generate)
            caller = root / 'GoalEdges.java'
            caller.write_text('''import android.health.connect.datatypes.ExerciseCompletionGoal;
import android.health.connect.datatypes.ExercisePerformanceGoal;
import android.health.connect.datatypes.ExercisePerformanceGoal.CadenceGoal;
import android.health.connect.datatypes.ExercisePerformanceGoal.RateOfPerceivedExertionGoal;
import android.health.connect.datatypes.units.*;
import static android.health.connect.datatypes.ExercisePerformanceGoal.AmrapGoal.INSTANCE;
import java.time.Duration;
public class GoalEdges {
    static boolean same(Object a, Object b) { return a == b; }
    public static void main(String[] args) {
        ExerciseCompletionGoal g = new ExerciseCompletionGoal.StepsGoal(9);
        ExercisePerformanceGoal p = INSTANCE;
        System.out.println(g instanceof ExerciseCompletionGoal.StepsGoal);
        System.out.println(g.equals(new ExerciseCompletionGoal.StepsGoal(9)));
        System.out.println(g.equals(new ExerciseCompletionGoal.RepetitionsGoal(9)));
        System.out.println(p instanceof ExercisePerformanceGoal);
        System.out.println(same(p, ExercisePerformanceGoal.AmrapGoal.INSTANCE));
        System.out.println(same(ExercisePerformanceGoal.UnknownGoal.INSTANCE, ExerciseCompletionGoal.UnknownGoal.INSTANCE));
        android.health.connect.datatypes.ExerciseCompletionGoal.DistanceGoal d =
            new android.health.connect.datatypes.ExerciseCompletionGoal.DistanceGoal(Length.fromMeters(7));
        System.out.println(d.getDistance().getInMeters() / 2);
        CadenceGoal nan = new CadenceGoal(Double.NaN, Double.POSITIVE_INFINITY);
        System.out.println(nan.equals(nan));
        System.out.println(nan.equals(new CadenceGoal(Double.NaN, Double.POSITIVE_INFINITY)));
        System.out.println(nan.hashCode());
        System.out.println(new CadenceGoal(0, -1).equals(new CadenceGoal(-0.0, -1)));
        System.out.println(new CadenceGoal(0, -1).hashCode() == new CadenceGoal(-0.0, -1).hashCode());
        double[] samples = {Double.MIN_VALUE, -Double.MIN_NORMAL, 0.1, -0.0, Double.NaN,
                            Double.NEGATIVE_INFINITY, Double.MAX_VALUE, 1.0000000000000002};
        for (int i = 0; i < samples.length; i++) {
            double v = samples[i];
            System.out.println(new CadenceGoal(v, 0.1).hashCode());
            System.out.println(Double.hashCode(v));
            System.out.println(Float.hashCode((float)v));
            System.out.println(Length.fromMeters(v).hashCode());
        }
        System.out.println(Float.hashCode(Float.MIN_VALUE));
        System.out.println(Float.hashCode(-Float.MAX_VALUE));
        try { new RateOfPerceivedExertionGoal(-1); }
        catch (IllegalArgumentException e) { System.out.println(e.getMessage()); }
        try { new RateOfPerceivedExertionGoal(11); }
        catch (IllegalArgumentException e) { System.out.println(e.getMessage()); }
        try { new ExerciseCompletionGoal.DistanceGoal(null); }
        catch (NullPointerException e) { System.out.println("missing length"); }
        Duration missing = null;
        try { new ExerciseCompletionGoal.DistanceWithVariableRestGoal(Length.fromMeters(2), missing); }
        catch (NullPointerException e) { System.out.println("missing duration"); }
        try { new ExercisePerformanceGoal.PowerGoal(Power.fromWatts(0), null); }
        catch (NullPointerException e) { System.out.println("missing power"); }
    }
}''')
            jar = values.platform_jar()
            classes = root / 'classes'
            subprocess.run(['javac', '-J-XX:ActiveProcessorCount=1', '-source', '8', '-target', '8', '-Xlint:none',
                            '-bootclasspath', jar, '-cp', jar, '-d', classes, caller], check=True)
            expected = subprocess.check_output(['java', '-XX:ActiveProcessorCount=1', '-cp', classes, caller.stem], timeout=20)
            self.assertEqual(expected.splitlines()[-3:], [b'missing length', b'missing duration', b'missing power'])
            for profile in ('android-37.0-source', 'android-37.0'):
                with self.subTest(profile=profile):
                    self.assertEqual(zx.run_image(zx.compile_image(root, caller, profile)), expected)

    def test_invalid_goals(self):
        with TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            caller = root / 'BadGoal.java'
            for expr in ('new StepsGoal()', 'new StepsGoal(2L)', 'new StepsGoal(1.5)', 'new StepsGoal(null)',
                         'new HeartRateGoal(40)', 'new RepetitionsGoal(1, 2)', 'new AmrapGoal()',
                         'new SpeedGoal(1, 2)', 'new WeightGoal(Length.fromMeters(1))',
                         'new DistanceWithVariableRestGoal(Length.fromMeters(1), Mass.fromGrams(42))',
                         'new StepsGoal(1).getSteps(3)', 'new StepsGoal(1).getRepetitions()'):
                caller.write_text('import android.health.connect.datatypes.ExerciseCompletionGoal.*; '
                                  'import android.health.connect.datatypes.ExercisePerformanceGoal.*; '
                                  'import android.health.connect.datatypes.units.*; public class BadGoal { '
                                  'public static void main(String[] args) { ' + expr + '; }}')
                with self.subTest(expr=expr), self.assertRaises(subprocess.CalledProcessError):
                    zx.compile_image(root, caller)

    def test_goal_measurement(self):
        folder = values.ROOT / 'tests/benchmarks/coverage'
        receipt = folder / 'android-aosp-health_units.json'
        report = json.loads(receipt.read_text())
        profile = json.loads((folder / 'android-goal-cost.json').read_text())
        for path in (receipt, folder / 'android_goal_cost.py', Path(units.__file__)):
            self.assertEqual(profile['inputs'][str(path.relative_to(values.ROOT))], values.sdk.sha256_of(path))
        artifacts = report['artifacts']
        self.assertEqual(profile['worker'], artifacts['worker'])
        self.assertEqual(profile['inputs']['build/ziran-compile'], artifacts['compiler'])
        self.assertEqual(profile['source'], report['source_sha256'])
        self.assertEqual(profile['sdk'], report['sdk_sha256'])
        self.assertEqual(set(profile['runs']), {'ExerciseCompletionGoals', 'ExercisePerformanceGoals', 'ExerciseLaps',
                                                'ExerciseSegments', 'ExerciseRouteLocations', 'RateSamples',
                                                'UnitSamples', 'SleepStages'})
        for name, runs in profile['runs'].items():
            with self.subTest(name=name):
                self.assertEqual(runs['workload']['caller'], artifacts[name + '.java'])
                self.assertEqual(runs['workload']['four_executor_image'], artifacts[name + '.zx'])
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
                    if count:
                        extra = [x - y for x, y in zip(row['samples_ns'], runs['baseline']['samples_ns'])]
                        self.assertEqual(median(extra), row['paired_extra_ns'])
                        self.assertEqual(sum(t > 0 for t in extra), row['paired_slower_rounds'])
                baseline, normal, extended = (runs[mode]['frames'] for mode in ('baseline', 'workload', 'extended'))
                self.assertGreater(normal, baseline)
                self.assertEqual(extended - baseline, 4 * (normal - baseline))

    def test_exercise_members(self):
        with ZipFile(values.platform_jar()) as jar:
            probes = units.exercise_probes(jar)
            tested = {key for probe in probes.values() for key in probe['ids']}
            owners = {units.DATATYPES + kind + suffix for kind in ('ExerciseLap', 'ExerciseSegment', 'ExerciseRoute$Location')
                      for suffix in ('', '$Builder')}
            public = set().union(*(values.members(jar.read(owner + '.class'), owner) for owner in owners))
            location = units.DATATYPES + 'ExerciseRoute$Location#'
            self.assertEqual(tested, public - {location + 'CREATOR:Landroid/os/Parcelable$Creator;',
                                               location + 'writeToParcel(Landroid/os/Parcel;I)V'})

    def test_exercise_edges(self):
        with TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            values.build(root, units.generate)
            caller = root / 'ExerciseEdges.java'
            caller.write_text('''import android.health.connect.datatypes.*;
import android.health.connect.datatypes.units.*;
import android.health.connect.datatypes.ExerciseLap.Builder;
import java.time.Instant;
public class ExerciseEdges {
    static int mark(int n) { System.out.println("arg" + n); return n; }
    public static void main(String[] args) {
        Instant a = Instant.ofEpochSecond(-1, 100);
        Instant b = Instant.ofEpochSecond(-1, 200);
        Instant c = Instant.ofEpochSecond(-1, 300);
        Builder lap = new Builder(a, b);
        ExerciseLap first = lap.build();
        ExerciseLap second = new ExerciseLap.Builder(a, c).build();
        System.out.println(first.getStartTime() == a);
        System.out.println(first.equals(second));
        System.out.println(first.hashCode() == second.hashCode());
        System.out.println(first.equals(null));
        System.out.println(lap.setLength(Length.fromMeters(1000000)).build().getLength().getInMeters());
        try { new ExerciseLap.Builder(b, a); }
        catch (IllegalArgumentException e) { System.out.println(e.getMessage()); }
        try { new ExerciseSegment.Builder(b, b, 5); }
        catch (IllegalArgumentException e) { System.out.println(e.getMessage()); }
        Instant missing = null;
        try { new ExerciseLap.Builder(missing, b); }
        catch (NullPointerException e) { System.out.println("missing time"); }
        try { lap.setLength(null); }
        catch (NullPointerException e) { System.out.println("missing length"); }
        lap.setLength(Length.fromMeters(-0.0));
        try { lap.build(); }
        catch (IllegalArgumentException e) { System.out.println(e.getMessage()); }
        lap.setLength(Length.fromMeters(Double.NaN));
        try { lap.build(); }
        catch (IllegalArgumentException e) { System.out.println(e.getMessage()); }
        ExerciseSegment.Builder s = new ExerciseSegment.Builder(a, c, 19);
        try { s.build().getSetIndex(); }
        catch (IllegalStateException e) { System.out.println(e.getMessage()); }
        try { s.build().getRateOfPerceivedExertion(); }
        catch (IllegalStateException e) { System.out.println(e.getMessage()); }
        System.out.println(s.setRateOfPerceivedExertion(Float.MIN_VALUE).build().hasRateOfPerceivedExertion());
        System.out.println(s.setRateOfPerceivedExertion(10).build().hasRateOfPerceivedExertion());
        System.out.println(s.setWeight(Mass.fromGrams(2500000)).build().getWeight().getInGrams());
        try { s.setWeight(Mass.fromGrams(2500001)); }
        catch (IllegalArgumentException e) { System.out.println(e.getMessage()); }
        try { s.setWeight(Mass.fromGrams(-1)); }
        catch (IllegalArgumentException e) { System.out.println(e.getMessage()); }
        try { s.setSetIndex(-1); }
        catch (IllegalArgumentException e) { System.out.println(e.getMessage()); }
        try { s.setRepetitionsCount(-5); }
        catch (IllegalArgumentException e) { System.out.println(e.getMessage()); }
        try { s.setRateOfPerceivedExertion(10.5f); }
        catch (IllegalArgumentException e) { System.out.println(e.getMessage()); }
        System.out.println(s.build().getWeight().getInGrams());
        ExerciseSegment nan = s.setRateOfPerceivedExertion(Float.NaN).build();
        System.out.println(nan.equals(nan) + "/" + nan.equals(s.build()));
        ExerciseRoute.Location.Builder loc = new ExerciseRoute.Location.Builder(a, -90, 180);
        ExerciseRoute.Location point = loc.build();
        System.out.println(point.getTime() == a);
        System.out.println(point.equals(new ExerciseRoute.Location.Builder(b, -90, 180).build()));
        System.out.println(point.getVerticalAccuracy() == null);
        System.out.println(point.getHorizontalAccuracy() == null);
        System.out.println(point.hashCode());
        try { new ExerciseRoute.Location.Builder(a, 91, 0).build(); }
        catch (IllegalArgumentException e) { System.out.println(e.getMessage()); }
        try { new ExerciseRoute.Location.Builder(a, 0, -181).build(); }
        catch (IllegalArgumentException e) { System.out.println(e.getMessage()); }
        loc.setHorizontalAccuracy(Length.fromMeters(-2));
        try { loc.build(); }
        catch (IllegalArgumentException e) { System.out.println(e.getMessage()); }
        loc.setHorizontalAccuracy(Length.fromMeters(0)).setVerticalAccuracy(Length.fromMeters(-3));
        try { loc.build(); }
        catch (IllegalArgumentException e) { System.out.println(e.getMessage()); }
        try { loc.setAltitude(null); }
        catch (NullPointerException e) { System.out.println("missing altitude"); }
        ExerciseLap fresh = new Builder(a, b).setLength(Length.fromMeters(4)).build();
        Builder saved = new Builder(a, b).setLength(fresh.getLength());
        ExerciseLap snapshot = saved.build();
        System.out.println(snapshot.equals(fresh) + "/" + fresh.equals(snapshot));
        System.out.println(snapshot == saved.build());
        saved.setLength(Length.fromMeters(12));
        System.out.println(snapshot.getLength() == fresh.getLength());
        System.out.println(saved.build().getLength().getInMeters());
        ExerciseSegment update = new ExerciseSegment.Builder(a, b, 3).setSetIndex(mark(2))
            .setWeight(Mass.fromGrams(7)).clearWeight().clearSetIndex().setSetIndex(mark(3)).build();
        System.out.println(update.getSetIndex() + "/" + (update.getWeight() == null));
        try { new ExerciseSegment.Builder(a, b, 3).setSetIndex(mark(-1)).setRepetitionsCount(mark(9)).build(); }
        catch (IllegalArgumentException e) { System.out.println(e.getMessage()); }
        try { new ExerciseSegment.Builder(b, a, 3).setSetIndex(mark(8)).build(); }
        catch (IllegalArgumentException e) { System.out.println(e.getMessage()); }
        try { new ExerciseRoute.Location.Builder(a, 91, 0).setAltitude(Length.fromMeters(mark(6))).build(); }
        catch (IllegalArgumentException e) { System.out.println(e.getMessage()); }
        ExerciseRoute.Location nested = new ExerciseRoute.Location.Builder(a, 0, -180)
            .setAltitude(new Builder(a, b).setLength(Length.fromMeters(mark(7))).build().getLength()).build();
        System.out.println(nested.getAltitude().getInMeters());
        ExerciseRoute.Location far = new ExerciseRoute.Location.Builder(a, -89.9, 179.75)
            .setAltitude(Length.fromMeters(1e20)).build();
        System.out.println((int) far.getLatitude());
        System.out.println((byte) far.getLongitude());
        System.out.println((int) far.getAltitude().getInMeters());
    }
}''')
            jar = values.platform_jar()
            classes = root / 'classes'
            subprocess.run(['javac', '-J-XX:ActiveProcessorCount=1', '-source', '8', '-target', '8', '-Xlint:none',
                            '-bootclasspath', jar, '-cp', jar, '-d', classes, caller], check=True)
            expected = subprocess.check_output(['java', '-XX:ActiveProcessorCount=1', '-cp', classes, caller.stem],
                                               timeout=20, text=True)
            self.assertEqual(expected.splitlines()[:4], ['true', 'true', 'false', 'false'])
            self.assertIn('missing time\nmissing length\n', expected)
            self.assertEqual([line for line in expected.splitlines() if line.startswith('arg')],
                             ['arg2', 'arg3', 'arg-1', 'arg6', 'arg7'])
            for profile in ('android-37.0-source', 'android-37.0'):
                with self.subTest(profile=profile):
                    self.assertEqual(zx.run_image(zx.compile_image(root, caller, profile)).decode(), expected)

    def test_invalid_exercises(self):
        with TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            caller = root / 'BadExercise.java'
            for expr in ('new ExerciseLap()', 'new ExerciseLap.Builder(a)', 'new ExerciseLap.Builder(1, 2)',
                         'new ExerciseLap.Builder(a, a).setLength(Mass.fromGrams(3))',
                         'new ExerciseSegment.Builder(a, a, 2L)', 's.setSetIndex(1.5)', 's.setRepetitionsCount(null)',
                         's.setRateOfPerceivedExertion(1.5)', 's.setWeight(Length.fromMeters(2))', 's.build(1)',
                         'new ExerciseLap.Builder(a, a).build().setLength(Length.fromMeters(3))',
                         'new ExerciseSegment.Builder(a, a, 0).build().build()',
                         'new ExerciseLap.Builder(a, a).setLength(Mass.fromGrams(1)).build()',
                         's.build().getSetIndex(0)', 's.build().getLength()', 'new ExerciseRoute.Location.Builder(a, 5)',
                         'new ExerciseRoute.Location.Builder(a, true, 0)', 's.clearWeight(3)'):
                caller.write_text('import java.time.Instant; import android.health.connect.datatypes.*; '
                                  'import android.health.connect.datatypes.units.*; public class BadExercise { '
                                  'public static void main(String[] args) { Instant a = Instant.EPOCH; '
                                  'ExerciseSegment.Builder s = new ExerciseSegment.Builder(a, a, 2); ' + expr + '; }}')
                with self.subTest(expr=expr), self.assertRaises(subprocess.CalledProcessError):
                    zx.compile_image(root, caller)

    def test_sample_edges(self):
        # Verify that these callers link with only sample members credited.
        # Unit conversions belong in helpers, as in the separate cost capture.
        def samples(archive, platform):
            files, _ = units.generate_units(archive, platform)
            return {**files, **units.record_sources(archive)}, units.sample_probes(platform)

        with TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            values.build(root, samples)
            caller = root / 'SampleEdges.java'
            caller.write_text('''import android.health.connect.datatypes.*;
import android.health.connect.datatypes.HeartRateRecord;
import android.health.connect.datatypes.StepsCadenceRecord.*;
import android.health.connect.datatypes.SleepSessionRecord.Stage;
import android.health.connect.datatypes.units.*;
import java.time.Instant;
public class SampleEdges {
    public static void main(String[] args) {
        Instant a = Instant.ofEpochSecond(-1, 100);
        Instant b = Instant.ofEpochSecond(-1, 200);
        Instant c = Instant.ofEpochSecond(-1, 300);
        HeartRateRecord.HeartRateSample h = new HeartRateRecord.HeartRateSample(1L, a);
        HeartRateRecord.HeartRateSample other = new HeartRateRecord.HeartRateSample(1, b);
        System.out.println(h.getTime() == a);
        System.out.println(h.equals(other));
        System.out.println(h.hashCode() == other.hashCode());
        System.out.println(h.equals(new HeartRateRecord.HeartRateSample(300, a)));
        System.out.println(h instanceof HeartRateRecord.HeartRateSample);
        StepsCadenceRecordSample nan = new StepsCadenceRecordSample(Double.NaN, a);
        System.out.println(nan.equals(nan));
        System.out.println(nan.hashCode());
        StepsCadenceRecordSample zero = new StepsCadenceRecordSample(0, a);
        StepsCadenceRecordSample neg = new StepsCadenceRecordSample(-0.0, a);
        System.out.println(zero.equals(neg));
        System.out.println(zero.hashCode() == neg.hashCode());
        System.out.println(new StepsCadenceRecordSample(10000, a).getRate());
        Power watts = Power.fromWatts(100000);
        PowerRecord.PowerRecordSample p = new PowerRecord.PowerRecordSample(watts, a);
        System.out.println(p.getPower() == watts);
        System.out.println((int) nan.getRate());
        System.out.println((int) neg.getRate());
        System.out.println((short) p.getPower().getInWatts());
        System.out.println((int) (p.getPower().getInWatts() * 100000.0));
        System.out.println((int) Power.fromWatts(-1e20).getInWatts());
        System.out.println((int) new SkinTemperatureRecord.Delta(TemperatureDelta.fromCelsius(-29.9), a).getDelta().getInCelsius());
        System.out.println(p.equals(new PowerRecord.PowerRecordSample(Power.fromWatts(0), a)));
        System.out.println(p.equals(h));
        Velocity speed = Velocity.fromMetersPerSecond(1000000);
        System.out.println(new SpeedRecord.SpeedRecordSample(speed, a).getSpeed() == speed);
        System.out.println(new SkinTemperatureRecord.Delta(TemperatureDelta.fromCelsius(-30), a).getDelta().getInCelsius());
        System.out.println(new android.health.connect.datatypes.SkinTemperatureRecord.Delta(TemperatureDelta.fromCelsius(30), a).getDelta().getInCelsius());
        Stage stage = new Stage(a, b, 7);
        System.out.println(stage.equals(new Stage(a, c, 7)));
        System.out.println(stage.hashCode() == new Stage(a, c, 7).hashCode());
        System.out.println(stage.getStartTime() == a);
        System.out.println(stage.getEndTime() == b);
        try { new Stage(null, b, 0); } catch (NullPointerException e) { System.out.println("missing start"); }
        try { new Stage(a, null, 0); } catch (NullPointerException e) { System.out.println("missing end"); }
        try { new SkinTemperatureRecord.Delta(null, null); }
        catch (NullPointerException e) { System.out.println("missing delta and time"); }
        try { new SpeedRecord.SpeedRecordSample(speed, null); }
        catch (NullPointerException e) { System.out.println("missing speed time"); }
        try { new Stage(a, a, -1); } catch (IllegalArgumentException e) { System.out.println(e.getMessage()); }
        try { new Stage(a, b, 8); } catch (IllegalArgumentException e) { System.out.println(e.getMessage()); }
        try { new Stage(b, a, 0); } catch (IllegalArgumentException e) { System.out.println(e.getMessage()); }
        try { new HeartRateRecord.HeartRateSample(0, a); } catch (IllegalArgumentException e) { System.out.println(e.getMessage()); }
        try { new HeartRateRecord.HeartRateSample(301L, a); } catch (IllegalArgumentException e) { System.out.println(e.getMessage()); }
        try { new HeartRateRecord.HeartRateSample(0, null); } catch (NullPointerException e) { System.out.println("missing time"); }
        try { new PowerRecord.PowerRecordSample(null, a); } catch (NullPointerException e) { System.out.println("missing power"); }
        try { new PowerRecord.PowerRecordSample(Power.fromWatts(-0.25), a); }
        catch (IllegalArgumentException e) { System.out.println(e.getMessage()); }
        try { new SpeedRecord.SpeedRecordSample(Velocity.fromMetersPerSecond(1000001), a); }
        catch (IllegalArgumentException e) { System.out.println(e.getMessage()); }
        try { new StepsCadenceRecordSample(Double.POSITIVE_INFINITY, a); }
        catch (IllegalArgumentException e) { System.out.println(e.getMessage()); }
        try { new SkinTemperatureRecord.Delta(TemperatureDelta.fromCelsius(-30.5), a); }
        catch (IllegalArgumentException e) { System.out.println(e.getMessage()); }
    }
}''')
            jar = values.platform_jar()
            classes = root / 'classes'
            subprocess.run(['javac', '-J-XX:ActiveProcessorCount=1', '-source', '8', '-target', '8', '-Xlint:none',
                            '-bootclasspath', jar, '-cp', jar, '-d', classes, caller], check=True)
            expected = subprocess.check_output(['java', '-XX:ActiveProcessorCount=1', '-cp', classes, caller.stem],
                                               timeout=20, text=True)
            self.assertEqual(expected.splitlines()[:6], ['true', 'true', 'false', 'false', 'true', 'false'])
            self.assertIn('missing time\nmissing power\n', expected)
            for profile in ('android-37.0-source', 'android-37.0'):
                with self.subTest(profile=profile):
                    self.assertEqual(zx.run_image(zx.compile_image(root, caller, profile)).decode(), expected)

    def test_invalid_samples(self):
        with TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            caller = root / 'BadSample.java'
            for expr in ('new HeartRateSample(10.5, a)', 'new HeartRateSample(1f, a)', 'new HeartRateSample(null, a)',
                         'new HeartRateSample(60, a, true)', 'new HeartRateSample(60, 0)',
                         'new HeartRateSample(60, a).getTime(1)', 'new HeartRateSample(60, a).getRate()',
                         'new PowerRecord.PowerRecordSample(Velocity.fromMetersPerSecond(3), a)',
                         'new SpeedRecord.SpeedRecordSample(Power.fromWatts(1), a)',
                         'new SkinTemperatureRecord.Delta(Temperature.fromCelsius(1), a)',
                         'new SleepSessionRecord.Stage(a, a, 1L)', 'new SleepSessionRecord.Stage(a, a)',
                         'new SleepSessionRecord.Stage(a, a, 0).getInterval()'):
                caller.write_text('import java.time.Instant; import android.health.connect.datatypes.*; '
                                  'import android.health.connect.datatypes.HeartRateRecord.HeartRateSample; '
                                  'import android.health.connect.datatypes.units.*; public class BadSample { '
                                  'public static void main(String[] args) { Instant a = Instant.EPOCH; ' + expr + '; }}')
                with self.subTest(expr=expr), self.assertRaises(subprocess.CalledProcessError):
                    zx.compile_image(root, caller)

    def test_epoch_instants(self):
        # Exercise the small calendar independently of Health Connect. Adding a
        # temporal operation must restore the full calendar for the same inputs.
        with TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            caller = root / 'EpochInstants.java'
            source = '''import java.time.Instant;
public class EpochInstants {
    static void check(Instant a) {
        if (a == null) return;
        System.out.println(a.toString());
        System.out.println(a.getEpochSecond());
        System.out.println(a.getNano());
        System.out.println(a.toEpochMilli());
        System.out.println(a.hashCode());
        System.out.println(a.plusNanos(1).minusMillis(1).isBefore(a));
        System.out.println(a.compareTo(a.minusSeconds(1)));
        System.out.println(a.compareTo(a.plusNanos(17)));
        System.out.println(a.plusMillis(86400001).minusNanos(1000001).toString());
        System.out.println(a.minusNanos(1).plusSeconds(1).isAfter(a));
        System.out.println(a.equals(Instant.ofEpochSecond(a.getEpochSecond(), a.getNano())));
    }
    public static void main(String[] args) {
        check(Instant.ofEpochMilli(-1));
        check(Instant.ofEpochSecond(0));
        check(Instant.ofEpochSecond(951782400, -1000000001L));
        check(Instant.ofEpochSecond(-2208988800L, 1999999999));
        check(Instant.ofEpochMilli(2147483648000L));
        check(Instant.ofEpochSecond(951782400, 123456000));
        check(Instant.ofEpochSecond(-62167219201L, 999999999));
        check(Instant.ofEpochSecond(253402300800L));
        // extra
    }
}'''
            jar = values.platform_jar()
            for extra in ('',
                          'System.out.println(Instant.ofEpochSecond(1).adjustInto(Instant.ofEpochSecond(5)).toString());',
                          'System.out.println(Instant.ofEpochSecond(1).plus(3, java.time.temporal.ChronoUnit.SECONDS).getEpochSecond());'):
                caller.write_text(source.replace('// extra', extra))
                subprocess.run(['javac', '-J-XX:ActiveProcessorCount=1', '-source', '8', '-target', '8', '-Xlint:none',
                                '-bootclasspath', jar, '-cp', jar, '-d', root, caller], check=True)
                expected = subprocess.check_output(['java', '-XX:ActiveProcessorCount=1', '-cp', root, caller.stem], timeout=20)
                for profile in ('android-37.0-source', 'android-37.0', 'jdk-21'):
                    with self.subTest(profile=profile, extra=extra):
                        image = zx.compile_image(root, caller, profile)
                        self.assertEqual(zx.run_image(image), expected)
                        self.assertEqual(b'$TimeEnum' in image.read_bytes(), bool(extra))

    def test_divisor_checks(self):
        with TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            caller = root / 'Divisors.java'
            caller.write_text('''public class Divisors {
    static int calls;
    static int divisor() { calls++; return 0; }
    public static void main(String[] args) {
        int value = -257;
        System.out.println(value % 8);
        System.out.println(value / 60);
        System.out.println(value % 0x10);
        System.out.println(value / 010);
        try { System.out.println(value / divisor()); }
        catch (ArithmeticException e) { System.out.println(calls); }
        try { System.out.println(value % (1 - calls)); }
        catch (ArithmeticException e) { System.out.println("remainder"); }
        try { System.out.println(value / 0); }
        catch (ArithmeticException e) { System.out.println("division"); }
    }
}''')
            subprocess.run(['javac', '-J-XX:ActiveProcessorCount=1', '-d', root, caller], check=True)
            expected = subprocess.check_output(['java', '-XX:ActiveProcessorCount=1', '-cp', root, caller.stem], timeout=20)
            for profile in ('android-37.0-source', 'jdk-21'):
                with self.subTest(profile=profile):
                    self.assertEqual(zx.run_image(zx.compile_image(root, caller, profile)), expected)

    def test_instant_order(self):
        # The interval constructor uses Instant.compareTo. Check its exact result
        # as well as the ordering predicates, including equal seconds and offsets.
        with TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            caller = root / 'InstantOrder.java'
            caller.write_text('''import java.time.Instant;
import java.time.OffsetDateTime;
public class InstantOrder {
    static void check(Instant a, Instant b) {
        if (a == null) return;
        if (b == null) return;
        System.out.println(a.compareTo(b));
        System.out.println(b.compareTo(a));
        System.out.println(a.isBefore(b));
        System.out.println(a.isAfter(b));
        System.out.println(a.equals(b));
    }
    public static void main(String[] args) {
        check(Instant.MIN, Instant.MAX);
        check(Instant.MAX.minusSeconds(1), Instant.MAX);
        check(Instant.MIN.plusSeconds(1), Instant.MIN);
        check(Instant.ofEpochSecond(-1, 999999999), Instant.EPOCH);
        check(Instant.ofEpochSecond(-100, 999999999), Instant.ofEpochSecond(-100, 1));
        check(Instant.ofEpochSecond(0, -1), Instant.ofEpochSecond(-1, 999999999));
        check(Instant.parse("1999-12-31T23:59:59Z"), Instant.parse("2000-01-01T00:00:00Z"));
        check(Instant.parse("2024-03-01T00:00:00Z"), Instant.parse("2024-02-29T23:59:59Z"));
        check(Instant.parse("2024-03-29T00:00:00Z"), Instant.parse("2024-03-28T23:59:59Z"));
        check(Instant.ofEpochSecond(2147483648L), Instant.ofEpochSecond(2147483647L));
        String a = "2024-03-01T00:30:00+01:00";
        String b = "2024-02-29T23:30:00Z";
        System.out.println(OffsetDateTime.parse(a).isEqual(OffsetDateTime.parse(b)));
        System.out.println(OffsetDateTime.parse(a).isBefore(OffsetDateTime.parse(b)));
        System.out.println(OffsetDateTime.parse(a).isAfter(OffsetDateTime.parse(b)));
        check(OffsetDateTime.parse(a).toInstant(), OffsetDateTime.parse(b).toInstant());
    }
}''')
            jar = values.platform_jar()
            subprocess.run(['javac', '-J-XX:ActiveProcessorCount=1', '-source', '8', '-target', '8', '-Xlint:none',
                            '-bootclasspath', jar, '-cp', jar, '-d', root, caller], check=True)
            expected = subprocess.check_output(['java', '-XX:ActiveProcessorCount=1', '-cp', root, caller.stem], timeout=20)
            for profile in ('android-37.0-source', 'android-37.0'):
                with self.subTest(profile=profile):
                    self.assertEqual(zx.run_image(zx.compile_image(root, caller, profile)), expected)

    def test_health_pairs(self):
        folder = values.ROOT / 'tests/benchmarks/coverage'
        cost = json.loads((folder / 'android-goal-cost.json').read_text())
        original = json.loads((folder / 'android-aosp-health_units.json').read_text())
        pair = json.loads((folder / 'android-health-pair.json').read_text())
        first = json.loads((folder / 'android-health-optimized.json').read_text())
        self.check_health_pair(folder, cost, original, first, pair)

    def test_compact_health_pairs(self):
        folder = values.ROOT / 'tests/benchmarks/coverage'
        cost = json.loads((folder / 'android-goal-cost.json').read_text())
        first = json.loads((folder / 'android-health-optimized.json').read_text())
        previous = json.loads((folder / 'android-health-pair.json').read_text())['after']
        compact = json.loads((folder / 'android-health-compact.json').read_text())
        pair = json.loads((folder / 'android-health-compact-pair.json').read_text())
        self.check_health_pair(folder, cost, first, compact, pair, previous)

    def test_scalar_health_pairs(self):
        folder = values.ROOT / 'tests/benchmarks/coverage'
        cost = json.loads((folder / 'android-goal-cost.json').read_text())
        compact = json.loads((folder / 'android-health-compact.json').read_text())
        previous = json.loads((folder / 'android-health-compact-pair.json').read_text())['after']
        scalar = json.loads((folder / 'android-health-scalar.json').read_text())
        pair = json.loads((folder / 'android-health-scalar-pair.json').read_text())
        self.check_health_pair(folder, cost, compact, scalar, pair, previous, scalar_run=True)

    def check_health_pair(self, folder, cost, original, optimized, pair, previous=None, scalar_run=False):
        before, after = pair['before'], pair['after']
        self.assertEqual(original['probes'], optimized['probes'])
        ids = {key for probe in original['probes'].values() for key in probe['ids']}
        self.assertEqual(summary.check(optimized, ids, 'health_units'), ids)
        self.assertEqual(optimized['artifacts']['worker'], pair['worker'])
        if scalar_run:
            # Concurrent builds separated the independent four-executor run,
            # paired timing, and byte-for-byte reproduction of the timed images.
            rebuilt = json.loads((folder / 'android-health-scalar-rebuild.json').read_text())
            inputs = dict(after['inputs'])
            self.assertEqual(optimized['artifacts']['compiler'],
                             '6693477c00314625027579f50c67b9180957c5b6a9dabcdf540a6a95574a520d')
            self.assertEqual(inputs['build/ziran-compile'],
                             'e1cdfb43786c12e8a709491c76705d8dad0e1e816a1bdc560be875347574a8b4')
            inputs['build/ziran-compile'] = '9cf3f9c3d6851173b60210e32f6a05ccd600ac93adbb81f2e32a10774b3af5ee'
            self.assertEqual(rebuilt['inputs'], inputs)
            self.assertEqual(rebuilt['images'], {
                key: {field: row[field] for field in ('caller', 'output', 'image', 'bytes')}
                for key, row in after['images'].items()
            })
        else:
            self.assertEqual(optimized['artifacts']['compiler'], after['inputs']['build/ziran-compile'])
        script = folder / 'android_health_pair.py'
        # Pin historical harnesses before size reporting and before allowing
        # the shared numeric helpers to change between builds.
        if scalar_run:
            script_hash = values.sdk.sha256_of(script)
        elif previous:
            script_hash = 'b1d8af42db24b5be60215a0b2fe2e77062a3f4b9e68905b7d2be5d2dacda3ca0'
        else:
            script_hash = '05c391c6b4c7f400fb1dc405aa141cbad94ee9656b8e87a89302002782d8eb1e'
        self.assertEqual(before['inputs'][str(script.relative_to(values.ROOT))], script_hash)
        for path in (folder / 'android-goal-cost.json', Path(units.__file__)):
            self.assertEqual(before['inputs'][str(path.relative_to(values.ROOT))], values.sdk.sha256_of(path))
        self.assertEqual(before['inputs'].keys(), after['inputs'].keys())
        changed = {k for k, v in before['inputs'].items() if after['inputs'][k] != v}
        headers = ['calendar.h', 'health_exercises.h', 'health_samples.h', 'parser.c' if previous else 'health_units.h']
        if scalar_run:
            headers.extend(['wrappers.h', 'health_goals.h', 'health_units.h'])
        self.assertEqual(changed, {'build/ziran-compile'} | {'src/compiler/frontends/java/' + name for name in headers})
        if previous:
            # The new baseline includes intervening Java collection work.
            # Pin that parser separately and require identical Health inputs.
            for key, digest in previous['inputs'].items():
                if scalar_run and key == 'src/compiler/frontends/java/parser.c':
                    digest = 'e04e99d4c7921179891be3e299824e7f4fa2152a0232ebcc76fecc68882d0d36'
                if key not in ('build/ziran-compile', str(script.relative_to(values.ROOT))):
                    self.assertEqual(before['inputs'][key], digest)

        cases = {'RateSamples', 'UnitSamples', 'SleepStages', 'ExerciseLaps', 'ExerciseSegments', 'ExerciseRouteLocations'}
        expected = {f'{name}-{n}' for name in cases for n in (0, 256, 1024)}
        self.assertEqual(set(before['images']), expected)
        self.assertEqual(set(after['images']), expected)
        for name in cases:
            for control in cost['runs'][name].values():
                key = f"{name}-{control['iterations']}"
                with self.subTest(case=key):
                    old, new = before['images'][key], after['images'][key]
                    for field in ('caller', 'output'):
                        self.assertEqual(old[field], control[field])
                    if previous:
                        self.assertEqual(old['frames'], previous['images'][key]['frames'])
                        self.assertGreater(new['bytes'], 0)
                        self.assertLess(new['bytes'], old['bytes'])
                        baseline = name + '-0'
                        extra = new['frames'] - after['images'][baseline]['frames']
                        prior = old['frames'] - before['images'][baseline]['frames']
                        if (scalar_run or name.startswith('Exercise')) and control['iterations']:
                            self.assertLess(extra, prior)
                        else:
                            self.assertEqual(extra, prior)
                    else:
                        for field in ('image', 'frames'):
                            self.assertEqual(old[field], control[field])
                    for field in ('caller', 'output'):
                        self.assertEqual(old[field], new[field])
                    if control['iterations'] == 256:
                        self.assertEqual(new['caller'], optimized['artifacts'][name + '.java'])
                        self.assertEqual(new['output'], sha256(optimized['probes'][name]['output'].encode()).hexdigest())
                    self.assertNotEqual(old['image'], new['image'])
                    self.assertLess(new['frames'], old['frames'])
                    for row in (old, new):
                        self.assertEqual(len(row['samples_ns']), 12)
                        self.assertTrue(all(t > 0 for t in row['samples_ns']))
                        self.assertEqual(median(row['samples_ns']), row['median_ns'])
                    savings = [a - b for a, b in zip(old['samples_ns'], new['samples_ns'])]
                    self.assertEqual(median(savings), new['median_saved_ns'])
                    self.assertEqual(sum(t > 0 for t in savings), new['faster_pairs'])
