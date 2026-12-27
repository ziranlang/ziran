"""External-call profile resolution on captured guest graphs.

ABI wrappers share names with the adapter originals, so resolution must go
through the export's writes and direct call edges, and an implementation
without its own frames counts as inlined only when the wrapper's executed
path to it is proven. Pure unit tests on synthetic graphs shaped like the
real captures; no compiler, SDK build, network or benchmark corpus is
needed. Set CLEVERWASM_RETAINED to a captured zx case directory to also
verify the resolution against retained data.
"""
import csv
import json
import os
from pathlib import Path
import unittest

from run import external_bodies

SOURCE = 'u32 bench_call(u32 argument) { return w2c_guest_call_id_0(argument); }\n'


def instruction(op, opcode, operands=(), result=None, edges=None):
    data = {'offset': 0, 'opcode': opcode, 'op': op, 'type': 'void',
            'operands': list(operands)}
    if result is not None:
        data['result'] = result
    if edges is not None:
        data['edges'] = [{'target': edge, 'arguments': []} for edge in edges]
    return data


def call(target, result):
    return instruction('call', 37, [target, 0], result)


def jump(target):
    return instruction('jump', 80, [0, 0], edges=[target])


def branch(target):
    return instruction('branch', 79, [0, 0], edges=[target])


def ret(value):
    return instruction('return', 82, [value])


def body(index, name, signature, calls=(), blocks=None):
    if blocks is None:
        blocks = [{'parameters': [], 'instructions': [call(target, 0) for target in calls]}]
    return {'module': 0, 'name': name, 'signature': signature, 'captures': 0,
            'blocks': blocks}


def proof_wrapper(index, name, signature, target, guard=None):
    # The captured shape: an entry block jumping into the block that calls the
    # callee and returns its result; a guard turns the call conditional.
    entry = [guard(1)] if guard else [jump(1)]
    blocks = [{'parameters': [], 'instructions': entry},
              {'parameters': [], 'instructions': [call(target, 99), ret(99)]}]
    return body(index, name, signature, blocks=blocks)


def graph(functions, export_body):
    return {'functions': functions,
            'modules': [{'exports': [{'name': 'bench_call', 'writes': [
                {'function': 0, 'block': 2, 'instruction': 11, 'value': 11,
                 'body': export_body}]}]}]}


class ResolutionTest(unittest.TestCase):
    def setUp(self):
        # The captured shape: guest originals with their ABI wrappers.
        self.functions = [
            body(0, '__c_value_bind', 1),
            body(1, 'main', 2, calls=[3]),
            body(2, 'bench_call', 3, calls=[7]),           # export body
            body(3, 'bench_initialize', 2),
            body(4, 'w2c_guest_call_id_0', 3, calls=[8]),  # original guest
            body(5, '__c_run_exit_handlers', 2),
            body(6, 'main', 5, calls=[4]),
            proof_wrapper(7, 'bench_call', 6, target=8),   # same-name wrapper
            body(8, 'w2c_guest_call_id_0', 6),             # implementation
        ]
        self.export_body = 2

    def resolve(self, entered):
        return external_bodies(graph(self.functions, self.export_body), SOURCE, entered, 8)

    def test_host_to_wasm_proven_inlining(self):
        result = self.resolve({2: 8, 7: 8})
        self.assertEqual(result['external_export_body'], 2)
        self.assertEqual(result['external_wrapper_body'], 7)
        self.assertEqual(result['original_guest_body'], 8)
        self.assertEqual(result['original_guest_source_body'], 4)
        self.assertEqual(result['external_export_entries'], 8)
        self.assertEqual(result['external_wrapper_entries'], 8)
        self.assertEqual(result['original_guest_entries'], 0)
        self.assertTrue(result['guest_implementation_inlined'])
        self.assertEqual(result['guest_implementation_proof'],
                         'unique unconditional wrapper call returning the callee result')

    def test_wasm_to_host_entered_implementation(self):
        result = self.resolve({2: 8, 7: 8, 8: 8})
        self.assertFalse(result['guest_implementation_inlined'])
        self.assertEqual(result['guest_implementation_proof'],
                         'entered as its own compiled frame')
        self.assertEqual(result['original_guest_entries'], 8)

    def test_conditional_dead_call_is_unproven(self):
        self.functions[7] = proof_wrapper(7, 'bench_call', 6, target=8, guard=branch)
        result = self.resolve({2: 8, 7: 8})
        self.assertIsNone(result['guest_implementation_inlined'])
        self.assertIn('unproven', result['guest_implementation_proof'])

    def test_unreachable_guest_call_is_unproven(self):
        for target in (0, 2, -1):
            with self.subTest(target=target):
                self.functions[7]['blocks'][0]['instructions'] = [jump(target)]
                result = self.resolve({2: 8, 7: 8})
                self.assertIsNone(result['guest_implementation_inlined'])

    def test_call_after_a_terminator_is_unproven(self):
        self.functions[7]['blocks'][1]['instructions'].insert(0, jump(0))
        result = self.resolve({2: 8, 7: 8})
        self.assertIsNone(result['guest_implementation_inlined'])

    def test_extra_call_is_unproven(self):
        self.functions[7] = body(7, 'bench_call', 6, calls=[8, 8])
        result = self.resolve({2: 8, 7: 8})
        self.assertIsNone(result['guest_implementation_inlined'])

    def test_return_of_other_value_is_unproven(self):
        self.functions[7] = proof_wrapper(7, 'bench_call', 6, target=8)
        self.functions[7]['blocks'][1]['instructions'][1] = ret(98)
        result = self.resolve({2: 8, 7: 8})
        self.assertIsNone(result['guest_implementation_inlined'])

    def test_ambiguous_same_name_callee(self):
        self.functions.append(body(9, 'bench_call', 6, calls=[8]))
        self.functions[2] = body(2, 'bench_call', 3, calls=[7, 9])
        with self.assertRaisesRegex(ValueError, 'one same-name implementation'):
            self.resolve({2: 8, 7: 8})

    def test_wrapper_without_guest_edge(self):
        self.functions[7] = body(7, 'bench_call', 6)
        with self.assertRaisesRegex(ValueError, 'does not call one original guest'):
            self.resolve({2: 8, 7: 8, 8: 8})

    def test_ambiguous_original_guest(self):
        self.functions.append(body(9, 'w2c_guest_call_id_0', 3))
        with self.assertRaisesRegex(ValueError, 'missing or ambiguous'):
            self.resolve({2: 8, 7: 8, 8: 8})

    def test_signature_pairs_required(self):
        self.functions[8] = body(8, 'w2c_guest_call_id_0', 4)
        with self.assertRaisesRegex(ValueError, 'signatures do not pair'):
            self.resolve({2: 8, 7: 8, 8: 8})

    def test_wrong_entry_count(self):
        with self.assertRaisesRegex(ValueError, 'not compiled and entered'):
            self.resolve({2: 7, 7: 8})

    def test_partial_implementation_entries(self):
        with self.assertRaisesRegex(ValueError, 'not compiled and entered'):
            self.resolve({2: 8, 7: 8, 8: 3})

    def test_split_export_writes(self):
        broken = graph(self.functions, self.export_body)
        broken['modules'][0]['exports'][0]['writes'].append(
            {'function': 1, 'block': 0, 'instruction': 0, 'value': 0, 'body': 7})
        with self.assertRaisesRegex(ValueError, 'resolve to one guest wrapper'):
            external_bodies(broken, SOURCE, {2: 8, 7: 8}, 8)

    def test_missing_original_guest_entry(self):
        with self.assertRaisesRegex(ValueError, 'Missing original external guest entry'):
            external_bodies(graph(self.functions, self.export_body),
                            'u32 bench_call(u32 argument) { return other(argument); }\n',
                            {2: 8, 7: 8}, 8)


