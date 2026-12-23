# Covers: stdlib.unittest stdlib.traceback
import unittest
class T(unittest.TestCase):
    def setUp(self): self.x = [1, 2]
    def test_add(self): self.assertEqual(1 + 1, 2)
    def test_bad(self): self.assertEqual(self.x, [1, 3], 'lists')
    def test_err(self): raise KeyError('gone')
    def test_raises(self):
        with self.assertRaises(ZeroDivisionError) as c: 1 // 0
        self.assertIn('zero', str(c.exception)); self.assertRaisesRegex(ValueError, 'inv.*', int, 'x')
    @unittest.skip('later')
    def test_skip(self): pass
    @unittest.expectedFailure
    def test_exp(self): self.assertTrue(False)
    def test_sub(self):
        for i in range(4):
            with self.subTest(i=i): self.assertNotEqual(i, 2)
    def test_warn(self):
        import warnings
        with self.assertWarns(DeprecationWarning): warnings.warn('x', DeprecationWarning)
import io, traceback
for case in (T,):
    out = io.StringIO()
    result = unittest.TextTestRunner(stream=out, verbosity=2).run(unittest.defaultTestLoader.loadTestsFromTestCase(case))
    print(result.testsRun, len(result.failures), len(result.errors), len(result.skipped), len(result.expectedFailures), result.wasSuccessful())
    print([line for line in out.getvalue().splitlines() if line.startswith('test_')])
    print([text.splitlines()[-1] for _, text in result.errors + result.failures])
class C(unittest.TestCase):
    @classmethod
    def setUpClass(cls): cls.log = ['class']
    def setUp(self): self.addCleanup(self.log.append, 'clean')
    def tearDown(self): self.log.append('down')
    def test_a(self): self.assertDictEqual({1: 2}, {1: 2}); self.assertAlmostEqual(1.00000001, 1); self.assertIsInstance(3, int); self.assertCountEqual([1, 2], [2, 1])
    def test_b(self):
        for f in (lambda: self.assertDictEqual({1: 2}, {1: 3}), lambda: self.assertMultiLineEqual('a\nb\n', 'a\nc\n'), lambda: self.assertIn(1, [2]), lambda: self.assertIsNone(3), lambda: self.assertGreater(1, 2), lambda: self.assertSetEqual({1}, {2}), lambda: self.assertAlmostEqual(1, 2), lambda: self.assertCountEqual([1], [2]), lambda: self.fail('no')):
            try: f()
            except self.failureException as e: print(e)
r = unittest.TestResult(); s = unittest.TestSuite([C('test_a'), C('test_b')]); s.run(r); print(r, C.log, s.countTestCases(), C('test_a'), C('test_a').id())
try: raise ValueError('v') from KeyError('k')
except ValueError as e: print(traceback.format_exception_only(e), traceback.format_exc().splitlines()[-1])
