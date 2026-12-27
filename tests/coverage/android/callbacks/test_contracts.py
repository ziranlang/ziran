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
        cls.types = generate.read_types(cls.jar)
        cls.interfaces, cls.shared, cls.java = generate.interface_sets(cls.types)

    def test_complete_distinct_methods(self):
        batches = generate.batches(self.interfaces)
        ids = [key for batch in batches for key in batch['ids']]
        self.assertEqual(len(ids), len(set(ids)))
        self.assertEqual(len(ids), sum(desc is not None for _, methods in self.interfaces
                                       for _, desc, _, _ in methods))
        self.assertEqual((len(self.interfaces), len(ids)), (480, 837))
        self.assertIn('android/sax/StartElementListener#start(Lorg/xml/sax/Attributes;)V', ids)
        self.assertIn('android/opengl/GLSurfaceView$Renderer#onDrawFrame(Ljavax/microedition/khronos/opengles/GL10;)V', ids)
        self.assertIn('android/text/TextWatcher#beforeTextChanged(Ljava/lang/CharSequence;III)V', ids)
        self.assertIn('android/hardware/SensorEventListener2#onFlushCompleted(Landroid/hardware/Sensor;)V', ids)
        self.assertFalse(any(key.startswith('android/hardware/SensorEventListener2#onSensorChanged')
                             for key in ids))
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
        shared = self.shared
        batches = generate.batches(shared, 'Shared')
        ids = [key for batch in batches for key in batch['ids']]
        self.assertEqual(len(ids), len(set(ids)))
        self.assertEqual(len(ids), sum(desc is not None for _, methods in shared
                                       for _, desc, _, _ in methods))
        self.assertTrue(all(key.startswith(('javax/', 'org/')) for key in ids))
        self.assertEqual((len(shared), len(ids)), (49, 168))
        self.assertIn('org/xml/sax/ext/Locator2#getEncoding()Ljava/lang/String;', ids)
        self.assertFalse(any(key.startswith('org/xml/sax/ext/Locator2#getLineNumber') for key in ids))
        self.assertIn('javax/xml/xpath/XPathVariableResolver#resolveVariable('
                      'Ljavax/xml/namespace/QName;)Ljava/lang/Object;', ids)
        self.assertIn('javax/security/auth/callback/CallbackHandler#handle('
                      '[Ljavax/security/auth/callback/Callback;)V', ids)
        self.assertIn('javax/xml/transform/Source#setSystemId(Ljava/lang/String;)V', ids)
        self.assertIn('org/xml/sax/ext/LexicalHandler#comment([CII)V', ids)
        self.assertIn('org/w3c/dom/NodeList#item(I)Lorg/w3c/dom/Node;', ids)
        self.assertFalse(any(key.startswith('org/xml/sax/Attributes#') for key in ids))

    def test_inherited_dispatch_requires_the_parent_members(self):
        owner = 'android/hardware/SensorEventListener2'
        methods = dict(self.interfaces)[owner]
        self.assertEqual({name for name, desc, _, _ in methods if desc is None},
                         {'onSensorChanged', 'onAccuracyChanged'})
        batch, = generate.batches([(owner, methods)])
        self.assertEqual(len(batch['ids']), 1)
        for method in ('onSensorChanged', 'onAccuracyChanged', 'onFlushCompleted'):
            self.assertIn('listener1.' + method + '(', batch['source'])
        self.assertEqual(batch['source'].count('&& inherited1'), 3)

    def test_framework_and_shared_listener_types_stay_distinct(self):
        shared = self.shared
        contracts = self.interfaces + shared
        opaque = {t[1:-1] for _, methods in contracts for t in generate.references(methods)}
        self.assertTrue(opaque.isdisjoint(owner for owner, _ in contracts))
        self.assertIn('org/xml/sax/Attributes', opaque)
        self.assertIn('javax/microedition/khronos/egl/EGL10', dict(shared))

    def test_java_dispatch_counts_only_declared_methods(self):
        batches = generate.batches(self.java, 'Java', types=self.types)
        keys = [key for batch in batches for key in batch['ids']]
        self.assertEqual((len(self.java), len(keys), len(set(keys))), (119, 265, 265))
        self.assertIn('java/io/Closeable#close()V', keys)
        self.assertIn('java/sql/ResultSetMetaData#getColumnCount()I', keys)
        self.assertNotIn('java/sql/ResultSetMetaData#isWrapperFor(Ljava/lang/Class;)Z', keys)
        self.assertTrue(any('.isWrapperFor(' in batch['source'] for batch in batches))
        contracts = self.interfaces + self.shared + self.java
        listeners = {owner for owner, _ in contracts}
        opaque = {t[1:-1] for _, methods in contracts for t in generate.references(methods)}
        self.assertTrue(listeners.isdisjoint(opaque))
        self.assertTrue(listeners.isdisjoint(generate.EXTRA))
        self.assertFalse(any(key.startswith('java/util/function/') for key in keys))
        for batch in batches:
            self.assertEqual(batch['source'].count('System.out.println('), len(batch['ids']))

    def test_live_arguments_share_the_declared_callback_id(self):
        owner = 'android/view/ScrollCaptureCallback'
        batch, = generate.batches([(owner, dict(self.interfaces)[owner])])
        self.assertEqual(len(batch['ids']), 4)
        self.assertTrue(all(key.startswith(owner + '#') for key in batch['ids']))
        source = batch['source']
        self.assertIn('listener1.onScrollCaptureEnd(null);', source)
        self.assertIn('listener1.onScrollCaptureEnd(instance);', source)
        self.assertIn('a0.run();', source)
        self.assertIn('a1.accept(null);', source)
        self.assertEqual(source.count('instance.runs == 0'), 4)
        self.assertEqual(source.count('instance.runs == 1'), 4)
        self.assertEqual(source.count('System.out.println('), 4)

    def test_java_library_onChecksumsReady(self):
        self.check_identity("onChecksumsReady", """import java.util.List;
import java.util.Map;
import android.content.pm.PackageManager.OnChecksumsReadyListener;
public class Click implements OnChecksumsReadyListener {
    public void onChecksumsReady(%s checksums) { System.out.println(checksums == null); }
    public static void main(String[] args) {
        OnChecksumsReadyListener listener = new Click();
        listener.onChecksumsReady(null);
    }
}
""", 'List', 'Map')

    def test_java_library_getOutputProperties(self):
        self.check_identity("getOutputProperties", """import java.util.Properties;
import java.util.List;
import javax.xml.transform.Templates;
import javax.xml.transform.Transformer;
public class Click implements Templates {
    public %s getOutputProperties() { return null; }
    public Transformer newTransformer() { return null; }
    public static void main(String[] args) {
        Templates templates = new Click();
        System.out.println(templates.getOutputProperties() == null);
    }
}
""", 'Properties', 'List')

    def test_inherited_parameter_identity(self):
        self.check_identity("onSensorChanged", """import android.hardware.Sensor;
import android.hardware.SensorEvent;
import android.hardware.SensorEventListener2;
public class Click implements SensorEventListener2 {
    public void onFlushCompleted(Sensor sensor) {}
    public void onAccuracyChanged(Sensor sensor, int accuracy) {}
    public void onSensorChanged(%s event) { System.out.println(event == null); }
    public static void main(String[] args) {
        SensorEventListener2 listener = new Click();
        listener.onSensorChanged(null);
    }
}
""", 'SensorEvent', 'Sensor')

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
