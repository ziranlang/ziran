"""Keep media diagnostics separate from benchmark evidence."""

from contextlib import redirect_stdout
import io
import subprocess
import unittest
from unittest.mock import patch

import ndk_media_trace as trace


class MediaTrace(unittest.TestCase):
    def test_all_cases_in_original_order_without_changing_probe(self):
        for ref, count in ((trace.extractor, 32), (trace.datasource, 17), (trace.g711, 44)):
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
        lines = ''.join(f'begin {i}\nend {i} {int(i != 7)}\n' for i in range(17))
        with redirect_stdout(io.StringIO()), self.assertRaisesRegex(ValueError, r'Failed trace cases: \[7\]'):
            trace.describe(trace.datasource, lines)
