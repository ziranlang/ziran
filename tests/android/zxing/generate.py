"""Compile Sleep's original decoder functions against ZXing-generated luminance frames."""

from hashlib import sha256
from pathlib import Path
import subprocess
import sys


CASES = ['QR_CODE:bathroom mirror', 'EAN_13:4006381333931', 'EAN_8:96385074',
         'UPC_A:036000291452', 'UPC_E:04252614', 'CODE_128:Wake-42', 'CODE_39:WAKE42',
         'ITF:12345678']


def generate(app, jar):
    source = (app / 'src/main/java/xyz/waozi/sleep/ScanChallenge.kt').read_text()
    print('package xyz.waozi.sleep')
    for line in source.splitlines():
        if line.startswith(('import com.google.zxing.', 'import java.security.MessageDigest')):
            print(line)
    print(source[source.index('internal fun scanKey('):source.index('internal fun Context.canScan(')])
    print('''
private fun frame(bits: String, count: Int): ByteArray =
    ByteArray(count) { if (bits[it % bits.length] == '1') 0 else -1 }

fun main(): Int {
    val blank = ByteArray(224 * 48)
    if (readBarcode(blank, 224, 48) != null || readQr(blank, 224, 48) != null) return -1
''')
    rows = subprocess.check_output(['java', '-cp', jar, Path(__file__).with_name('Frames.java'), *CASES],
                                   timeout=45, text=True).splitlines()
    for i, (case, bits) in enumerate(zip(CASES, rows, strict=True)):
        if i == 0:
            key = sha256(case.split(':', 1)[1].encode()).hexdigest()
            print(f'    val qr = frame("{bits}", 96 * 96)')
            print(f'    if (readQr(qr, 96, 96) != "{key}" || readBarcode(qr, 96, 96) != null) return 1')
            continue
        print(f'    val bar{i} = frame("{bits}", 224 * 48)')
        if case.startswith('ITF:'):
            print(f'    if (readBarcode(bar{i}, 224, 48) != null) return 99')
            continue
        key = sha256(case.encode()).hexdigest()
        print(f'    if (readBarcode(bar{i}, 224, 48) != "{key}") return {i * 10}')
        print(f'    val rotated{i} = ByteArray(224 * 48) {{ bar{i}[(47 - it % 48) * 224 + it / 48] }}')
        print(f'    if (readBarcode(rotated{i}, 48, 224) != "{key}") return {i * 10 + 1}')
    print('    return 100\n}')


if __name__ == '__main__':
    generate(Path(sys.argv[1]), sys.argv[2])
