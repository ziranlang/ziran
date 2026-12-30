"""Run Sleep's own JVM unit tests on ZX, next to the whole production source set.

python3 -B tests/compiler/kotlin_sleep_units.py ../../kryon/sleep [TestClass ...]
compiles every production Kotlin file together with one unchanged test class at a time
and runs each @Test method in one image. Only the JUnit imports and annotations are
taken out; ASSERTIONS stands in for org.junit.Assert. --storage runs the instrumentation
tests that need a database but no screen, with a database file for each one in memory.
kotlin_sleep_room.py covers the migrations, and a phone the tests that need a screen.
"""
import argparse
import json
from kotlin_sleep_window.run import PROVIDERS, PACKAGE
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile

from kotlin_sleep_sources import ROOT, inputs

sys.path.insert(0, str(ROOT / 'tools'))
import android_resources
import room_schema

ASSERTIONS = '''package xyz.waozi.sleep

import kotlin.math.abs

private fun differs(message: Any?, expected: Any?, actual: Any?) {
    error("$message expected $expected, got $actual")
}
internal fun fail(message: String = "assertion failed") { error(message) }
internal fun assertTrue(vararg args: Any?) {
    if (args.last() != true) differs(args.first(), true, args.last())
}
internal fun assertFalse(vararg args: Any?) {
    if (args.last() != false) differs(args.first(), false, args.last())
}
internal fun assertSame(vararg args: Any?) {
    if (args[args.size - 2] !== args.last()) differs("", args[args.size - 2], args.last())
}
internal fun assertNull(vararg args: Any?) {
    if (args.last() != null) differs(args.first(), null, args.last())
}
internal fun assertNotNull(vararg args: Any?) {
    if (args.last() == null) error("expected a value")
}
internal fun assertEquals(vararg args: Any?) {
    val message = args.size == 4 || (args.size == 3 && args[0] is String)
    val offset = if (message) 1 else 0
    val expected = args[offset]
    val actual = args[offset + 1]
    if (expected == actual) return
    if (args.size == offset + 3) {
        val difference = abs((expected as Number).toDouble() - (actual as Number).toDouble())
        if (difference <= (args.last() as Number).toDouble()) return
    }
    differs(if (message) args[0] else "", expected, actual)
}
internal fun assertNotEquals(vararg args: Any?) {
    if (args[args.size - 2] == args.last()) error("both are " + args.last())
}
'''


def build(folder):
    library = folder / 'services.so'
    entries = ['zx_sqlite_register', 'zx_crypto_register', 'zx_files_register',
               'zx_activity_lifecycle_prepare', 'zx_private_storage_prepare']
    sources = [ROOT / 'modules' / file for entry in entries for file in PROVIDERS[entry].split()]
    entries.append("zx_process_register")
    sources.extend(ROOT / "modules/process" / file for file in ("process.c", "files-host.c", "capture-host.c"))
    unavailable = folder / 'headless.c'
    services = ['scroll', 'react', 'http', 'websocket', 'clipboard'] + [
        path.parent.name for path in sorted((ROOT / 'modules/host').glob('*/service.json')) if path.parent.name != 'activity-lifecycle']
    # React initializes its stylesheet at module load. This runner has no monitor.
    metrics = json.dumps(dict(os='linux', version=os.uname().release, scale=1,
                              fontScale=1, width=0, height=0, window=dict(width=0, height=0)))
    unavailable.write_text(
        '#include "services.h"\n'
        '#include <stdlib.h>\n#include <string.h>\n'
        'static ZxValue reject(ZxRuntime *r, void *name, ZxValue request) {\n'
        '  if (!strcmp(name, "react") && request.type == ZX_STRING) {\n'
        '    char *op = zx_to_utf8(r, request); int metrics = !strcmp(op, "metrics"); free(op);\n'
        f'    if (metrics) return zx_utf8(r, {json.dumps(metrics)});\n  }}\n'
        '  zx_error("unit test called unavailable service %s", (char *)name);\n}\n'
        'void headless(ZxRuntime *r, void *platform) {\n'
        + '  zx_register_value_service(r, "http", reject, "http", NULL);\n'
        + '  zx_register_value_service(r, "react", reject, "react", NULL);\n'
        + '  zx_register_value_service(r, "clipboard", reject, "clipboard", NULL);\n'
        + ''.join(f'  zx_register_service(r, "{name}", reject, "{name}", NULL);\n'
                  for name in services) + '}\n')
    sources.append(unavailable)
    entries.append('headless')
    sqlite = Path(os.environ.get('SQLITE_HOME', Path.home() / '.local/sqlite3'))
    subprocess.run(['cc', '-shared', '-fPIC', '-std=gnu11', '-O1',
                    '-Isrc', '-Imodules/host', '-I', sqlite / 'include', '-o', library,
                    'src/zx/provider_abi.c', *sources, '-l:libsqlite3.so.0', '-lm', '-lpthread'],
                   cwd=ROOT, check=True)
    return [dict(name=entry, path=str(library), entry=entry) for entry in entries]


