"""Check Kotlin memory streams against Python's independent ZIP reader."""
from io import BytesIO
import os
from pathlib import Path
import subprocess
import tempfile
from zipfile import ZipFile, ZIP_DEFLATED

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
with tempfile.TemporaryDirectory(prefix='kotlin-zip-') as tmp:
    image = Path(tmp) / 'streams.zx'
    env = dict(os.environ, ZIRAN_ROOT=str(ROOT))
    subprocess.run([ROOT / 'build/ziran-compile', 'source', HERE / 'Streams.kt', '-o', image],
                   cwd=ROOT, env=env, check=True)
    output = subprocess.check_output([ROOT / 'build/ziran-run', image], cwd=ROOT, env=env, text=True)
    row, status = output.splitlines()
    assert status == 'zip OK'
    with ZipFile(BytesIO(bytes(int(n) & 255 for n in row.split(',')))) as archive:
        assert archive.namelist() == ['ignored.json', 'reports/café.csv', 'empty']
        assert all(entry.compress_type == ZIP_DEFLATED for entry in archive.infolist())
        assert archive.read('ignored.json') == b'[]'
        assert archive.read('reports/café.csv') == b'hello\xff'
        assert archive.read('empty') == b''
    print('Kotlin ZIP streams passed on ZX and Python verified all entries and CRCs')

    # Read a separately produced archive with both stored and deflated entries.
    external = BytesIO()
    with ZipFile(external, 'w') as archive:
        archive.writestr('raw', b'\x80\x00\xff')
        archive.writestr('second', 'external record', compress_type=ZIP_DEFLATED)
    values = ','.join(str(n if n < 128 else n - 256) for n in external.getvalue())
    source = Path(tmp) / 'External.kt'
    source.write_text('''import java.util.zip.*
fun main() {
    val bytes = byteArrayOf(''' + values + ''')
    ZipInputStream(bytes.inputStream()).use { zip ->
        check(zip.nextEntry?.name == "raw")
        check(zip.read() == 128)
        check(zip.read() == 0)
        check(zip.read() == 255)
        check(zip.nextEntry?.name == "second")
        check(zip.bufferedReader().readLine() == "external record")
    }
    println("external ZIP passed")
}
''')
    subprocess.run([ROOT / 'build/ziran-compile', 'source', source, '-o', image],
                   cwd=ROOT, env=env, check=True)
    subprocess.run([ROOT / 'build/ziran-run', image], cwd=ROOT, env=env, check=True)
