"""Compare Sleep's scan keys and Hue public-key fingerprints with Kotlin/JVM."""

import argparse
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile

from kotlin_sleep import ROOT, declaration, run_jvm


TRACE = '''
fun main() {
    for (bytes in listOf(ByteArray(0), "abc".toByteArray(), "🌅".toByteArray(),
                         ByteArray(256) { it.toByte() })) {
        println(scanKey(bytes))
        println(pin(bytes))
    }
    println(MessageDigest.getInstance("SHA-256").digest("abc".toByteArray()).joinToString())
    println(listOf(1, 15, 16).joinToString("|") { it.toString(16) })
}
'''


def source_text(app):
    directory = app / 'src/main/java/xyz/waozi/sleep'
    scan = (directory / 'ScanChallenge.kt').read_text().splitlines()
    hue = (directory / 'Hue.kt').read_text().splitlines()
    # Pass the public key byte array to the same expression without requiring a bridge.
    key, = [line.strip().removeprefix('val key = ') for line in hue
            if line.strip().startswith('val key = MessageDigest.')]
    if key.count('chain.first().publicKey.encoded') != 1:
        raise ValueError('Hue fingerprint expression changed')
    return '\n'.join([declaration(scan, 'package xyz.waozi.sleep'),
                      declaration(scan, 'import java.security.MessageDigest'),
                      declaration(scan, 'internal fun scanKey('),
                      'fun pin(bytes: ByteArray) = ' + key.replace('chain.first().publicKey.encoded', 'bytes'),
                      TRACE])


def check(app, tmp):
    source = tmp / 'Fingerprints.kt'
    source.write_text(source_text(app))
    reference = tmp / 'jvm.txt'
    with reference.open('wb') as output:
        run_jvm(source, tmp, output)
    expected = reference.read_text().splitlines()
    if len(expected) != 10 or expected[:8:2] != expected[1:8:2]:
        raise ValueError('Unexpected JVM fingerprints')

    def run(*cmd):
        return subprocess.check_output(cmd, cwd=ROOT, text=True, timeout=60,
                                       env=dict(os.environ, ZIRAN_ROOT=str(ROOT)))

    # The direct runner loads extra providers from its explicit launch configuration.
    library = tmp / 'crypto.so'
    sources = run(sys.executable, '-B', 'tools/runner/sources.py', 'native', 'modules/crypto/native.json')
    run('cc', '-std=gnu11', '-shared', '-fPIC', '-Isrc', '-o', library,
        'src/zx/provider_abi.c', *sources.split(), '-lm', '-lpthread')
    config = tmp / 'launch.json'
    config.write_text(json.dumps({'libraries': [dict(name='crypto', path=str(library),
                                                      entry='zx_crypto_register')]}))
    image = tmp / 'fingerprints.zx'
    run(ROOT / 'build/ziran-compile', 'source', source, '-o', image)
    actual = run(ROOT / 'build/ziran-run', '--config', config, image).splitlines()
    for i, (want, got) in enumerate(zip(expected, actual, strict=True)):
        if want != got:
            raise ValueError(f'Row {i} expected {want!r}, got {got!r}')
    print('PASS scan and Hue fingerprints, signed digest bytes and radix joins match Kotlin/JVM')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('sleep', type=Path)
    with tempfile.TemporaryDirectory(prefix='kotlin-sleep-digest-') as folder:
        check(parser.parse_args().sleep.resolve(), Path(folder))
