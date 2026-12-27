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
        self.assertEqual((len(self.interfaces), len(ids)), (411, 677))
        self.assertIn('android/animation/TypeEvaluator#evaluate('
                      'FLjava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;', ids)
        self.assertIn('android/widget/AutoCompleteTextView$Validator#isValid(Ljava/lang/CharSequence;)Z', ids)
        self.assertEqual([key for key in ids if key.startswith('android/location/LocationListener#')],
                         ['android/location/LocationListener#onLocationChanged(Landroid/location/Location;)V'])
        self.assertIn('android/view/Choreographer$FrameCallback#doFrame(J)V', ids)
        self.assertIn('android/media/MediaParser$InputReader#getPosition()J', ids)
        self.assertIn('android/nfc/NfcAdapter$CreateBeamUrisCallback#createBeamUris('
                      'Landroid/nfc/NfcEvent;)[Landroid/net/Uri;', ids)
        self.assertIn('android/view/View$OnClickListener#onClick(Landroid/view/View;)V', ids)
        self.assertIn('android/bluetooth/BluetoothAdapter$LeScanCallback#onLeScan('
                      'Landroid/bluetooth/BluetoothDevice;I[B)V', ids)
        self.assertFalse(any(key.startswith('android/icu/text/Replaceable#') for key in ids))
        for batch in batches:
            imports = [line for line in batch['source'].splitlines() if line.startswith('import ')]
            self.assertEqual(len(imports), len({line.split('.')[-1] for line in imports}))

    def test_shared_contracts(self):
        shared = list(generate.contracts(self.jar, shared=True))
        batches = generate.batches(shared, 'Shared')
        ids = [key for batch in batches for key in batch['ids']]
        self.assertEqual(len(ids), len(set(ids)))
        self.assertEqual(len(ids), sum(len(methods) for _, methods in shared))
        self.assertTrue(all(key.startswith(('javax/', 'org/')) for key in ids))
        self.assertEqual((len(shared), len(ids)), (29, 80))
        self.assertIn('javax/xml/xpath/XPathVariableResolver#resolveVariable('
                      'Ljavax/xml/namespace/QName;)Ljava/lang/Object;', ids)
        self.assertIn('javax/security/auth/callback/CallbackHandler#handle('
                      '[Ljavax/security/auth/callback/Callback;)V', ids)
        self.assertIn('javax/xml/transform/Source#setSystemId(Ljava/lang/String;)V', ids)
        self.assertIn('org/xml/sax/ext/LexicalHandler#comment([CII)V', ids)
        self.assertIn('org/w3c/dom/NodeList#item(I)Lorg/w3c/dom/Node;', ids)
        self.assertFalse(any(key.startswith('org/xml/sax/Attributes#') for key in ids))

    def test_shared_result_identity(self):
        self.check_identity("item", """import org.w3c.dom.Node;
import org.w3c.dom.DOMError;
import org.w3c.dom.NodeList;
public class Click implements NodeList {
    public %s item(int index) { return null; }
    public int getLength() { return 0; }
    public static void main(String[] args) {
        NodeList list = new Click();
        System.out.println(list.item(0) == null);
    }
}
""", 'Node', 'DOMError')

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

    def check_identity(self, method, template, correct='View', wrong='MotionEvent'):
        root = generate.HEADER.parents[4]
        with tempfile.TemporaryDirectory() as directory:
            source = Path(directory) / 'Click.java'
            for parameter in (correct, wrong):
                with self.subTest(parameter=parameter):
                    source.write_text(template % parameter)
                    for command in (['javac', '-source', '8', '-target', '8', '-bootclasspath',
                                     self.jar, '-Xlint:none', '-d', directory, source],
                                    [root / 'build/ziran-compile', 'source', source,
                                     '-o', source.with_suffix('.zx')]):
                        result = subprocess.run(command, capture_output=True, text=True,
                                                env={**os.environ, 'ZIRAN_ROOT': str(root),
                                                     'ZIRAN_JAVA_ENUM_SDK': 'android-37.0'})
                        if parameter == correct:
                            self.assertEqual(result.returncode, 0, result.stderr)
                        else:
                            self.assertNotEqual(result.returncode, 0)
                            self.assertIn(method, result.stderr)


if __name__ == '__main__':
    unittest.main()
