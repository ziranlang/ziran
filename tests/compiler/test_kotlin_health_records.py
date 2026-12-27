"""CLI contract for the pinned AndroidX connect-client 1.1.0 AAR."""
from io import BytesIO
from pathlib import Path
import re
import runpy
import struct
import subprocess
import sys
import tempfile
import unittest
import zipfile


GENERATOR = Path(__file__).with_name('kotlin_health_records.py')
RECORDS = '''
ActiveCaloriesBurnedRecord
BasalBodyTemperatureRecord
BasalMetabolicRateRecord
BloodGlucoseRecord
BloodPressureRecord
BodyFatRecord
BodyTemperatureRecord
BodyWaterMassRecord
BoneMassRecord
CervicalMucusRecord
CyclingPedalingCadenceRecord
DistanceRecord
ElevationGainedRecord
ExerciseSessionRecord
FloorsClimbedRecord
HeartRateRecord
HeartRateVariabilityRmssdRecord
HeightRecord
HydrationRecord
IntermenstrualBleedingRecord
LeanBodyMassRecord
MenstruationFlowRecord
MenstruationPeriodRecord
MindfulnessSessionRecord
NutritionRecord
OvulationTestRecord
OxygenSaturationRecord
PlannedExerciseSessionRecord
PowerRecord
RespiratoryRateRecord
RestingHeartRateRecord
SexualActivityRecord
SkinTemperatureRecord
SleepSessionRecord
SpeedRecord
StepsCadenceRecord
StepsRecord
TotalCaloriesBurnedRecord
Vo2MaxRecord
WeightRecord
WheelchairPushesRecord
'''.split()
EXPECTED = [f'androidx.health.connect.client.records.{name}' for name in RECORDS]


def generate(*args):
    return subprocess.run(
        [sys.executable, GENERATOR, *args], capture_output=True, text=True, timeout=30
    )


class KotlinHealthRecordsTest(unittest.TestCase):
    def test_class_access_and_package_filters(self):
        record_names = runpy.run_path(str(GENERATOR))['record_names']
        # Minimal class prefixes through access_flags, with an empty constant pool.
        with zipfile.ZipFile(BytesIO(), 'w') as jar:
            for name, flags in [('PublicRecord', 0x0031), ('HiddenRecord', 0x0030),
                                ('InterfaceRecord', 0x0601), ('Outer$InnerRecord', 0x0031),
                                ('sub/OtherRecord', 0x0031), ('RecordKt', 0x0031)]:
                jar.writestr(f'androidx/health/connect/client/records/{name}.class',
                             struct.pack('>IHHHH', 0xCAFEBABE, 0, 52, 1, flags))
            self.assertEqual(record_names(jar), ['androidx.health.connect.client.records.PublicRecord'])

    def test_default_prints_sorted_public_record_classes(self):
        result = generate()
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn('androidx.health.connect:connect-client:1.1.0', result.stdout)
        self.assertIn('static const char *const kotlin_health_records[] = {', result.stdout)
        self.assertIn('ce1601af0ef671ec6a76b0f29d2af22acc578e408c7107d08ea23067d3822593', result.stdout)
        self.assertEqual(re.findall(r'"([^"\n]*)"', result.stdout), EXPECTED)

    def test_check_detects_drift_without_rewriting(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / 'records.h'
            generated = generate()
            self.assertEqual(generated.returncode, 0, generated.stderr)
            path.write_text(generated.stdout, encoding='utf-8')
            result = generate('--check', path)
            self.assertEqual(result.returncode, 0, result.stderr)

            drifted = generated.stdout.replace(EXPECTED[0], 'StaleRecord')
            path.write_text(drifted, encoding='utf-8')
            result = generate('--check', path)
            self.assertNotEqual(result.returncode, 0)
            self.assertEqual(path.read_text(encoding='utf-8'), drifted)

    def test_aar_rejects_hash_mismatch_before_extraction(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / 'connect-client-1.1.0.aar'
            with zipfile.ZipFile(path, 'w') as archive:
                archive.writestr('classes.jar', b'invalid jar')
            result = generate('--aar', path)
            self.assertNotEqual(result.returncode, 0)
            self.assertEqual(result.stdout, '')
            self.assertIn('SHA256 mismatch', result.stderr)


if __name__ == '__main__':
    unittest.main()
