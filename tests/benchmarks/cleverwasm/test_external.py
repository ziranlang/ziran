"""External-call profile resolution on captured guest graphs.

ABI wrappers share names with the adapter originals, so resolution must go
through the export's writes and direct call edges. Pure unit tests on
synthetic graphs shaped like the real captures; no compiler, SDK build,
network or benchmark corpus is needed. Set CLEVERWASM_RETAINED to a captured
zx case directory to also verify the resolution against retained data.
"""
import csv
import json
import os
from pathlib import Path
import re
import unittest

from run import external_bodies

SOURCE = 'u32 bench_call(u32 argument) { return w2c_guest_call_id_0(argument); }\n'


def body(index, name, signature, calls=()):
    instructions = [{'offset': 16 * index + n, 'opcode': 37, 'op': 'call', 'type': 'i32',
                     'operands': [target, 0], 'result': 0}
                    for n, target in enumerate(calls)]
    return {'module': 0, 'name': name, 'signature': signature, 'captures': 0,
            'blocks': [{'parameters': [], 'instructions': instructions}]}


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
            body(7, 'bench_call', 6, calls=[8]),           # same-name wrapper
            body(8, 'w2c_guest_call_id_0', 6),             # implementation
        ]
        self.export_body = 2

    def test_host_to_wasm_inlined_implementation(self):
        result = external_bodies(graph(self.functions, self.export_body), SOURCE,
                                 {2: 8, 7: 8}, 8)
        self.assertEqual(result['external_export_body'], 2)
        self.assertEqual(result['external_wrapper_body'], 7)
        self.assertEqual(result['original_guest_body'], 8)
        self.assertEqual(result['original_guest_source_body'], 4)
        self.assertEqual(result['external_export_entries'], 8)
        self.assertEqual(result['external_wrapper_entries'], 8)
        self.assertEqual(result['original_guest_entries'], 0)
        self.assertTrue(result['guest_implementation_inlined'])

    def test_wasm_to_host_entered_implementation(self):
        result = external_bodies(graph(self.functions, self.export_body), SOURCE,
                                 {2: 8, 7: 8, 8: 8}, 8)
        self.assertFalse(result['guest_implementation_inlined'])
        self.assertEqual(result['original_guest_entries'], 8)

    def test_ambiguous_same_name_callee(self):
        self.functions.append(body(9, 'bench_call', 6, calls=[8]))
        self.functions[2] = body(2, 'bench_call', 3, calls=[7, 9])
        with self.assertRaisesRegex(ValueError, 'one same-name implementation'):
            external_bodies(graph(self.functions, self.export_body), SOURCE,
                            {2: 8, 7: 8}, 8)

    def test_wrapper_without_guest_edge(self):
        self.functions[7] = body(7, 'bench_call', 6)
        with self.assertRaisesRegex(ValueError, 'does not call one original guest'):
            external_bodies(graph(self.functions, self.export_body), SOURCE,
                            {2: 8, 7: 8, 8: 8}, 8)

    def test_ambiguous_original_guest(self):
        self.functions.append(body(9, 'w2c_guest_call_id_0', 3))
        with self.assertRaisesRegex(ValueError, 'missing or ambiguous'):
            external_bodies(graph(self.functions, self.export_body), SOURCE,
                            {2: 8, 7: 8, 8: 8}, 8)

    def test_signature_pairs_required(self):
        self.functions[8] = body(8, 'w2c_guest_call_id_0', 4)
        with self.assertRaisesRegex(ValueError, 'signatures do not pair'):
            external_bodies(graph(self.functions, self.export_body), SOURCE,
                            {2: 8, 7: 8, 8: 8}, 8)

    def test_wrong_entry_count(self):
        with self.assertRaisesRegex(ValueError, 'not compiled and entered'):
            external_bodies(graph(self.functions, self.export_body), SOURCE,
                            {2: 7, 7: 8}, 8)

    def test_partial_implementation_entries(self):
        with self.assertRaisesRegex(ValueError, 'not compiled and entered'):
            external_bodies(graph(self.functions, self.export_body), SOURCE,
                            {2: 8, 7: 8, 8: 3}, 8)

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
        self.assertEqual(result['guest_implementation_inlined'],
                         result['original_guest_entries'] == 0)
        self.assertEqual(result['external_export_entries'], 8)
        self.assertEqual(result['external_wrapper_entries'], 8)


if __name__ == '__main__':
    unittest.main()