# The instrumentation tests that need no screen, with the method after the last of them.
STORAGE = {'AutoSleepStoreTest': None, 'CloudBackupRestoreTest': None, 'FeaturesTest': 'upgradeV8PreservesStages',
           'HeartSessionStorageTest': None, 'WearableDiaryTest': None}


GATT = '''
internal class FakeGattDescriptor(val uuid: UUID, val permissions: Int) {
    var characteristic: FakeGattCharacteristic? = null
    companion object { const val PERMISSION_WRITE = 16 }
}
internal class FakeGattCharacteristic(val uuid: UUID, val properties: Int, val permissions: Int) {
    private val descriptors = mutableListOf<FakeGattDescriptor>()
    fun addDescriptor(descriptor: FakeGattDescriptor): Boolean {
        descriptor.characteristic = this
        return descriptors.add(descriptor)
    }
    fun getDescriptor(uuid: UUID): FakeGattDescriptor? = descriptors.firstOrNull { it.uuid == uuid }
    companion object { const val PROPERTY_NOTIFY = 16 }
}
'''


def storage(path):
    text = path.read_text()
    last = STORAGE[path.stem]
    if last:
        text = text[:text.index(f'    @Test fun {last}')] + '}\n'
        text = re.sub(r'^import android(?:\.|x\.compose\.).*\n', '', text, flags=re.MULTILINE)
        text = text.replace('    @get:Rule val ui = createAndroidComposeRule<MainActivity>()\n', '')
    text = re.sub(r'^import androidx\.test\..*\n|^@RunWith.*\n', '', text, flags=re.MULTILINE)
    for context in ['InstrumentationRegistry.getInstrumentation().targetContext', 'ui.activity']:
        text = text.replace(context, 'SleepApp()')
    # Android's put removes the key of a null value too.
    text = text.replace('.apply { remove("entries") }', '.put("entries", null)')
    if 'BluetoothGattCharacteristic(' in text:
        # HeartGatt is generic. The platform classes need a radio, so plain ones stand in.
        text = re.sub(r'^import android\.bluetooth\..*\n', '', text, flags=re.MULTILINE) + GATT
        text = text.replace(', context.cacheDir)', ')').replace('BluetoothGatt', 'FakeGatt')
        text = re.sub(r'\) = (FakeGattCharacteristic\([^)]*\))\.apply \{\n(.*?)\n    \}\n',
                      r'): FakeGattCharacteristic {\n        val made = \1\n\2\n        return made\n    }\n', text,
                      flags=re.DOTALL).replace('assertTrue(addDescriptor(', 'assertTrue(made.addDescriptor(')
    if 'org.json.JSONObject(' in text:
        text = text.replace('org.json.JSONObject(', 'JSONObject(').replace(
            'package xyz.waozi.sleep\n', 'package xyz.waozi.sleep\n\nimport org.json.JSONObject\n', 1)
    stores = iter(range(100))
    text = re.sub(r'Room\.inMemoryDatabaseBuilder\((.*?SleepDb::class\.java)\)',
                  lambda m: f'Room.databaseBuilder({m[1]}, "store{next(stores)}.db")', text, flags=re.DOTALL)
    return text


