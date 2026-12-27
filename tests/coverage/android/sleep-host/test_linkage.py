"""Check actual class file references and declaration lookup across SDK versions."""
import unittest
from zipfile import ZipFile

import linkage


class LinkageTest(unittest.TestCase):
    def test_bad_magic(self):
        with self.assertRaises(linkage.sdk.ParseError):
            list(linkage.references(b'junk'))

    def test_framework_overloads_and_inheritance(self):
        for version in ('android-36', linkage.sdk.load_pin()['platform']):
            with self.subTest(version=version), ZipFile(linkage.sdk.resolve_jar({'platform': version})) as jar:
                lookup = linkage.declarations(jar)
                gatt = 'android/bluetooth/BluetoothGatt'
                desc = 'Landroid/bluetooth/BluetoothGattDescriptor;'
                for signature in ('(' + desc + ')Z', '(' + desc + '[B)I'):
                    self.assertEqual(lookup(gatt, 'writeDescriptor', signature, False),
                                     {gatt + '#writeDescriptor' + signature})
                self.assertFalse(lookup(gatt, 'writeDescriptor', '(' + desc + '[B)Z', False))
                self.assertEqual(lookup('android/app/DatePickerDialog', 'show', '()V', False),
                                 {'android/app/Dialog#show()V'})
                self.assertFalse(lookup('android/app/DatePickerDialog', '<init>', '()V', False))
                self.assertEqual(lookup(desc[1:-1], 'ENABLE_NOTIFICATION_VALUE', '[B', True),
                                 {desc[1:-1] + '#ENABLE_NOTIFICATION_VALUE:[B'})
                self.assertIn(('java/lang/RuntimeException', '<init>', '(Ljava/lang/String;)V', False),
                              set(linkage.references(jar.read(gatt + '.class'))))


if __name__ == '__main__':
    unittest.main()
