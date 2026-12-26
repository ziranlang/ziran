from pathlib import Path
import subprocess
import tempfile
import unittest

from overlap import PAGE, ROOT, HERE, compare, costs, matches, resident_savings, trace_ids


class Accounting(unittest.TestCase):
    def test_residency(self):
        a = {0:'a', 1:'b', 3:'d'}
        self.assertEqual(resident_savings([a, a]), 0)
        self.assertEqual(resident_savings([a, a, {1:'c', 2:'e'}, {1:'f', 3:'g'}]), 3*PAGE)
        row = {'refs':3, 'costs':{'opcodes':8, 'operands':PAGE-16, 'pointers':8}}
        self.assertEqual(costs([row], 10, 5)['net'], PAGE-55)

    def test_changed_bytes(self):
        f = dict(module='m', typed=('sig', 'ir'), raw='op', record=b'abcd')
        for i in range(4):
            other = dict(f, record=b'abcd'[:i]+b'x'+b'abcd'[i+1:])
            self.assertEqual([r for r,_ in matches([f], [other])], ['potential'])
        self.assertEqual([r for r,_ in matches([f,f],[f])], ['exact'])
        self.assertFalse(list(matches([f], [dict(f, typed=('other','ir'))])))

    def test_profiles(self):
        with tempfile.TemporaryDirectory() as temp:
            trace = Path(temp)/"profile"
            trace.write_text("function_id\tinterpreted\tcompiled\n9\t1\t0\nloaded\t0\t0\n")
            self.assertEqual(trace_ids(trace), {9})
            trace.write_text("operation\tmodule\nf#7\tm\n# dropped=0 incomplete=0\n")
            self.assertEqual(trace_ids(trace), {7})
            trace.write_text("# dropped=2 incomplete=0\n")
            with self.assertRaises(ValueError):
                trace_ids(trace)

    def test_controls(self):
        binary = ROOT/'build/overlap'
        with tempfile.TemporaryDirectory() as temp:
            folder = Path(temp)
            source = folder/'main.ts'
            dep = folder/'lib.ts'
            a = 'export function first(x: number): number { return x + 79; }\n'
            b = 'export function second(x: number): number { return x * 13; }\n'
            def build(label, definitions=a+b, arg='number'):
                dep.write_text(f'export function echo(x: {arg}): number {{ return x ? 10 : 20; }}\n')
                source.write_text('import { echo } from "./lib";\n'+definitions+
                                  'console.log(echo(first(1)),second(2));\n')
                path = folder/(label+'.zx')
                subprocess.run([ROOT/'ziran','build',source,'--target','zx','-o',path], check=True,
                               stdout=subprocess.DEVNULL)
                return path
            base = build('base')
            same = build('same')
            modes = ['all']*2
            def pair(path):
                return compare([base,path], modes, binary)
            equal = pair(same)
            self.assertTrue(equal['wire']['identical'])
            self.assertEqual(equal['exact']['functions'],equal['images'][0]['linked'])
            self.assertEqual(pair(base)['wire']['identical_gain'],0)
            self.assertGreater(equal['wire']['identical_gain'],0)
            for path in [build('order', b+a), build('literal', a.replace('79','81')+b),
                         build('import',arg='any'),build('extra',a+b+'export function extra(){return 7;}\n')]:
                result = pair(path)
                self.assertFalse(result['wire']['identical'], path.name)
                self.assertLess(result['exact']['functions'],max(x['linked'] for x in result['images']), path.name)
            slow = folder/'reader'
            subprocess.run(['sh',HERE/'overlap-build.sh',slow,'-O0'],check=True)
            self.assertEqual(equal,compare([base,same],modes,slow))
            invalid = folder/'invalid.zx'
            invalid.write_bytes(base.read_bytes()[:-4])
            with self.assertRaises(subprocess.CalledProcessError):
                pair(invalid)


if __name__ == '__main__':
    unittest.main()