def tests_of(path):
    text = storage(path) if 'androidTest' in path.parts else path.read_text()
    name, = re.findall(r'^class (\w+)', text, re.MULTILINE)
    cases = re.findall(r'@Test(?:\(expected\s*=\s*([\w.]+)::class\))?\s+(?:internal )?fun (\w+)\(', text)
    methods = [method for _, method in cases]
    if len(methods) != text.count('@Test'):
        raise ValueError(f'{path.name}: unread @Test method')
    body = re.sub(r'^import org\.junit\..*\n', '', text, flags=re.MULTILINE)
    body = re.sub(r'@Test(?:\([^)]*\))?[ \t]*', '', body)
    rules = re.findall(r'@get:Rule\s+val (\w+) = TemporaryFolder\(\)', body)
    if rules:
        body = body.replace('@get:Rule ', '')
        body += '''
class TemporaryFolder {
    val root = java.io.File.createTempFile("junit", null)
    init { check(root.delete() && root.mkdir()) }
}
'''
    exceptions = set(re.findall(r'assertThrows\(([\w.]+)::class.java\)', body))
    exceptions.update(t for t, _ in cases if t)
    if exceptions:
        body += '\nprivate fun assertThrows(expected: Any, action: () -> Unit) {\n'
        for kind in sorted(exceptions):
            body += f'''    if (expected == {kind}::class.java) {{
        try {{ action() }} catch (caught: {kind}) {{ return }}
        error("expected {kind}")
    }}
'''
        body += '    error("unknown exception class")\n}\n'
    calls = ''
    for expected, method in cases:
        call = f'instance.{method}()'
        if expected:
            call = f'assertThrows({expected}::class.java) {{ {call} }}'
        if rules:
            cleanup = '\n'.join(f'instance.{rule}.root.deleteRecursively()' for rule in rules)
            call = f'try {{ {call} }} finally {{ {cleanup} }}'
        calls += f'''    try {{
        val instance = {name}()
        {call}
        println("PASS {method}")
    }} catch (e: Throwable) {{
        println("FAIL {method}: " + e.message)
    }}
'''
    return methods, f'{body}\nfun main() {{\n{calls}}}\n'


def run(root, path, folder, extra):
    methods, text = tests_of(path)
    source, image = folder / path.name, folder / (path.stem + '.zx')
    source.write_text(text)
    env = dict(os.environ, ZIRAN_ROOT=str(ROOT), XDG_DATA_HOME=str(folder / path.stem), ZIRAN_ANDROID_PACKAGE=PACKAGE)
    production = [root / name for name in inputs(root)]
    built = subprocess.run([ROOT / 'build/ziran-compile', 'source', source, *production, *extra, '-o', image],
                           cwd=ROOT, env=env, capture_output=True, text=True, timeout=300)
    if built.returncode:
        return methods, [], (built.stdout + built.stderr).replace(str(folder) + '/', '')
    result = subprocess.run([ROOT / 'build/ziran-run', '--config', folder / 'launch.json', image], cwd=ROOT, env=env,
                            capture_output=True, text=True, timeout=300)
    lines = result.stdout.splitlines()
    passed = [line[5:] for line in lines if line.startswith('PASS ')]
    if result.returncode:
        return methods, [], f'runner exited {result.returncode}\n{result.stderr}'
    if len(set(passed)) != len(passed) or not set(passed).issubset(methods):
        raise ValueError(f'{path.name}: invalid results {passed}')
    return methods, passed, '\n'.join(
        [line for line in lines if not line.startswith('PASS ')] + result.stderr.splitlines()[:8])


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('checkout', type=Path)
    parser.add_argument('classes', nargs='*')
    parser.add_argument('--storage', action='store_true')
    args = parser.parse_args()
    root = args.checkout.resolve()
    paths = sorted((root / 'src/test').rglob('*Test.kt'))
    if args.storage:
        paths = [path for path in sorted((root / 'src/androidTest').rglob('*Test.kt')) if path.stem in STORAGE]
    unknown = set(args.classes) - {path.stem for path in paths}
    if unknown or not paths:
        parser.error(f'No matching tests for {sorted(unknown) or root}')
    total = passed = 0
    with tempfile.TemporaryDirectory(prefix='sleep-units-') as directory:
        folder = Path(directory)
        (folder / 'launch.json').write_text(json.dumps({'root': directory, 'libraries': build(folder)}))
        shim, metadata = folder / 'Assertions.kt', folder / 'RoomSchema.kt'
        shim.write_text(ASSERTIONS)
        metadata.write_text(room_schema.generate(root / 'schemas/xyz.waozi.sleep.SleepDb'))
        bindings, _ = android_resources.link(root / 'src/main/res', 'xyz.waozi.sleep', 36, folder)
        for path in paths:
            if args.classes and path.stem not in args.classes:
                continue
            methods, good, rest = run(root, path, folder, [shim, metadata, bindings])
            total += len(methods)
            passed += len(good)
            print(f'{path.stem}: {len(good)} of {len(methods)}', flush=True)
            if rest:
                print('  ' + '\n  '.join(line[:400] for line in rest.splitlines()[:20]), flush=True)
    print(f'{passed} of {total} Sleep {'storage' if args.storage else 'unit'} tests passed on ZX')
    raise SystemExit(passed != total)
