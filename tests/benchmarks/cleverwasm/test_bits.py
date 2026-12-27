"""Exercise the guest adapter's special IEEE values through the ZX C99 frontend."""
import os
from pathlib import Path
import signal
import subprocess
from tempfile import TemporaryDirectory
import unittest

from build import ROOT, compile_zx


class GuestBits(unittest.TestCase):
    def invoke(self, body, *, float_memory=False):
        here = Path(__file__).resolve().parent
        tools = Path(os.environ.get('BUILD_DIR', ROOT / 'build'))
        with TemporaryDirectory() as temp:
            source = Path(temp) / 'special.c'
            image = source.with_suffix('.zx')
            prefix = '#define GUEST_FLOAT_MEMORY 1\n' if float_memory else ''
            source.write_text(prefix + (here / 'guest.h').read_text() + (here / 'bits.h').read_text()
                              + '\nint main(void) {\n' + body + '\n}\n')
            compile_zx([tools / 'ziran-compile', 'build', source, '--target', 'zx', '-o', image], 45)
            return subprocess.run(['prlimit', '--core=0', '--', tools / 'ziran-run', image],
                                  timeout=10, capture_output=True)

    def test_bound_data_view_survives_growth(self):
        result = self.invoke("""
          page_limit = 2;
          allocate_memory(1);
          zxv_call3(setf64, zx(1), zx(1.25), zx(1));
          if (load64(1) != 0x3ff4000000000000ULL) return 1;
          if (grow(1) != 1) return 2;
          if (zxv_as_number(zxv_call2(getf64, zx(1), zx(1))) != 1.25) return 3;
          zxv_call3(setf32, zx(65537), zx(-2.5), zx(1));
          if (zxv_as_number(zxv_call2(getu32, zx(65537), zx(1))) != 0xc0200000u) return 4;
          return 0;
        """, float_memory=True)
        self.assertEqual(result.returncode, 0, result.stderr)

    def test_special_values(self):
        result = self.invoke('''
          if (!isnan(f32_reinterpret_i32(0x7fc00000u))) return 1;
          if (!isnan(f64_reinterpret_i64(0x7ff8000000000000ULL))) return 2;
          if (f32_reinterpret_i32(0x7f800000u) != INFINITY) return 3;
          if (f64_reinterpret_i64(0xfff0000000000000ULL) != -INFINITY) return 4;
          if (!signbit(f32_reinterpret_i32(0x80000000u))) return 5;
          if (signbit(f64_reinterpret_i64(0))) return 6;
          if (f64_reinterpret_i64(0x3ff0000000000000ULL) != 1.0) return 7;
          return 0;
        ''')
        self.assertEqual(result.returncode, 0, result.stderr)

    def test_unsupported_payloads(self):
        for value in ('f32_reinterpret_i32(0x7fc00001u)',
                      'f64_reinterpret_i64(0x7ff0000000000001ULL)',
                      'i64_reinterpret_f64(NAN)'):
            with self.subTest(value=value):
                result = self.invoke(f'return {value} == 0;')
                self.assertEqual(result.returncode, -signal.SIGABRT, result.stderr)


if __name__ == '__main__':
    unittest.main()
