"""Verify engine coverage boundaries and negative evidence checks."""

from collections import Counter
import unittest

import ndk_engine as probe
import ndk_engine_reference as reference
from ndk_engine_cases import IDENTIFIERS, ENGINE


class EngineDiscovery(unittest.TestCase):
    def test_interface_ids_and_queries_only(self):
        names = set(probe.groups())
        self.assertEqual(names - IDENTIFIERS.keys(), {
            f'{prefix}Query{kind}SupportedEngineInterfaces' for prefix in ('sl', 'xa') for kind in ('Num', '')})
        self.assertEqual(Counter(probe.LIBRARIES.values()), {'libOpenSLES.so': 55, 'libOpenMAXAL.so': 43})
        self.assertEqual(len(IDENTIFIERS), 94)
        self.assertEqual(len(ENGINE), 6)
        self.assertEqual(len(set(IDENTIFIERS.values())), 92)
        self.assertEqual(sum(map(len, probe.groups().values())), 118)
        program = reference.device_program()
        for name in names:
            library = 'libOpenSLES.so' if name.startswith(('SL_', 'slQuery')) else 'libOpenMAXAL.so'
            self.assertIn(f'&{name}, "/system/lib/{library}"', program)
            if name in IDENTIFIERS:
                self.assertEqual(len(bytes.fromhex(IDENTIFIERS[name])), 16)
                self.assertIn(f'in_library({name}, "/system/lib/libwilhelm.so")', program)

    def test_address_relocations_are_not_calls(self):
        imports = '\n'.join(probe.groups())
        relocations = '\n'.join('0 0 ' + ('R_ARM_GOT_PREL' if name in IDENTIFIERS else 'R_ARM_CALL') + ' 0 ' + name
                                for name in probe.groups())
        reference.check_symbols(relocations, imports)
        for bad in [imports.replace('SL_IID_ENGINE\n', ''), imports + '\nxaCreateEngine']:
            with self.assertRaises(ValueError):
                reference.check_symbols(relocations, bad)
        for bad in [relocations.replace('R_ARM_CALL', 'R_ARM_GOT_PREL'),
                    relocations.replace('R_ARM_GOT_PREL 0 XA_IID_PLAY\n', '')]:
            with self.assertRaises(ValueError):
                reference.check_symbols(bad, imports)

    def test_reject_missing_uuid_or_failed_query(self):
        rows = [name + ' 1' * len(cases) for name, cases in probe.groups().items()]
        for invalid in [rows[1:], rows + [rows[0]], rows[:-1] + [rows[-1][:-1] + '0'], rows[:-1]]:
            with self.assertRaises(ValueError):
                reference.validate('\n'.join(invalid))


if __name__ == '__main__':
    unittest.main()
