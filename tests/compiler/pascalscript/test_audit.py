"""Exercise cancellation with a real process and a long-running child."""

from pathlib import Path
import signal
import subprocess
import tempfile
import time
import unittest

from audit import run_group, stop


class AuditLifetime(unittest.TestCase):
    def test_cancel(self):
        for sig in (signal.SIGTERM, signal.SIGHUP, None):
            with self.subTest(sig=sig), tempfile.TemporaryDirectory() as work:
                script = 'sleep 20 & echo $! > child; '
                if sig:
                    script += f'kill -{sig.value} "$PPID"; '
                    previous = signal.signal(sig, stop)
                try:
                    with self.assertRaises(SystemExit if sig else subprocess.TimeoutExpired) as error:
                        run_group(['sh', '-c', script + 'wait'], work, None, timeout=1)
                finally:
                    if sig:
                        signal.signal(sig, previous)
                if sig:
                    self.assertEqual(error.exception.code, 128 + sig)
                pid = int((Path(work) / 'child').read_text())
                for _ in range(100):
                    try:
                        state = Path(f'/proc/{pid}/stat').read_text().split()[2]
                    except (FileNotFoundError, ProcessLookupError):
                        break
                    if state == 'Z':
                        break
                    time.sleep(0.01)
                else:
                    self.fail(f'compiler child {pid} outlived the audit')


if __name__ == '__main__':
    unittest.main()
