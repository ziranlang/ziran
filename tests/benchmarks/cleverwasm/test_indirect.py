"""Exercise wasm2c table lowering through the Linux ZX01 runner."""
import json
import os
from pathlib import Path
import signal
import subprocess
import struct
from tempfile import TemporaryDirectory
import unittest

from adapt import adapt
from build import ROOT, compile_zx


MODULE = '''(module
  (type $unary (func (param i32) (result i32)))
  (type $alias (func (param i32) (result i32)))
  (table 9 funcref)
  (global $n (mut i32) (i32.const 0))
  (func $add (type $unary) local.get 0 i32.const 3 i32.add)
  (func $sub (type $alias) local.get 0 i32.const 12 i32.sub)
  (func $param (param f32) (result i32) i32.const 42)
  (func $result (param i32) (result f32) f32.const 42)
  (func $set i32.const 20 global.set $n)
  (elem (i32.const 1) func $add $param $result $add $add $set)
  (elem (i32.const 4) funcref (ref.func $sub) (ref.null func))
  (func (export "run") (param i32) (result i32)
    i32.const 6 call_indirect (param) (result)
    global.get $n local.get 0 call_indirect (type $alias)))'''


class IndirectTest(unittest.TestCase):
    def setUp(self):
        work = TemporaryDirectory()
        self.addCleanup(work.cleanup)
        self.guest = Path(work.name) / 'guest.c'

    def translate(self, module):
        wat = self.guest.with_suffix('.wat')
        wasm = self.guest.with_suffix('.wasm')
        wat.write_text(module)
        subprocess.run(['wat2wasm', wat, '-o', wasm], check=True)
        subprocess.run(['wasm2c', '-n', 'guest', wasm, '-o', self.guest], check=True)

    def source(self, index):
        return adapt(self.guest, dict(id='test', export='run', args=[index]), samples=1, warmups=0)

    def invoke(self, index):
        tools = Path(os.environ.get('BUILD_DIR', ROOT / 'build'))
        source = self.guest.with_name('bench.c')
        image = source.with_suffix('.zx')
        source.write_text(self.source(index))
        compile_zx([tools / 'ziran-compile', 'build', source, '--target', 'zx', '-o', image], 45)
        with image.open('rb') as stream:
            header = stream.read(16)
        magic, revision, size, flags = struct.unpack('<4sIII', header)
        self.assertEqual((magic, size), (b'ZX01', image.stat().st_size))
        self.assertIn(flags, (7, 23, 39, 55))
        self.assertIn(revision, (1, 2))
        return subprocess.run(['prlimit', '--core=0', '--', tools / 'ziran-run', image],
                              timeout=10, capture_output=True)

    def test_dispatch(self):
        self.translate(MODULE)
        for index, expected in [(1, 23), (4, 8)]:
            with self.subTest(index=index):
                result = self.invoke(index)
                self.assertEqual(result.returncode, 0, result.stderr)
                self.assertEqual(json.loads(result.stdout)['value'], expected)

    def test_mixed_arguments(self):
        self.translate('''(module
          (type $mix (func (param i32 f64 i64) (result i64)))
          (table 1 funcref)
          (func $mix (type $mix)
            local.get 2 local.get 0 i64.extend_i32_u i64.sub
            local.get 1 i64.trunc_f64_u i64.add)
          (elem (i32.const 0) func $mix)
          (func (export "run") (param i32) (result i32)
            i32.const 8 f64.const 4 i64.const 23 local.get 0
            call_indirect (type $mix) i32.wrap_i64))''')
        result = self.invoke(0)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(json.loads(result.stdout)['value'], 19)

    def test_traps(self):
        self.translate(MODULE)
        # Hole, wrong parameter, wrong result, overwritten slot, exact bound, unsigned -1.
        for index in [0, 2, 3, 5, 9, 0xffffffff]:
            with self.subTest(index=index):
                result = self.invoke(index)
                self.assertEqual(result.returncode, -signal.SIGABRT, result.stderr)
                self.assertEqual(result.stdout, b'')

    def test_no_matching_slots(self):
        self.translate('''(module (table 1 funcref)
          (func (export "run") (param i32) (result i32)
            local.get 0 call_indirect (result i32)))''')
        self.assertEqual(self.invoke(0).returncode, -signal.SIGABRT)

    def test_reject_mutation(self):
        self.translate(MODULE.replace('global.get $n',
                                      'i32.const 1 ref.null func table.set 0 global.get $n'))
        with self.assertRaisesRegex(ValueError, 'dynamic table'):
            self.source(1)

    def test_reject_bad_segment(self):
        self.translate(MODULE.replace('(table 9', '(table 6'))
        with self.assertRaisesRegex(ValueError, 'segment bounds'):
            self.source(1)


if __name__ == '__main__':
    unittest.main()