class TypedChainTest(unittest.TestCase):
    def setUp(self):
        def forward(index, signature, kind, ops):
            return body(index, 'bench_call', signature, blocks=[{
                'parameters': [{'id': 0, 'type': kind}], 'instructions': ops}])
        self.export = [instruction('convert', 9, [6, 0], 1),
                       instruction('call', 37, [1, 1], 2),
                       instruction('convert', 9, [4, 2], 3), ret(3)]
        self.wrapper = [call(2, 1), ret(1)]
        self.data = graph([forward(0, 0, 'f64', self.export),
                           forward(1, 1, 'i32', self.wrapper),
                           body(2, 'w2c_guest_call_id_0', 1)], 0)
        self.data['signatures'] = [{'parameters': [kind], 'result': kind, 'convention': 0}
                                   for kind in ['f64', 'i32']]

    def test_inlined_chain(self):
        result = external_bodies(self.data, SOURCE, {0: 8}, 8)
        self.assertTrue(result['external_wrapper_inlined'])
        self.assertEqual(result['external_wrapper_entries'], 0)
        self.assertTrue(result['guest_implementation_inlined'])
        self.assertEqual(result['original_guest_source_body'], 2)

    def test_entered_chain(self):
        result = external_bodies(self.data, SOURCE, {0: 8, 1: 8, 2: 8}, 8)
        self.assertFalse(result['external_wrapper_inlined'])
        self.assertFalse(result['guest_implementation_inlined'])

    def test_reject_unverified_forwarding(self):
        for op in [*self.export, *self.wrapper]:
            with self.subTest(op=op):
                op['operands'][-1] += 1
                with self.assertRaises(ValueError):
                    external_bodies(self.data, SOURCE, {0: 8}, 8)
                op['operands'][-1] -= 1

    def test_reject_wrong_typed_signature(self):
        self.data['functions'][2]['signature'] = 0
        with self.assertRaises(ValueError):
            external_bodies(self.data, SOURCE, {0: 8}, 8)

    def test_reject_partial_counts(self):
        for profile in [{0: 7}, {0: 8, 1: 4}, {0: 8, 2: 5}]:
            with self.assertRaises(ValueError):
                external_bodies(self.data, SOURCE, profile, 8)


class RetainedDataTest(unittest.TestCase):
    def test_retained_external_capture(self):
        folder = os.environ.get('CLEVERWASM_RETAINED')
        if not folder:
            self.skipTest('set CLEVERWASM_RETAINED to a captured zx case directory')
        graph_data = json.loads((Path(folder) / 'graph.json').read_text())['graph']
        source = (Path(folder) / 'bench.c').read_text()
        with (Path(folder) / 'entries.tsv').open() as stream:
            rows = list(csv.DictReader(stream, delimiter='\t'))
        entered = {int(row['function_id']): int(row['compiled'])
                   for row in rows if row['function_id'] != 'loaded'}
        result = external_bodies(graph_data, source, entered, 8)
        self.assertEqual(result['external_export_entries'], 8)
        self.assertEqual(result['external_wrapper_entries'],
                         0 if result['external_wrapper_inlined'] else 8)
        if result['original_guest_entries'] == 0:
            self.assertIs(result['guest_implementation_inlined'], True)
        else:
            self.assertFalse(result['guest_implementation_inlined'])


if __name__ == '__main__':
    unittest.main()
