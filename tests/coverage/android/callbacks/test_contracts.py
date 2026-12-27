"""Regression checks for Android listener signatures and batch selection."""
import os
from pathlib import Path
import subprocess
import tempfile
import unittest

import generate


class ContractsTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        pin = generate.run.load_pin()
        cls.jar = generate.run.resolve_jar(pin)
        generate.run.verify(cls.jar, pin)
        cls.interfaces = list(generate.contracts(cls.jar))

    def test_complete_distinct_methods(self):
        batches = generate.batches(self.interfaces)
        ids = [key for batch in batches for key in batch['ids']]
        self.assertEqual(len(ids), len(set(ids)))
        self.assertEqual(len(ids), sum(len(methods) for _, methods in self.interfaces))
        self.assertIn('android/view/View$OnClickListener#onClick(Landroid/view/View;)V', ids)
        self.assertIn('android/bluetooth/BluetoothAdapter$LeScanCallback#onLeScan('
                      'Landroid/bluetooth/BluetoothDevice;I[B)V', ids)
        self.assertFalse(any(key.startswith('android/icu/text/Replaceable#') for key in ids))
        for batch in batches:
            imports = [line for line in batch['source'].splitlines() if line.startswith('import ')]
            self.assertEqual(len(imports), len({line.split('.')[-1] for line in imports}))

    def test_framework_result_identity(self):
        self.check_identity("makeView", """import android.view.View;
import android.view.MotionEvent;
import android.widget.ViewSwitcher.ViewFactory;
public class Click implements ViewFactory {
    public %s makeView() { return null; }
    public static void main(String[] args) {
        ViewFactory factory = new Click();
        System.out.println(factory.makeView() == null);
    }
}
""")

    def test_framework_parameter_identity(self):
        self.check_identity("onClick", '''import android.view.View;
import android.view.MotionEvent;
import android.view.View.OnClickListener;
public class Click implements OnClickListener {
    public void onClick(%s value) { System.out.println(value == null); }
    public static void main(String[] args) {
        OnClickListener listener = new Click();
        listener.onClick(null);
    }
}
''')

    def check_identity(self, method, template):
        root = generate.HEADER.parents[4]
        with tempfile.TemporaryDirectory() as directory:
            source = Path(directory) / 'Click.java'
            for parameter in ('View', 'MotionEvent'):
                with self.subTest(parameter=parameter):
                    source.write_text(template % parameter)
                    for command in (['javac', '-source', '8', '-target', '8', '-bootclasspath',
                                     self.jar, '-Xlint:none', '-d', directory, source],
                                    [root / 'build/ziran-compile', 'source', source,
                                     '-o', source.with_suffix('.zx')]):
                        result = subprocess.run(command, capture_output=True, text=True,
                                                env={**os.environ, 'ZIRAN_ROOT': str(root)})
                        if parameter == 'View':
                            self.assertEqual(result.returncode, 0, result.stderr)
                        else:
                            self.assertNotEqual(result.returncode, 0)
                            self.assertIn(method, result.stderr)


if __name__ == '__main__':
    unittest.main()
