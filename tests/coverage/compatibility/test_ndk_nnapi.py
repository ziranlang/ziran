"""Guard the NNAPI inventory, ELF checks and behavioral reference format."""

import unittest

import ndk_nnapi as probe
import ndk_nnapi_reference as reference
import ndk_targets as targets


class NeuralNetworks(unittest.TestCase):
    def test_api_28_surface(self):
        methods = {
            'Memory': 'createFromFd',
            'Model': 'create addOperand setOperandValue setOperandValueFromMemory addOperation identifyInputsAndOutputs '
                     'relaxComputationFloat32toFloat16 finish',
            'Compilation': 'create setPreference finish',
            'Execution': 'create setInput setOutput setInputFromMemory setOutputFromMemory startCompute',
            'Event': 'wait',
        }
        names = {f'ANeuralNetworks{kind}_{name}' for kind, group in methods.items() for name in group.split()}
        self.assertEqual(set(probe.groups()), names)
        self.assertEqual(probe.LIBRARIES, dict.fromkeys(names, 'libneuralnetworks.so'))
        self.assertEqual(reference.HELPERS, {f'ANeuralNetworks{kind}_free' for kind in methods})
        self.assertEqual(sum(map(len, probe.groups().values())), 44)

    def test_library_binding(self):
        self.assertNotIn('dladdr(', probe.program())
        for abi in (targets.ARM, targets.ARM64, targets.X86, targets.X64):
            body = reference.device_program(abi)
            base = 'lib64' if abi in (targets.ARM64, targets.X64) else 'lib'
            self.assertEqual(body.count(f'"/system/{base}/libneuralnetworks.so"'), 24)
            self.assertEqual(body.count(f'"/system/{base}/libandroid.so"'), 1)
            self.assertEqual(reference.BINDINGS['ASharedMemory_create'], 'libandroid.so')
            for name in reference.BINDINGS:
                self.assertEqual(body.count(f'dladdr((const void *)&{name}, &info)'), 1)

    def test_calls_and_imports_are_both_required(self):
        names = sorted(reference.BINDINGS)
        for abi, branches in reference.BRANCHES.items():
            branch = sorted(branches)[0]
            calls = '\n'.join(f'0 0 {branch} 0 {name}' for name in names)
            imports = '\n'.join(f'{name}@LIBNEURALNETWORKS' if name.startswith('ANeuralNetworks')
                                else name for name in names)
            reference.check_symbols(abi, calls, imports)
            for name in ('ANeuralNetworksMemory_free', 'ANeuralNetworksExecution_startCompute', 'ASharedMemory_create'):
                with self.subTest(abi=abi, name=name), self.assertRaisesRegex(ValueError, name):
                    reference.check_symbols(abi, calls.replace(f'{branch} 0 {name}', f'R_GOT 0 {name}'), imports)
                with self.subTest(abi=abi, name=name), self.assertRaisesRegex(ValueError, name):
                    reference.check_symbols(abi, calls, imports.replace(name, ''))
            with self.assertRaisesRegex(ValueError, 'ANeuralNetworksExecution_compute'):
                reference.check_symbols(abi, calls, imports + '\nANeuralNetworksExecution_compute')

    def test_exact_result_shape(self):
        rows = [name + ' 1' * len(cases) for name, cases in probe.groups().items()]
        self.assertEqual(reference.validate('\n'.join(rows)), 44)
        for invalid in (rows[1:], rows + rows[:1], rows[:1] * 2 + rows[2:], rows[::-1],
                        [rows[0] + ' 1', *rows[1:]], [*rows[:-1], rows[-1][:-2]],
                        [*rows[:-1], rows[-1][:-1] + '2']):
            with self.assertRaises(ValueError):
                reference.validate('\n'.join(invalid))
        for name, label in (('ANeuralNetworksEvent_wait', 'RELU6'),
                            ('ANeuralNetworksExecution_setOutputFromMemory', 'null memory')):
            changed = rows.copy()
            i = list(probe.groups()).index(name)
            changed[i] = changed[i][:-1] + '0'
            with self.assertRaisesRegex(ValueError, label):
                reference.validate('\n'.join(changed))
