"""Keep media diagnostics separate from benchmark evidence."""

from contextlib import redirect_stdout
import io
import subprocess
import unittest
from unittest.mock import patch

import ndk_media_trace as trace


class MediaTrace(unittest.TestCase):
    def test_stage_markers_do_not_repeat_reads(self):
        wave = trace.program(trace.extractor)
        for name, before, after in [('setDataSourceFd', 'bind offset', 'bound %d'),
                                    ('selectTrack', 'select %d', 'selected %d'),
                                    ('getSampleSize', 'query sample size', 'sample size %d'),
                                    ('readSampleData', 'reading sample', 'read capacity')]:
            call = 'AMediaExtractor_' + name + '('
            with self.subTest(name=name):
                self.assertEqual(wave.count(call), 1)
                self.assertLess(wave.index(before), wave.index(call))
                self.assertLess(wave.index(call), wave.index(after))
                self.assertEqual(wave.count('trace_' + name + '('), 1 + trace.extractor.probe.program().count(call))
        callback = trace.program(trace.datasource)
        self.assertEqual(callback.count('trace_supply(opaque, offset, buffer, n)'), 1)
        self.assertIn('callback offset %lld requested %d returned %d', callback)
        self.assertNotIn('AMediaExtractor_getSampleSize(', callback)

    def test_pcm_diagnostics_use_the_original_output_and_fail_closed_on_drift(self):
        codec = trace.program(trace.g711)
        self.assertEqual(codec.count('AMediaCodec_getOutputBuffer('), 1)
        self.assertIn('missing PCM buffer', codec)
        self.assertIn('PCM seed %d byte %d expected %d got %d', codec)
        self.assertIn('PCM seed %d matched 512 bytes', codec)
        original = trace.g711.probe.program()
        for changed in (original.replace('2 * seed', 'seed * 2'), original * 2):
            with self.assertRaisesRegex(ValueError, 'diagnostic site'):
                trace.trace_pcm(changed)

    def test_all_cases_in_original_order_without_changing_probe(self):
        for ref, count in ((trace.extractor, 32), (trace.datasource, 24), (trace.g711, 44)):
            original = ref.device_program()
            with self.subTest(probe=ref.__name__):
                guest = trace.program(ref)
                device = trace.program(ref, True)
                self.assertEqual(original, ref.device_program())
                self.assertNotIn('alarm(', guest)
                self.assertIn('alarm(20)', device)
                self.assertEqual(guest.count('printf("begin '), count)
                self.assertEqual(guest.count('printf("end '), count)
                self.assertEqual(guest, device.replace('#include <unistd.h>\n', '', 1)
                                 .replace('    setbuf(stdout, NULL); alarm(20);\n', ''))
                lines = ''.join(f'begin {i}\nend {i} 1\n' for i in range(count))
                with redirect_stdout(io.StringIO()):
                    trace.describe(ref, lines)
                with self.assertRaises(ValueError):
                    ref.validate(lines)

    def test_device_session_boundary_keeps_all_wave_cases_in_order(self):
        for ref in (trace.extractor, trace.datasource):
            source = ref.device_program()
            self.assertLess(source.index('fork()'), source.index('  { int ok = 0;'))
            before, after = source.split('waitpid(child, &status, 0)')
            cases = list(trace.cases(ref))
            for part in (before, after):
                self.assertEqual(part.count('  { int ok = 0;'), len(cases) // 2)
            for _, _, body in cases:
                self.assertIn(body, source)
                source = source.split(body, 1)[1]
        for source in ('', 'xx'):
            with self.assertRaises(ValueError):
                trace.extractor.split_sessions(source, 'x')

    def test_last_started_case_survives_alarm_and_adb_timeout(self):
        partial = 'begin 0\nadvance 1\nend 0 1\nbegin 1\n'
        for failure in (subprocess.CalledProcessError(142, 'adb', output=partial),
                        subprocess.TimeoutExpired('adb', 30, output=partial.encode())):
            with self.subTest(error=type(failure)), redirect_stdout(io.StringIO()) as out:
                with patch.object(trace.targets, 'moto_runs', side_effect=failure) as run:
                    with self.assertRaisesRegex(ValueError, 'case 1.*setDataSourceFd'):
                        trace.run_device(trace.extractor, 'probe')
                    run.assert_called_once_with('probe', 0)
                self.assertIn('advance 1', out.getvalue())

    def test_reject_missing_duplicate_out_of_order_and_failed_checks(self):
        for text in ('', 'begin 0\nend 1 1', 'begin 0\nbegin 0', 'end 0 1', 'begin 0\nend 0 2'):
            with self.subTest(text=text), redirect_stdout(io.StringIO()), self.assertRaises(ValueError):
                trace.describe(trace.datasource, text)
        lines = ''.join(f'begin {i}\nend {i} {int(i != 7)}\n' for i, _ in enumerate(trace.cases(trace.datasource)))
        with redirect_stdout(io.StringIO()), self.assertRaisesRegex(ValueError, r'Failed trace cases: \[7\]'):
            trace.describe(trace.datasource, lines)
