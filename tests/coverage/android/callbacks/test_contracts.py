"""Regression checks for Android listener signatures and batch selection."""
from hashlib import sha256
import os
import re
from pathlib import Path
import runpy
import struct
import subprocess
import sys
import tempfile
import unittest

import generate
import dispatch_reference

sys.path.insert(0, str(generate.HERE.parents[3] / 'website/scripts'))
import site_android


class ContractsTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        pin = generate.run.load_pin()
        cls.jar = generate.run.resolve_jar(pin)
        generate.run.verify(cls.jar, pin)
        cls.types = generate.read_types(cls.jar)
        cls.interfaces, cls.shared, cls.java = generate.interface_sets(cls.types)
        data = (generate.JVM / 'tables.bin').read_bytes()
        count, = struct.unpack_from('<I', data, 72)
        offsets = struct.unpack_from(f'<{count}I', data, 76) + (len(data),)
        cls.records = {}
        for start, end in zip(offsets, offsets[1:]):
            key, *values = data[start:end - 1].decode('ascii').split('\0')
            if key[:2] in ('!C', '!R', '!M', '!L'):
                cls.records[key] = tuple(values)

    def test_stored_callback_records(self):
        records = runpy.run_path(str(generate.JVM / 'generate.py'))['callback_records']
        self.assertEqual(self.records, records(generate, self.types))

    def test_reference_dispatch_covers_distinct_additional_methods(self):
        current = {owner for group in (self.interfaces, self.shared, self.java) for owner, _ in group}
        groups = list(generate.additional_sets(self.types))
        self.assertEqual([(prefix, len(group)) for prefix, group in groups],
                         [('Android', 9), ('Shared', 8), ('Java', 63), ('Iterable', 1)])
        ids = []
        for prefix, group in groups:
            self.assertTrue(current.isdisjoint(dict(group)))
            probes = generate.batches(group, prefix + 'Dispatch', types=self.types, qualified=True)
            ids.extend(key for probe in probes for key in probe['ids'])
        self.assertEqual(len(ids), 1331)
        self.assertEqual(len(set(ids)), len(ids))
        self.assertIn('java/sql/ResultSet#getString(I)Ljava/lang/String;', ids)
        self.assertIn('java/sql/ResultSet#getString(Ljava/lang/String;)Ljava/lang/String;', ids)
        self.assertFalse(any(key.startswith('android/content/EntityIterator#') for key in ids))

    def test_single_argument_overloads_preserve_types_and_inherited_obligations(self):
        groups = self.interfaces + self.shared + self.java
        typed = [(owner, methods) for owner, methods in groups if generate.typed_overloads(methods)]
        self.assertEqual(len(typed), 9)
        self.assertEqual(sum(desc is not None for _, ms in typed for _, desc, _, _ in ms), 78)
        menu = dict(typed)['android/view/MenuItem']
        self.assertEqual(generate.typed_overloads(menu), {'setTitle', 'setIcon', 'setActionView'})
        owner = 'android/media/AudioTrack$OnRoutingChangedListener'
        probe = generate.probe([(owner, dict(typed)[owner])], 0, '')
        self.assertEqual(probe['ids'], [owner + '#onRoutingChanged(Landroid/media/AudioTrack;)V'])
        self.assertIn('AudioRouting argument1_0 = null;', probe['source'])
        self.assertIn('AudioTrack argument2_0 = null;', probe['source'])
        owner = 'java/util/Spliterator$OfPrimitive'
        probe = generate.probe([(owner, dict(typed)[owner])], 0, 'Java')
        self.assertIn('instance.runs == 1', probe['source'])
        self.assertIn('Object argument', probe['source'])
        self.assertNotIn(owner + '#tryAdvance(Ljava/util/function/Consumer;)Z', probe['ids'])

    def test_unsupported_overloads_keep_the_whole_contract_out(self):
        for args in ((['I'], ['I']), (['I'], ['L'], []), (['I', 'L'], ['L', 'I']), (['[I'], ['[L'])):
            methods = [('apply', None, a, 'V') for a in args]
            self.assertIsNone(generate.typed_overloads(methods))

    def test_entity_iterator_specializes_the_inherited_return_type(self):
        owner = 'android/content/EntityIterator'
        batch, = generate.batches([(owner, dict(self.interfaces)[owner])])
        ids = batch['ids']
        self.assertEqual(ids, [owner + '#close()V', owner + '#reset()V'])
        self.assertIn('public Entity next()', batch['source'])
        self.assertIn('listener1.next() == null', batch['source'])
        self.assertIn('listener1.hasNext()', batch['source'])
        self.assertFalse(any(key.startswith('android/content/EntityIterator#next(') for key in ids))

    def test_inspector_mapper_checks_null_and_live_int_functions(self):
        owner = 'android/view/inspector/PropertyMapper'
        batch, = generate.batches([(owner, dict(self.interfaces)[owner])])
        self.assertEqual(len(batch['ids']), 14)
        source = batch['source']
        for method in ('mapIntEnum', 'mapIntFlag'):
            for argument in ('null', 'instance'):
                self.assertIn(f'listener1.{method}("arg1", 2, {argument})', source)
        self.assertEqual(source.count('"mapped".equals(a2.apply(-17))'), 2)
        self.assertEqual(source.count('instance.runs == 1'), 2)
        self.assertIn('value == -17 ? 1 : -1', source)

    def test_reference_actions_preserve_overload_and_array_results(self):
        java = dict(dict(generate.additional_sets(self.types))['Java'])
        owner = 'java/util/concurrent/ExecutorService'
        source = generate.probe([(owner, java[owner])], 0, 'Java', qualified=True)['source']
        for action in ('java.lang.Runnable', 'java.util.concurrent.Callable'):
            local = re.search(re.escape(action) + r' (argument[0-9]+_0) = null;', source).group(1)
            self.assertIn(f'{local} = instance;', source)
            self.assertEqual(source.count(f'.submit({local})'), 2)
        owner = 'java/util/stream/Stream'
        source = generate.probe([(owner, java[owner])], 0, 'Java', qualified=True)['source']
        for prefix, argument in [('returned', 'null'), ('live', 'instance')]:
            local = re.search(r'Object\[\] (' + prefix + r'[0-9]+) = listener1\.toArray\(' + argument + r'\);', source).group(1)
            self.assertIn(local + '.length == 2', source)
            self.assertIn(local + '[1]', source)

    def test_enum_arguments_and_results_use_sdk_singletons(self):
        groups = [self.interfaces, self.shared, self.java]
        groups.extend(group for _, group in generate.additional_sets(self.types))
        contracts = {name: methods for group in groups for name, methods in group}
        for owner, member in [('android/text/style/AlignmentSpan', 'Alignment.ALIGN_CENTER'),
                              ('java/sql/DatabaseMetaData', 'RowIdLifetime.ROWID_VALID_TRANSACTION'),
                              ('java/nio/file/FileVisitor', 'FileVisitResult.SKIP_SUBTREE'),
                              ('java/util/concurrent/locks/Lock', 'TimeUnit.MICROSECONDS'),
                              ('java/nio/file/SecureDirectoryStream', 'LinkOption.NOFOLLOW_LINKS')]:
            with self.subTest(owner=owner):
                for qualified in (False, True):
                    probe = generate.probe([(owner, contracts[owner])], 0, 'Enums', qualified=qualified)
                    # Each value must appear on both sides of the interface call.
                    receiver, main = probe['source'].split('public static void main')
                    self.assertIn(member, receiver)
                    self.assertIn(member, main)
                    self.assertTrue(all(key.startswith(owner + '#') for key in probe['ids']))

    def test_disassembly_ignores_uninvoked_helper_methods(self):
        with tempfile.TemporaryDirectory(prefix='sdk-check-main-') as scratch:
            root = Path(scratch)
            source = root / 'Probe.java'
            source.write_text("""public class Probe {
                public static void main(String[] args) { java.util.List<?> list = null; list.size(); }
                public static void unused(java.util.List<?> list) { list.clear(); }
            }""")
            subprocess.run(['javac', '-d', root, source], check=True)
            batch = {'name': 'Probe', 'ids': ['java/util/List#size()I']}
            dispatch_reference.check_calls(root, [batch])
            with self.assertRaisesRegex(ValueError, 'duplicate'):
                dispatch_reference.check_calls(root, [batch, batch])
            batch['ids'].append('java/util/List#clear()V')
            with self.assertRaisesRegex(ValueError, 'descriptor mismatch'):
                dispatch_reference.check_calls(root, [batch])

    def test_reference_dispatch_requires_exact_bytecode_calls(self):
        first = 'java/sql/ResultSet#getString(I)Ljava/lang/String;'
        second = 'java/sql/ResultSet#getString(Ljava/lang/String;)Ljava/lang/String;'
        action = 'java/util/concurrent/ThreadFactory#newThread(Ljava/lang/Runnable;)Ljava/lang/Thread;'
        ids = [first, second, action]
        calls = [first, second, action, action]
        dispatch_reference.check_order(ids, calls)
        for wrong in ([second, first, action, action], [second, second, action, action],
                      [first, first, second, action, action], calls[:-1]):
            with self.assertRaises(ValueError):
                dispatch_reference.check_order(ids, wrong)
        with self.assertRaises(ValueError):
            dispatch_reference.check_order([first, first], [first, first])

    def test_complete_distinct_methods(self):
        batches = generate.batches(self.interfaces, types=self.types)
        ids = [key for batch in batches for key in batch['ids']]
        self.assertEqual(len(ids), len(set(ids)))
        self.assertEqual(len(ids), sum(desc is not None for _, methods in self.interfaces
                                       for _, desc, _, _ in methods))
        self.assertEqual((len(self.interfaces), len(ids)), (535, 1194))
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
        self.assertEqual(sum(key.startswith('android/icu/text/Replaceable#replace(') for key in ids), 2)
        self.assertFalse(any(key.startswith('android/view/Window$Callback#') for key in ids))
        for batch in batches:
            imports = [line for line in batch['source'].splitlines() if line.startswith('import ')]
            self.assertEqual(len(imports), len({line.split('.')[-1] for line in imports}))

    def test_inherited_factory_does_not_hide_listener_import(self):
        contracts = dict(self.interfaces)
        owners = ('android/text/Spannable', 'android/view/LayoutInflater$Factory')
        batches = generate.batches([(key, contracts[key]) for key in owners], types=self.types)
        self.assertEqual(len(batches), 2)
        self.assertIn('import android.view.LayoutInflater.Factory;', batches[1]['source'])

    def test_shared_contracts(self):
        shared = self.shared
        batches = generate.batches(shared, 'Shared', types=self.types)
        ids = [key for batch in batches for key in batch['ids']]
        self.assertEqual(len(ids), len(set(ids)))
        self.assertEqual(len(ids), sum(desc is not None for _, methods in shared
                                       for _, desc, _, _ in methods))
        self.assertTrue(all(key.startswith(('javax/', 'org/')) for key in ids))
        self.assertEqual((len(shared), len(ids)), (90, 695))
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
        contracts = (self.interfaces + shared + self.java +
                     generate.boot_sets(self.types) + generate.xml_sets(self.types) + generate.framework_sets(self.types) +
                     [row for _, rows in generate.additional_sets(self.types) for row in rows])
        references = {t[1:-1] for _, methods in contracts for t in generate.references(methods)}
        for peer in ('org/w3c/dom/Node', 'org/w3c/dom/Document', 'android/content/DialogInterface',
                     'org/xml/sax/Attributes'):
            self.assertIn(peer, references & dict(contracts).keys())
        for name in ('org.w3c.dom.Node', 'org.xml.sax.Attributes'):
            self.assertIn('!C' + name, self.records)
            self.assertNotIn('!R' + name, self.records)
        owners = {'L' + owner + ';' for owner, _ in contracts}
        refs = {t for _, methods in contracts for t in generate.references(methods)}
        expected = refs - owners - generate.FUNCTIONS.keys()
        for t in generate.ENUM_VALUES:
            self.assertEqual(self.records['!M' + generate.reference_name(t)], (generate.enum_marker(t),))
        names = [key[2:] for key in self.records if key.startswith('!R')]
        self.assertCountEqual(names, [generate.reference_name(t) for t in expected])
        self.assertIn('javax/microedition/khronos/egl/EGL10', dict(shared))

    def test_boot_and_xml_contracts_mirror_the_aosp_dispatch(self):
        aosp = str(generate.HERE.parents[0] / 'aosp')
        if aosp not in sys.path:
            sys.path.insert(0, aosp)
        import boot_dispatch
        import xml_dispatch
        boot, xml = generate.boot_sets(self.types), generate.xml_sets(self.types)
        self.assertEqual([owner for owner, _ in boot], boot_dispatch.OWNERS)
        self.assertEqual([owner for owner, _ in xml], xml_dispatch.OWNERS)
        self.assertEqual((len(boot), len(xml)), (8, 15))
        boot_ids = sum(desc is not None for _, methods in boot
                       for _, desc, _, _ in methods)
        xml_ids = sum(desc is not None for _, methods in xml
                      for _, desc, _, _ in methods)
        self.assertEqual((boot_ids, xml_ids), (107, 125))

    def test_framework_subclass_contracts(self):
        contracts = generate.framework_sets(self.types)
        self.assertEqual(len(contracts), 22)
        self.assertEqual(sum(len(methods) for _, methods in contracts), 418)
        for owner, _ in contracts:
            self.assertIn('!C' + owner.replace('/', '.'), self.records)

    def test_java_dispatch_counts_only_declared_methods(self):
        batches = generate.batches(self.java, 'Java', types=self.types)
        keys = [key for batch in batches for key in batch['ids']]
        self.assertEqual((len(self.java), len(keys), len(set(keys))), (169, 701, 701))
        self.assertIn('java/io/Closeable#close()V', keys)
        self.assertIn('java/sql/ResultSetMetaData#getColumnCount()I', keys)
        self.assertNotIn('java/sql/ResultSetMetaData#isWrapperFor(Ljava/lang/Class;)Z', keys)
        self.assertTrue(any('.isWrapperFor(' in batch['source'] for batch in batches))
        contracts = self.interfaces + self.shared + self.java
        listeners = {owner for owner, _ in contracts}
        references = {t[1:-1] for _, methods in contracts for t in generate.references(methods)}
        self.assertIn('java/lang/reflect/TypeVariable', listeners & references)
        self.assertIn('java/lang/reflect/TypeVariable#getBounds()[Ljava/lang/reflect/Type;', keys)
        self.assertEqual(len(listeners), len(contracts))
        self.assertTrue(listeners.isdisjoint(generate.EXTRA))
        self.assertFalse(any(key.startswith('java/util/function/') for key in keys))
        for batch in batches:
            self.assertEqual(batch['source'].count('System.out.println('), len(batch['ids']))

    def test_report_accepts_only_the_generated_dispatch_order(self):
        probes = []
        for group, prefix in [(self.interfaces, ''), (self.shared, 'Shared'), (self.java, 'Java')]:
            batch = [dict(id=p['name'], callbacks=p['ids'], sha256=sha256(p['source'].encode()).hexdigest())
                     for p in generate.batches(group, prefix, types=self.types)]
            site_android.check_dispatch(batch)
            probes.extend(batch)
        site_android.check_dispatch(probes)
        with self.assertRaisesRegex(ValueError, 'callback contracts'):
            site_android.check_dispatch(probes[::-1])

    def test_java_bridges_arrays_and_returning_actions(self):
        java = dict(self.java)
        for view in ('Dos', 'Posix'):
            owner = f'java/nio/file/attribute/{view}FileAttributeView'
            readers = [descriptor for name, descriptor, _, _ in java[owner] if name == 'readAttributes']
            self.assertEqual(readers, [f'()Ljava/nio/file/attribute/{view}FileAttributes;'])
            self.assertTrue(any(name == 'setTimes' and descriptor is None
                                for name, descriptor, _, _ in java[owner]))
        owner = 'java/nio/file/Watchable'
        probe = generate.probe([(owner, java[owner])], 0, 'Java')
        self.assertEqual(len(probe['ids']), 2)
        self.assertIn('new Kind[]{null, null}', probe['source'])
        self.assertIn('new Modifier[]{null, null}', probe['source'])
        owner = 'java/util/concurrent/ThreadFactory'
        probe = generate.probe([(owner, java[owner])], 0, 'Java')
        self.assertEqual(probe['ids'], [owner + '#newThread(Ljava/lang/Runnable;)Ljava/lang/Thread;'])
        self.assertIn('.newThread(null) == null', probe['source'])
        self.assertIn('.newThread(instance) == null', probe['source'])
        self.assertIn('instance.runs == 1', probe['source'])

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

    def test_enum_callback_parameter_identity(self):
        self.check_identity('getDelay', """import java.util.concurrent.Delayed;
import java.util.concurrent.TimeUnit;
import java.sql.RowIdLifetime;
public class Click implements Delayed {
    public int compareTo(Delayed other) { return 0; }
    public long getDelay(TimeUnit unit) { return unit == TimeUnit.MICROSECONDS ? 5 : 0; }
    public static void main(String[] args) {
        Delayed timer = new Click();
        System.out.println(timer.getDelay(%s) == 5);
    }
}
""", 'TimeUnit.MICROSECONDS', 'RowIdLifetime.ROWID_VALID_TRANSACTION', zx_error='TS2345')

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

    def test_mixed_arity_and_qualified_array_overloads(self):
        # The second parameter distinguishes these overloads. The import and
        # the qualified array must denote the same Java type in both passes.
        self.check_identity('choose', """import android.view.View;
public class Click {
    public int choose(int n, android.view.View[] views) { return n; }
    public int choose() { return 2; }
    public int choose(int n, android.view.MotionEvent[] events) { return n + 1; }
    public static void main(String[] args) {
        Click receiver = new Click();
        View[] views = null;
        %s[] events = null;
        System.out.println(receiver.choose(1, views) == 1 &&
            receiver.choose(1, events) == receiver.choose());
    }
}
""", 'android.view.MotionEvent', 'android.graphics.Rect', zx_error='no applicable overload')

    def test_qualified_xml_base_rejects_wrong_result(self):
        self.check_identity('newValidator', """public class Click extends javax.xml.validation.Schema {
    public %s newValidator() { return null; }
    public javax.xml.validation.ValidatorHandler newValidatorHandler() { return null; }
    public static void main(String[] args) {
        javax.xml.validation.Schema schema = new Click();
        System.out.println(schema.newValidator() == null);
    }
}
""", 'javax.xml.validation.Validator', 'String')

    def test_single_import_resolves_unimported_callback_results(self):
        # No other imports should be needed just to use a constant. The
        # interface returns LSOutput and LSSerializer from its factory methods.
        root = generate.JVM.parents[3]
        with tempfile.TemporaryDirectory() as directory:
            source = Path(directory) / 'Mode.java'
            source.write_text("""import org.w3c.dom.ls.DOMImplementationLS;
public class Mode {
    public static void main(String[] args) {
        System.out.println(DOMImplementationLS.MODE_SYNCHRONOUS == 1);
    }
}
""")
            image = source.with_suffix('.zx')
            subprocess.run([root / 'build/ziran-compile', 'source', source, '-o', image],
                           check=True, cwd=root, env={**os.environ, 'ZIRAN_ROOT': str(root),
                                                      'ZIRAN_JAVA_ENUM_SDK': 'android-37.0'})
            self.assertEqual(subprocess.check_output([root / 'build/ziran-run', image],
                                                     cwd=root, text=True), 'true\n')

    def test_mutually_referential_listeners(self):
        self.check_identity("removeOnRoutingChangedListener", """import android.media.AudioRouting;
import android.media.AudioRouting.OnRoutingChangedListener;
import android.media.AudioDeviceInfo;
import android.os.Handler;
import android.view.View;
public class Click implements AudioRouting, OnRoutingChangedListener {
    int hits;
    public AudioDeviceInfo getPreferredDevice() { return null; }
    public AudioDeviceInfo getRoutedDevice() { return null; }
    public boolean setPreferredDevice(AudioDeviceInfo device) { return false; }
    public void addOnRoutingChangedListener(OnRoutingChangedListener listener, Handler handler) {
        if (listener != null) listener.onRoutingChanged(this);
    }
    public void onRoutingChanged(AudioRouting router) {
        if (router != null) router.removeOnRoutingChangedListener(this);
    }
    public void removeOnRoutingChangedListener(%s listener) {
        if (listener != null) hits = hits + 1;
    }
    public static void main(String[] args) {
        Click instance = new Click();
        AudioRouting router = instance;
        router.addOnRoutingChangedListener(null, null);
        instance.onRoutingChanged(null);
        router.addOnRoutingChangedListener(instance, null);
        System.out.println(instance.hits == 1);
    }
}
""", 'OnRoutingChangedListener', 'View')

    def test_graphics_listener_argument_identity(self):
        self.check_identity("isSegmentInside", """import android.graphics.PointF;
import android.graphics.RectF;
import android.text.Layout.TextInclusionStrategy;
public class Click implements TextInclusionStrategy {
    public boolean isSegmentInside(%s segment, RectF area) {
        return segment == null && area == null;
    }
    public static void main(String[] args) {
        TextInclusionStrategy strategy = new Click();
        System.out.println(strategy.isSegmentInside(null, null));
    }
}
""", 'RectF', 'PointF')

    def test_file_filter_argument_identity(self):
        self.check_identity("accept", """import java.io.File;
import java.io.FileFilter;
public class Click implements FileFilter {
    public boolean accept(%s file) { return file == null; }
    public static void main(String[] args) {
        FileFilter filter = new Click();
        System.out.println(filter.accept(null));
    }
}
""", 'File', 'String')

    def test_instant_source_result_identity(self):
        self.check_identity("instant", """import java.time.Instant;
import java.time.InstantSource;
public class Click implements InstantSource {
    public %s instant() { return null; }
    public static void main(String[] args) {
        InstantSource source = new Click();
        System.out.println(source.instant() == null);
    }
}
""", 'Instant', 'String')

    def test_unary_android_observers(self):
        observers = [(key[2:], *fields) for key, fields in self.records.items() if key.startswith('!L')]
        self.assertIn(('android.media.ImageReader.OnImageAvailableListener', 'onImageAvailable',
                       'android.media.ImageReader'), observers)
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            source = root / 'Observers.java'
            body = ['public class Observers { public static void main(String[] args) {']
            for i, (owner, method, parameter) in enumerate(observers):
                body.append(f'{owner} cb{i} = ({parameter} value) -> {{ if (value == null) System.out.println({i}); }};')
                body.append(f'{parameter} arg{i} = null; cb{i}.{method}(arg{i});')
            source.write_text('\n'.join([*body, '} }']))
            subprocess.run(['javac', '--release', '21', '-cp', self.jar, '-d', root, source], check=True)
            expected = subprocess.check_output(['java', '-cp', f'{root}{os.pathsep}{self.jar}',
                                                source.stem], text=True)
            self.assertEqual(expected.splitlines(), list(map(str, range(len(observers)))))
            for profile in ('android-37.0', 'android-37.0-source'):
                with self.subTest(profile=profile):
                    dispatch_reference.check_zx(root, source.stem, expected, profile)

    def test_image_listener_lambdas(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            source = root / 'Images.java'
            source.write_text("""import android.media.ImageReader.OnImageAvailableListener;
import android.media.ImageWriter.OnImageReleasedListener;
import android.media.ImageReader;
public class Images {
    static void received(ImageReader r) { System.out.println(r == null); }
    public static void main(String[] args) {
        OnImageAvailableListener read = (ImageReader r) -> { received(r); };
        OnImageReleasedListener release = w -> System.out.println(w != null);
        OnImageAvailableListener ref = Images::received;
        read.onImageAvailable(null);
        release.onImageReleased(null);
        ref.onImageAvailable(null);
    }
}
""")
            javac = ['javac', '--release', '21', '-cp', self.jar, '-d', root, source]
            subprocess.run(javac, check=True)
            expected = subprocess.check_output(['java', '-cp', f'{root}{os.pathsep}{self.jar}',
                                                source.stem], text=True)
            self.assertEqual(expected.splitlines(), ['true', 'false', 'true'])
            for profile in ('android-37.0', 'android-37.0-source'):
                with self.subTest(profile=profile):
                    dispatch_reference.check_zx(root, source.stem, expected, profile)
            source.write_text(source.read_text().replace('w ->', '(ImageReader w) ->'))
            self.assertNotEqual(subprocess.run(javac, capture_output=True).returncode, 0)
            sdk = generate.JVM.parents[3]
            result = subprocess.run([sdk / 'build/ziran-compile', 'source', source,
                                     '-o', root / 'bad.zx'], capture_output=True, text=True,
                                    env=dict(os.environ, ZIRAN_ROOT=str(sdk), ZIRAN_JAVA_ENUM_SDK='android-37.0'))
            self.assertNotEqual(result.returncode, 0)
            self.assertIn('lambda parameter type mismatch', result.stderr)

    def test_image_reader_listener_argument_identity(self):
        self.check_identity("onImageAvailable", """import android.media.ImageReader;
import android.media.ImageReader.OnImageAvailableListener;
import android.media.ImageWriter;
public class Click implements OnImageAvailableListener {
    int hits;
    public void onImageAvailable(%s reader) {
        if (reader == null) hits = hits + 1;
    }
    public static void main(String[] args) {
        Click instance = new Click();
        OnImageAvailableListener listener = instance;
        listener.onImageAvailable(null);
        System.out.println(instance.hits == 1);
    }
}
""", 'ImageReader', 'ImageWriter')

    def test_listener_argument_identity(self):
        self.check_identity("onClick", """import android.content.DialogInterface.OnClickListener;
import android.content.DialogInterface;
import android.view.View;
public class Click implements OnClickListener, DialogInterface {
    int total;
    public void cancel() { total = total + 1; }
    public void dismiss() { total = total + 2; }
    public void onClick(%s dialog, int which) {
        if (dialog != null && which == 7) dialog.cancel();
    }
    public static void main(String[] args) {
        Click instance = new Click();
        OnClickListener listener = instance;
        listener.onClick(instance, 7);
        System.out.println(instance.total == 1);
    }
}
""", 'DialogInterface', 'View')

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

    def test_linkify_regex_types(self):
        self.check_identity('transformUrl', '''import android.text.util.Linkify.TransformFilter;
import java.util.regex.Matcher;
import java.util.regex.MatchResult;
public class Click implements TransformFilter {
    public String transformUrl(%s m, String url) { return m == null ? url : m.group(); }
    public static void main(String[] args) {
        TransformFilter f = new Click();
        System.out.println("raw".equals(f.transformUrl(null, "raw")));
    }
}''', 'Matcher', 'MatchResult')

    def test_generic_lambda_targets_in_callback_signatures(self):
        # The SDK also uses both interfaces as raw callback parameter types.
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            source = root / 'Functions.java'
            source.write_text("""import java.util.function.Function;
import java.util.function.IntUnaryOperator;
public class Functions {
    public static void main(String[] args) {
        java.util.Comparator<String> order = (a, b) -> b.length() - a.length();
        Function<String, Integer> length = s -> s.length();
        IntUnaryOperator twice = n -> n * 2;
        java.util.function.DoubleBinaryOperator delta = (a, b) -> a - b;
        System.out.println(twice.applyAsInt(6));
        System.out.println(delta.applyAsDouble(5.75, 2.5));
        System.out.println(order.compare("ki", "peach"));
        System.out.println(length.apply("lime"));
    }
}
""")
            subprocess.run(['javac', '--release', '21', '-d', root, source], check=True)
            expected = subprocess.check_output(['java', '-cp', root, source.stem], text=True)
            self.assertEqual(expected.splitlines(), ['12', '3.25', '3', '4'])
            for profile in ('android-37.0', 'android-37.0-source', 'jdk-21'):
                with self.subTest(profile=profile):
                    dispatch_reference.check_zx(root, source.stem, expected, profile)

    def test_linkify_live_matcher(self):
        # The pinned SDK supplies both interfaces. java.* runs on the host JVM.
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            source = root / 'Links.java'
            source.write_text('''import android.text.util.Linkify.TransformFilter;
import android.text.util.Linkify.MatchFilter;
import java.util.regex.Pattern;
import java.util.regex.Matcher;
import java.util.regex.MatchResult;
public class Links implements TransformFilter, MatchFilter {
    public boolean acceptMatch(CharSequence text, int start, int end) {
        return start > 0 && end <= text.length() && text.charAt(start - 1) != '@';
    }
    public String transformUrl(Matcher m, String url) {
        if (m == null) return url;
        return m.group(1) + ":" + m.start(1) + "/" + m.end(1) + "/" + url;
    }
    public static void main(String[] args) {
        String s = "@abc 123 #xyz 456";
        Matcher m = Pattern.compile("([a-z]+) ([0-9]+)").matcher(s);
        Links links = new Links();
        TransformFilter transform = links;
        MatchFilter filter = links;
        System.out.println(transform.transformUrl(null, "raw"));
        System.out.println(m.find());
        MatchResult first = m.toMatchResult();
        System.out.println(filter.acceptMatch(s, m.start(), m.end()));
        System.out.println(transform.transformUrl(m, m.group(2)));
        System.out.println(m.find());
        System.out.println(filter.acceptMatch(s, m.start(), m.end()));
        System.out.println(transform.transformUrl(m, m.group(2)));
        System.out.println(first.group() + "/" + first.start() + "/" + first.end(2));
        MatchResult live = m;
        System.out.println(live.group(1) + "/" + live.start(2) + "/" + live.end());
    }
}''')
            javac = ['javac', '-J-XX:ActiveProcessorCount=1', '-d', root]
            subprocess.run([*javac, '--release', '21', generate.HERE.parent / 'SdkProbeLoader.java'], check=True)
            subprocess.run([*javac, '-source', '8', '-target', '8', '-bootclasspath', self.jar,
                            '-Xlint:none', source], check=True)
            actual = subprocess.check_output(['java', '-XX:ActiveProcessorCount=1', '-cp', root,
                                              'SdkProbeLoader', self.jar, root, source.stem], text=True)
            self.assertEqual(actual.splitlines(), ['raw', 'true', 'false', 'abc:1/4/123', 'true', 'true',
                                                  'xyz:10/13/456', 'abc 123/1/8', 'xyz/14/17'])
            for profile in ('android-37.0', 'android-37.0-source'):
                with self.subTest(profile=profile):
                    dispatch_reference.check_zx(root, source.stem, actual, profile)

    def test_distinct_arities_preserve_implementation_and_result(self):
        self.check_identity("group", """import java.util.regex.MatchResult;
public class Click implements MatchResult {
    public int start() { return 2; }
    public int start(int i) { return i; }
    public int end() { return 4; }
    public int end(int i) { return i + 1; }
    public String group() { return "zero"; }
    public String group(%s i) { return "one"; }
    public int groupCount() { return 1; }
    public static void main(String[] args) {
        MatchResult result = new Click();
        System.out.println("zero".equals(result.group()) && "one".equals(result.group(1)) &&
                           result.end(result.start()) == 3 && result.start(result.end()) == 4);
    }
}
""", 'int', 'String')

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

    def check_identity(self, method, template, correct='View', wrong='MotionEvent', *, zx_error=None):
        root = generate.JVM.parents[3]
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
                            if command[0] != 'javac':
                                actual = subprocess.check_output([root / 'build/ziran-run', source.with_suffix('.zx')],
                                                                 cwd=root, text=True)
                                self.assertEqual(actual, 'true\n')
                        else:
                            self.assertNotEqual(result.returncode, 0)
                            self.assertIn(method if command[0] == 'javac' else zx_error or method, result.stderr)


if __name__ == '__main__':
    unittest.main()
